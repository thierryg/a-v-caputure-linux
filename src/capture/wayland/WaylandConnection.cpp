// SPDX-License-Identifier: MIT
#include "capture/wayland/WaylandConnection.h"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <poll.h>
#include <sys/mman.h>

namespace lcs::wayland {
namespace {

Error connectionLost() {
    return {ErrorCode::SourceLost, "the Wayland connection was lost"};
}

const wl_output_listener kOutputListener{
    .geometry =
        [](void* data, wl_output*, std::int32_t x, std::int32_t y, std::int32_t, std::int32_t,
           std::int32_t, const char*, const char*, std::int32_t transform) {
            auto& output = *static_cast<Output*>(data);
            output.geometry.x = x;
            output.geometry.y = y;
            output.transform =
                static_cast<Transform>(transform); // Same order as the protocol enum.
        },
    .mode =
        [](void* data, wl_output*, std::uint32_t flags, std::int32_t width, std::int32_t height,
           std::int32_t) {
            if ((flags & WL_OUTPUT_MODE_CURRENT) != 0) {
                static_cast<Output*>(data)->mode = {width, height};
            }
        },
    .done = [](void*, wl_output*) {},
    .scale = [](void* data, wl_output*,
                std::int32_t factor) { static_cast<Output*>(data)->scale = factor; },
#ifdef WL_OUTPUT_NAME_SINCE_VERSION
    .name = [](void* data, wl_output*,
               const char* name) { static_cast<Output*>(data)->name = name; },
    .description = [](void*, wl_output*, const char*) {},
#endif
};

const zxdg_output_v1_listener kLogicalListener{
    .logical_position =
        [](void* data, zxdg_output_v1*, std::int32_t x, std::int32_t y) {
            auto& g = static_cast<Output*>(data)->geometry;
            g.x = x;
            g.y = y;
        },
    .logical_size =
        [](void* data, zxdg_output_v1*, std::int32_t width, std::int32_t height) {
            auto& g = static_cast<Output*>(data)->geometry;
            g.width = width;
            g.height = height;
        },
    .done = [](void*, zxdg_output_v1*) {},
    .name = [](void* data, zxdg_output_v1*,
               const char* name) { static_cast<Output*>(data)->name = name; },
    .description = [](void*, zxdg_output_v1*, const char*) {},
};

const ext_foreign_toplevel_handle_v1_listener kToplevelListener{
    .closed = [](void* data,
                 ext_foreign_toplevel_handle_v1*) { static_cast<Toplevel*>(data)->closed = true; },
    .done = [](void*, ext_foreign_toplevel_handle_v1*) {},
    .title = [](void* data, ext_foreign_toplevel_handle_v1*,
                const char* title) { static_cast<Toplevel*>(data)->title = title; },
    .app_id = [](void* data, ext_foreign_toplevel_handle_v1*,
                 const char* id) { static_cast<Toplevel*>(data)->applicationId = id; },
    .identifier = [](void* data, ext_foreign_toplevel_handle_v1*,
                     const char* id) { static_cast<Toplevel*>(data)->identifier = id; },
};

} // namespace

std::optional<PixelFormat> fromShmFormat(std::uint32_t format) noexcept {
    switch (format) {
    case WL_SHM_FORMAT_XRGB8888:
        return PixelFormat::BGRx;
    case WL_SHM_FORMAT_ARGB8888:
        return PixelFormat::BGRA;
    case WL_SHM_FORMAT_XBGR8888:
        return PixelFormat::RGBx;
    case WL_SHM_FORMAT_ABGR8888:
        return PixelFormat::RGBA;
    default:
        return std::nullopt;
    }
}

const wl_registry_listener WaylandConnection::kRegistryListener{
    .global =
        [](void* self, wl_registry* registry, std::uint32_t name, const char* interface,
           std::uint32_t version) {
            static_cast<WaylandConnection*>(self)->onGlobal(registry, name, interface, version);
        },
    .global_remove = [](void*, wl_registry*, std::uint32_t) {},
};

Result<std::unique_ptr<WaylandConnection>> WaylandConnection::open() {
    std::unique_ptr<WaylandConnection> self(new WaylandConnection);
    self->display_.reset(wl_display_connect(nullptr));
    if (!self->display_) {
        return Error(ErrorCode::UnsupportedDisplay, "cannot connect to a Wayland compositor");
    }
    self->registry_.reset(wl_display_get_registry(self->display_.get()));
    wl_registry_add_listener(self->registry_.get(), &kRegistryListener, self.get());
    // First: globals. Second: output, toplevel, and logical geometry details.
    if (const Status status = self->roundtrip(); !status) {
        return status.error();
    }
    if (self->outputManager_) {
        for (const auto& output : self->outputs_) {
            output->logical.reset(zxdg_output_manager_v1_get_xdg_output(self->outputManager_.get(),
                                                                        output->handle.get()));
            zxdg_output_v1_add_listener(output->logical.get(), &kLogicalListener, output.get());
        }
    }
    for (int i = 0; i < 2; ++i) {
        if (const Status status = self->roundtrip(); !status) {
            return status.error();
        }
    }
    for (const auto& output : self->outputs_) {
        if (output->geometry.empty()) { // No xdg-output: derive the logical size.
            const Size upright = uprightSize(output->mode, output->transform);
            output->geometry.width = upright.width / std::max(1, output->scale);
            output->geometry.height = upright.height / std::max(1, output->scale);
        }
    }
    return self;
}

WaylandConnection::~WaylandConnection() = default;

Status WaylandConnection::roundtrip() {
    if (wl_display_roundtrip(display_.get()) < 0) {
        return connectionLost();
    }
    return {};
}

void WaylandConnection::onGlobal(wl_registry* registry, std::uint32_t name, const char* interface,
                                 std::uint32_t version) {
    const auto bind = [&](auto& slot, const wl_interface& type, std::uint32_t supported) {
        if (std::strcmp(interface, type.name) == 0) {
            using T = typename std::decay_t<decltype(slot)>::element_type;
            slot.reset(static_cast<T*>(
                wl_registry_bind(registry, name, &type, std::min(version, supported))));
        }
    };
    if (std::strcmp(interface, wl_output_interface.name) == 0) {
        addOutput(registry, name, version);
        return;
    }
    bind(shm_, wl_shm_interface, 1);
    bind(outputManager_, zxdg_output_manager_v1_interface, 3);
    bind(screencopy_, zwlr_screencopy_manager_v1_interface, 3);
    bind(copyCapture_, ext_image_copy_capture_manager_v1_interface, 1);
    bind(outputSources_, ext_output_image_capture_source_manager_v1_interface, 1);
    bind(toplevelSources_, ext_foreign_toplevel_image_capture_source_manager_v1_interface, 1);
    if (std::strcmp(interface, ext_foreign_toplevel_list_v1_interface.name) == 0) {
        bind(toplevelList_, ext_foreign_toplevel_list_v1_interface, 1);
        static const ext_foreign_toplevel_list_v1_listener listener{
            .toplevel =
                [](void* self, ext_foreign_toplevel_list_v1*,
                   ext_foreign_toplevel_handle_v1* handle) {
                    static_cast<WaylandConnection*>(self)->addToplevel(handle);
                },
            .finished = [](void*, ext_foreign_toplevel_list_v1*) {},
        };
        ext_foreign_toplevel_list_v1_add_listener(toplevelList_.get(), &listener, this);
    }
}

void WaylandConnection::addOutput(wl_registry* registry, std::uint32_t name,
                                  std::uint32_t version) {
#ifdef WL_OUTPUT_NAME_SINCE_VERSION
    constexpr std::uint32_t kSupported = WL_OUTPUT_NAME_SINCE_VERSION;
#else
    constexpr std::uint32_t kSupported = 2;
#endif
    auto output = std::make_unique<Output>();
    output->handle.reset(static_cast<wl_output*>(
        wl_registry_bind(registry, name, &wl_output_interface, std::min(version, kSupported))));
    output->name = "output-" + std::to_string(name);
    wl_output_add_listener(output->handle.get(), &kOutputListener, output.get());
    outputs_.push_back(std::move(output));
}

void WaylandConnection::addToplevel(ext_foreign_toplevel_handle_v1* handle) {
    auto toplevel = std::make_unique<Toplevel>();
    toplevel->handle.reset(handle);
    ext_foreign_toplevel_handle_v1_add_listener(handle, &kToplevelListener, toplevel.get());
    toplevels_.push_back(std::move(toplevel));
}

std::vector<MonitorInfo> WaylandConnection::monitors() const {
    std::vector<MonitorInfo> monitors;
    for (const auto& output : outputs_) {
        monitors.push_back({output->name, output->geometry, false});
    }
    // Wayland has no primary monitor; use the one at the layout origin.
    std::sort(monitors.begin(), monitors.end(), [](const auto& a, const auto& b) {
        return std::pair(a.geometry.x, a.geometry.y) < std::pair(b.geometry.x, b.geometry.y);
    });
    if (!monitors.empty()) {
        monitors.front().primary = true;
    }
    return monitors;
}

Result<bool> WaylandConnection::dispatchUntil(const std::function<bool()>& done,
                                              std::chrono::milliseconds timeout) {
    const auto deadline = Clock::now() + timeout;
    wl_display* display = display_.get();
    while (!done()) {
        while (wl_display_prepare_read(display) != 0) {
            if (wl_display_dispatch_pending(display) < 0) {
                return connectionLost();
            }
        }
        if (done()) {
            wl_display_cancel_read(display);
            return true;
        }
        wl_display_flush(display);
        const auto left =
            std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now());
        pollfd descriptor{wl_display_get_fd(display), POLLIN, 0};
        const int ready =
            left.count() > 0 ? ::poll(&descriptor, 1, static_cast<int>(left.count())) : 0;
        if (ready <= 0) {
            wl_display_cancel_read(display);
            if (ready == 0) {
                return false;
            }
            if (errno == EINTR) {
                continue;
            }
            return connectionLost();
        }
        if (wl_display_read_events(display) < 0 || wl_display_dispatch_pending(display) < 0) {
            return connectionLost();
        }
    }
    return true;
}

Result<std::unique_ptr<ShmBuffer>> ShmBuffer::create(wl_shm* shm, Size size, int stride,
                                                     std::uint32_t format) {
    const auto pixelFormat = fromShmFormat(format);
    if (!pixelFormat) {
        return Error(ErrorCode::UnsupportedFeature,
                     "the compositor uses an unsupported pixel format");
    }
    if (size.empty() || stride < size.width * kBytesPerPixel) {
        return Error(ErrorCode::Internal, "the compositor announced an invalid buffer geometry");
    }
    std::unique_ptr<ShmBuffer> self(new ShmBuffer);
    self->bytes_ = static_cast<std::size_t>(stride) * static_cast<std::size_t>(size.height);
    const UniqueFd fd(::memfd_create("lcs-frame", MFD_CLOEXEC | MFD_ALLOW_SEALING));
    if (!fd.valid() || ::ftruncate(fd.get(), static_cast<off_t>(self->bytes_)) != 0) {
        return Error(ErrorCode::Internal, "cannot allocate shared memory");
    }
    void* memory = ::mmap(nullptr, self->bytes_, PROT_READ | PROT_WRITE, MAP_SHARED, fd.get(), 0);
    if (memory == MAP_FAILED) {
        return Error(ErrorCode::Internal, "cannot map shared memory");
    }
    self->memory_ = memory;
    const Proxy<wl_shm_pool> pool(
        wl_shm_create_pool(shm, fd.get(), static_cast<std::int32_t>(self->bytes_)));
    self->buffer_.reset(
        wl_shm_pool_create_buffer(pool.get(), 0, size.width, size.height, stride, format));
    self->view_ = {static_cast<const std::uint8_t*>(memory),
                   size,
                   static_cast<std::size_t>(stride),
                   *pixelFormat,
                   {}};
    return self;
}

ShmBuffer::~ShmBuffer() {
    buffer_.reset();
    if (memory_) {
        ::munmap(memory_, bytes_);
    }
}

} // namespace lcs::wayland
