// SPDX-License-Identifier: MIT
/// \file WaylandConnection.h
/// \brief Client connection exposing outputs, toplevels, and the capture protocols.
#pragma once

#include "core/Handle.h"
#include "core/Result.h"
#include "domain/Capture.h"
#include "domain/Image.h"

#include <chrono>
#include <functional>
#include <memory>
#include <vector>
#include <wayland-client.h>

#include "ext-foreign-toplevel-list-v1.h"
#include "ext-image-capture-source-v1.h"
#include "ext-image-copy-capture-v1.h"
#include "wlr-screencopy-unstable-v1.h"
#include "xdg-output-unstable-v1.h"

namespace lcs::wayland {

/// The generated destructors are static functions; naming them as template
/// arguments in a header would give the owning types internal linkage.
struct ProxyDeleter {
    void operator()(wl_output* p) const { wl_output_destroy(p); }
    void operator()(zxdg_output_v1* p) const { zxdg_output_v1_destroy(p); }
    void operator()(ext_foreign_toplevel_handle_v1* p) const {
        ext_foreign_toplevel_handle_v1_destroy(p);
    }
    void operator()(wl_registry* p) const { wl_registry_destroy(p); }
    void operator()(wl_shm* p) const { wl_shm_destroy(p); }
    void operator()(zxdg_output_manager_v1* p) const { zxdg_output_manager_v1_destroy(p); }
    void operator()(zwlr_screencopy_manager_v1* p) const { zwlr_screencopy_manager_v1_destroy(p); }
    void operator()(ext_image_copy_capture_manager_v1* p) const {
        ext_image_copy_capture_manager_v1_destroy(p);
    }
    void operator()(ext_output_image_capture_source_manager_v1* p) const {
        ext_output_image_capture_source_manager_v1_destroy(p);
    }
    void operator()(ext_foreign_toplevel_image_capture_source_manager_v1* p) const {
        ext_foreign_toplevel_image_capture_source_manager_v1_destroy(p);
    }
    void operator()(ext_foreign_toplevel_list_v1* p) const {
        ext_foreign_toplevel_list_v1_destroy(p);
    }
    void operator()(wl_buffer* p) const { wl_buffer_destroy(p); }
    void operator()(wl_shm_pool* p) const { wl_shm_pool_destroy(p); }
    void operator()(zwlr_screencopy_frame_v1* p) const { zwlr_screencopy_frame_v1_destroy(p); }
    void operator()(ext_image_capture_source_v1* p) const {
        ext_image_capture_source_v1_destroy(p);
    }
    void operator()(ext_image_copy_capture_session_v1* p) const {
        ext_image_copy_capture_session_v1_destroy(p);
    }
    void operator()(ext_image_copy_capture_frame_v1* p) const {
        ext_image_copy_capture_frame_v1_destroy(p);
    }
};
template <typename T>
using Proxy = std::unique_ptr<T, ProxyDeleter>;

struct Output {
    Proxy<wl_output> handle;
    Proxy<zxdg_output_v1> logical;
    std::string name;
    Rect geometry; ///< Logical coordinates.
    Transform transform = Transform::Normal;
    int scale = 1;
    Size mode;
};

struct Toplevel {
    Proxy<ext_foreign_toplevel_handle_v1> handle;
    std::string identifier; ///< Stable across connections, unlike the handle.
    std::string title;
    std::string applicationId;
    bool closed = false;
};

/// Confined to one thread. Listener pointers refer to elements held by unique_ptr,
/// so the vectors may reallocate.
class WaylandConnection {
public:
    [[nodiscard]] static Result<std::unique_ptr<WaylandConnection>> open();
    ~WaylandConnection();
    WaylandConnection(const WaylandConnection&) = delete;
    WaylandConnection& operator=(const WaylandConnection&) = delete;

    /// Dispatches events until \p done returns true.
    /// \return false on timeout; an error if the connection broke.
    [[nodiscard]] Result<bool> dispatchUntil(const std::function<bool()>& done,
                                             std::chrono::milliseconds timeout);

    [[nodiscard]] const std::vector<std::unique_ptr<Output>>& outputs() const { return outputs_; }
    [[nodiscard]] const std::vector<std::unique_ptr<Toplevel>>& toplevels() const {
        return toplevels_;
    }
    [[nodiscard]] std::vector<MonitorInfo> monitors() const;

    [[nodiscard]] wl_shm* shm() const { return shm_.get(); }
    [[nodiscard]] zwlr_screencopy_manager_v1* screencopy() const { return screencopy_.get(); }
    [[nodiscard]] ext_image_copy_capture_manager_v1* copyCapture() const {
        return copyCapture_.get();
    }
    [[nodiscard]] ext_output_image_capture_source_manager_v1* outputSources() const {
        return outputSources_.get();
    }
    [[nodiscard]] ext_foreign_toplevel_image_capture_source_manager_v1* toplevelSources() const {
        return toplevelSources_.get();
    }

    /// True if ext-image-copy-capture-v1 can capture outputs.
    [[nodiscard]] bool hasExtOutputs() const { return copyCapture_ && outputSources_; }
    [[nodiscard]] bool hasExtToplevels() const {
        return copyCapture_ && toplevelSources_ && toplevelList_;
    }

private:
    WaylandConnection() = default;
    void onGlobal(wl_registry* registry, std::uint32_t name, const char* interface,
                  std::uint32_t version);
    void addOutput(wl_registry* registry, std::uint32_t name, std::uint32_t version);
    void addToplevel(ext_foreign_toplevel_handle_v1* handle);
    [[nodiscard]] Status roundtrip();

    static const wl_registry_listener kRegistryListener;

    // Destroyed in reverse order: proxies first, the display last.
    CHandle<wl_display, wl_display_disconnect> display_;
    Proxy<wl_registry> registry_;
    Proxy<wl_shm> shm_;
    Proxy<zxdg_output_manager_v1> outputManager_;
    Proxy<zwlr_screencopy_manager_v1> screencopy_;
    Proxy<ext_image_copy_capture_manager_v1> copyCapture_;
    Proxy<ext_output_image_capture_source_manager_v1> outputSources_;
    Proxy<ext_foreign_toplevel_image_capture_source_manager_v1> toplevelSources_;
    Proxy<ext_foreign_toplevel_list_v1> toplevelList_;
    std::vector<std::unique_ptr<Output>> outputs_;
    std::vector<std::unique_ptr<Toplevel>> toplevels_;
};

/// Anonymous shared memory wrapped in a wl_buffer.
class ShmBuffer {
public:
    [[nodiscard]] static Result<std::unique_ptr<ShmBuffer>>
    create(wl_shm* shm, Size size, int stride, std::uint32_t format);
    ~ShmBuffer();
    ShmBuffer(const ShmBuffer&) = delete;
    ShmBuffer& operator=(const ShmBuffer&) = delete;

    [[nodiscard]] wl_buffer* handle() const { return buffer_.get(); }
    [[nodiscard]] FrameView view() const { return view_; }

private:
    ShmBuffer() = default;
    void* memory_ = nullptr;
    std::size_t bytes_ = 0;
    Proxy<wl_buffer> buffer_;
    FrameView view_;
};

/// \return the pixel format for a wl_shm format, or nothing if it is not 8-bit RGB.
[[nodiscard]] std::optional<PixelFormat> fromShmFormat(std::uint32_t format) noexcept;

} // namespace lcs::wayland
