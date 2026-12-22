// SPDX-License-Identifier: MIT
#include "capture/x11/X11Desktop.h"

#include <algorithm>

namespace lcs::x11 {
namespace {

struct Tree {
    xcb_window_t parent = XCB_WINDOW_NONE;
    std::vector<xcb_window_t> children;
};

std::optional<Tree> queryTree(const XcbConnection& x, xcb_window_t window) {
    const MallocHandle<xcb_query_tree_reply_t> reply(
        xcb_query_tree_reply(x.get(), xcb_query_tree(x.get(), window), nullptr));
    if (!reply) {
        return std::nullopt;
    }
    const xcb_window_t* children = xcb_query_tree_children(reply.get());
    return Tree{reply->parent, {children, children + xcb_query_tree_children_length(reply.get())}};
}

/// Walks up to the ancestor that is a direct child of the root.
Result<xcb_window_t> topLevelOf(const XcbConnection& x, xcb_window_t window) {
    for (;;) {
        const auto tree = queryTree(x, window);
        if (!tree) {
            return Error(ErrorCode::SourceUnavailable, "the window no longer exists");
        }
        if (tree->parent == x.root() || tree->parent == XCB_WINDOW_NONE) {
            return window;
        }
        window = tree->parent;
    }
}

Result<Rect> geometryInRoot(const XcbConnection& x, xcb_window_t window) {
    xcb_generic_error_t* error = nullptr;
    const MallocHandle<xcb_get_geometry_reply_t> g(
        xcb_get_geometry_reply(x.get(), xcb_get_geometry(x.get(), window), &error));
    if (!g) {
        return toError(error, ErrorCode::SourceUnavailable, "the window no longer exists");
    }
    const MallocHandle<xcb_translate_coordinates_reply_t> t(xcb_translate_coordinates_reply(
        x.get(), xcb_translate_coordinates(x.get(), window, x.root(), 0, 0), &error));
    if (!t) {
        return toError(error, ErrorCode::SourceUnavailable, "the window no longer exists");
    }
    return Rect{t->dst_x, t->dst_y, g->width, g->height};
}

bool isViewable(const XcbConnection& x, xcb_window_t window) {
    const MallocHandle<xcb_get_window_attributes_reply_t> a(xcb_get_window_attributes_reply(
        x.get(), xcb_get_window_attributes(x.get(), window), nullptr));
    return a && a->map_state == XCB_MAP_STATE_VIEWABLE;
}

} // namespace

Result<WindowPlacement> locateWindow(const XcbConnection& x, xcb_window_t window,
                                     bool decorations) {
    const auto client = geometryInRoot(x, window);
    if (!client) {
        return client.error();
    }
    const auto topLevel = topLevelOf(x, window);
    if (!topLevel) {
        return topLevel.error();
    }
    const auto frame = geometryInRoot(x, *topLevel);
    if (!frame) {
        return frame.error();
    }
    WindowPlacement placement;
    placement.topLevel = *topLevel;
    placement.frame = *frame;
    placement.viewable = isViewable(x, window);

    Rect visible = decorations ? *frame : *client;
    // GTK draws its shadow inside the window; order: left, right, top, bottom.
    const auto shadow = x.cardinals(window, "_GTK_FRAME_EXTENTS");
    if (shadow.size() == 4) {
        const auto extent = [&shadow](std::size_t i) { return static_cast<int>(shadow[i]); };
        visible = {client->x + extent(0), client->y + extent(2),
                   client->width - extent(0) - extent(1), client->height - extent(2) - extent(3)};
    }
    placement.visible = visible.intersected(*frame).translated(-frame->x, -frame->y);
    if (placement.visible.empty()) {
        return Error(ErrorCode::SourceUnavailable, "the window has no visible area");
    }
    return placement;
}

Result<std::vector<MonitorInfo>> queryMonitors(const XcbConnection& x) {
    std::vector<MonitorInfo> monitors;
    if (x.extensions().randr) {
        xcb_generic_error_t* error = nullptr;
        const MallocHandle<xcb_randr_get_monitors_reply_t> reply(xcb_randr_get_monitors_reply(
            x.get(), xcb_randr_get_monitors(x.get(), x.root(), 1), &error));
        if (!reply) {
            return toError(error, ErrorCode::SourceUnavailable, "cannot enumerate monitors");
        }
        for (auto it = xcb_randr_get_monitors_monitors_iterator(reply.get()); it.rem > 0;
             xcb_randr_monitor_info_next(&it)) {
            monitors.push_back({x.atomName(it.data->name),
                                {it.data->x, it.data->y, it.data->width, it.data->height},
                                it.data->primary != 0});
        }
    }
    if (monitors.empty()) { // No RandR 1.5: expose the root as a single monitor.
        const auto root = x.rootGeometry();
        if (!root) {
            return root.error();
        }
        monitors.push_back({"screen", *root, true});
    }
    if (std::none_of(monitors.begin(), monitors.end(), [](const auto& m) { return m.primary; })) {
        monitors.front().primary = true;
    }
    return monitors;
}

Result<std::vector<MonitorInfo>> X11Desktop::monitors() {
    const std::lock_guard lock(mutex_);
    return queryMonitors(*x_);
}

Result<Rect> X11Desktop::bounds() {
    const std::lock_guard lock(mutex_);
    return x_->rootGeometry();
}

Result<WindowInfo> X11Desktop::describe(xcb_window_t window) const {
    const auto placement = locateWindow(*x_, window, true);
    if (!placement) {
        return placement.error();
    }
    WindowInfo info;
    info.id = window;
    info.title = x_->text(window, "_NET_WM_NAME");
    if (info.title.empty()) {
        info.title = x_->text(window, "WM_NAME");
    }
    // WM_CLASS is "instance\0class\0"; the class identifies the application.
    const std::string wmClass = x_->text(window, "WM_CLASS");
    if (const auto separator = wmClass.find('\0'); separator != std::string::npos) {
        info.applicationClass = wmClass.substr(separator + 1).c_str();
    }
    if (const auto pid = x_->cardinals(window, "_NET_WM_PID"); !pid.empty()) {
        info.pid = pid.front();
    }
    info.geometry = placement->visible.translated(placement->frame.x, placement->frame.y);
    info.minimized = !placement->viewable;
    return info;
}

Result<std::vector<WindowInfo>> X11Desktop::windows() {
    const std::lock_guard lock(mutex_);
    auto ids = x_->cardinals(x_->root(), "_NET_CLIENT_LIST_STACKING");
    if (ids.empty()) {
        ids = x_->cardinals(x_->root(), "_NET_CLIENT_LIST");
    }
    if (ids.empty()) { // No EWMH window manager: use mapped children of the root.
        if (const auto tree = queryTree(*x_, x_->root())) {
            std::copy_if(tree->children.begin(), tree->children.end(), std::back_inserter(ids),
                         [this](xcb_window_t w) { return isViewable(*x_, w); });
        }
    }
    std::vector<WindowInfo> windows;
    const xcb_atom_t dock = x_->atom("_NET_WM_WINDOW_TYPE_DOCK");
    const xcb_atom_t desktop = x_->atom("_NET_WM_WINDOW_TYPE_DESKTOP");
    for (auto id = ids.rbegin(); id != ids.rend(); ++id) {
        const auto types = x_->cardinals(*id, "_NET_WM_WINDOW_TYPE");
        const bool shellSurface = std::any_of(types.begin(), types.end(), [&](xcb_atom_t t) {
            return t != XCB_ATOM_NONE && (t == dock || t == desktop);
        });
        if (shellSurface) {
            continue;
        }
        // A window may be destroyed between listing and inspection; skip it.
        if (auto info = describe(*id)) {
            windows.push_back(std::move(*info));
        }
    }
    return windows;
}

Result<WindowInfo> X11Desktop::activeWindow() {
    const std::lock_guard lock(mutex_);
    const auto active = x_->cardinals(x_->root(), "_NET_ACTIVE_WINDOW");
    if (!active.empty() && active.front() != XCB_WINDOW_NONE) {
        return describe(active.front());
    }
    const MallocHandle<xcb_get_input_focus_reply_t> focus(
        xcb_get_input_focus_reply(x_->get(), xcb_get_input_focus(x_->get()), nullptr));
    if (focus && focus->focus > XCB_INPUT_FOCUS_POINTER_ROOT && focus->focus != x_->root()) {
        return describe(focus->focus);
    }
    return Error(ErrorCode::SourceUnavailable, "no window has the input focus");
}

} // namespace lcs::x11
