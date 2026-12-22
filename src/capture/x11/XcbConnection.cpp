// SPDX-License-Identifier: MIT
#include "capture/x11/XcbConnection.h"

#include <cstddef>
#include <tuple>

namespace lcs::x11 {

Error toError(xcb_generic_error_t* error, ErrorCode code, const std::string& what) {
    const MallocHandle<xcb_generic_error_t> guard(error);
    return {code, error ? what + " (X error " + std::to_string(error->error_code) + ", request " +
                              std::to_string(error->major_code) + "." +
                              std::to_string(error->minor_code) + ")"
                        : what + " (connection lost)"};
}

Result<std::unique_ptr<XcbConnection>> XcbConnection::open(const std::string& display) {
    int screenNumber = 0;
    std::unique_ptr<XcbConnection> self(new XcbConnection);
    self->connection_.reset(
        xcb_connect(display.empty() ? nullptr : display.c_str(), &screenNumber));
    if (const int failure = xcb_connection_has_error(self->get()); failure != 0) {
        return Error(ErrorCode::UnsupportedDisplay,
                     "cannot connect to the X server (XCB error " + std::to_string(failure) + ")");
    }
    auto screens = xcb_setup_roots_iterator(xcb_get_setup(self->get()));
    for (int i = 0; i < screenNumber && screens.rem > 0; ++i) {
        xcb_screen_next(&screens);
    }
    if (screens.rem == 0) {
        return Error(ErrorCode::UnsupportedDisplay, "the X server has no usable screen");
    }
    self->screen_ = screens.data;
    self->negotiateExtensions();
    return self;
}

void XcbConnection::negotiateExtensions() {
    xcb_connection_t* c = get();
    const auto present = [c](xcb_extension_t* extension) {
        const auto* data = xcb_get_extension_data(c, extension);
        return data && data->present;
    };
    if (present(&xcb_shm_id)) {
        const MallocHandle<xcb_shm_query_version_reply_t> v(
            xcb_shm_query_version_reply(c, xcb_shm_query_version(c), nullptr));
        extensions_.shm = v != nullptr;
    }
    if (present(&xcb_randr_id)) {
        const MallocHandle<xcb_randr_query_version_reply_t> v(
            xcb_randr_query_version_reply(c, xcb_randr_query_version(c, 1, 5), nullptr));
        extensions_.randr =
            v && std::tie(v->major_version, v->minor_version) >= std::make_tuple(1U, 5U);
    }
    if (present(&xcb_composite_id)) {
        const MallocHandle<xcb_composite_query_version_reply_t> v(
            xcb_composite_query_version_reply(c, xcb_composite_query_version(c, 0, 4), nullptr));
        extensions_.composite = v && (v->major_version > 0 || v->minor_version >= 2);
    }
    if (present(&xcb_xfixes_id)) {
        const MallocHandle<xcb_xfixes_query_version_reply_t> v(
            xcb_xfixes_query_version_reply(c, xcb_xfixes_query_version(c, 4, 0), nullptr));
        extensions_.xfixes = v != nullptr;
    }
}

Result<Rect> XcbConnection::rootGeometry() const {
    xcb_generic_error_t* error = nullptr;
    const MallocHandle<xcb_get_geometry_reply_t> g(
        xcb_get_geometry_reply(get(), xcb_get_geometry(get(), root()), &error));
    if (!g) {
        return toError(error, ErrorCode::SourceLost, "cannot query the root window");
    }
    return Rect{0, 0, g->width, g->height};
}

xcb_atom_t XcbConnection::atom(const std::string& name) const {
    const MallocHandle<xcb_intern_atom_reply_t> reply(xcb_intern_atom_reply(
        get(), xcb_intern_atom(get(), 1, static_cast<std::uint16_t>(name.size()), name.c_str()),
        nullptr));
    return reply ? reply->atom : static_cast<xcb_atom_t>(XCB_ATOM_NONE);
}

std::string XcbConnection::atomName(xcb_atom_t atom) const {
    const MallocHandle<xcb_get_atom_name_reply_t> reply(
        xcb_get_atom_name_reply(get(), xcb_get_atom_name(get(), atom), nullptr));
    if (!reply) {
        return {};
    }
    return {xcb_get_atom_name_name(reply.get()),
            static_cast<std::size_t>(xcb_get_atom_name_name_length(reply.get()))};
}

MallocHandle<xcb_get_property_reply_t> XcbConnection::property(xcb_window_t window,
                                                               const std::string& name) const {
    constexpr std::uint32_t kMaxWords = 1U << 16;
    const xcb_atom_t key = atom(name);
    if (key == XCB_ATOM_NONE) {
        return nullptr;
    }
    return MallocHandle<xcb_get_property_reply_t>(xcb_get_property_reply(
        get(), xcb_get_property(get(), 0, window, key, XCB_GET_PROPERTY_TYPE_ANY, 0, kMaxWords),
        nullptr));
}

std::vector<std::uint32_t> XcbConnection::cardinals(xcb_window_t window,
                                                    const std::string& name) const {
    const auto reply = property(window, name);
    if (!reply || reply->format != 32) {
        return {};
    }
    const auto* data = static_cast<const std::uint32_t*>(xcb_get_property_value(reply.get()));
    return {data, data + reply->value_len};
}

std::string XcbConnection::text(xcb_window_t window, const std::string& name) const {
    const auto reply = property(window, name);
    if (!reply || reply->format != 8) {
        return {};
    }
    return {static_cast<const char*>(xcb_get_property_value(reply.get())), reply->value_len};
}

} // namespace lcs::x11
