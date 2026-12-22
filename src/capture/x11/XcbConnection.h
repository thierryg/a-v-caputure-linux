// SPDX-License-Identifier: MIT
/// \file XcbConnection.h
/// \brief RAII wrapper of an X server connection with typed replies and errors.
#pragma once

#include "core/Handle.h"
#include "core/Result.h"
#include "domain/Geometry.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <xcb/composite.h>
#include <xcb/randr.h>
#include <xcb/shm.h>
#include <xcb/xcb.h>
#include <xcb/xfixes.h>

namespace lcs::x11 {

/// Extensions negotiated with the server.
struct Extensions {
    bool shm = false;
    bool randr = false;     ///< RandR 1.5 monitors.
    bool composite = false; ///< Composite 0.2 named window pixmaps.
    bool xfixes = false;
};

/// One connection per capture object; a connection is never shared across threads.
class XcbConnection {
public:
    /// \param display X display name; empty uses $DISPLAY.
    [[nodiscard]] static Result<std::unique_ptr<XcbConnection>> open(const std::string& display);

    [[nodiscard]] xcb_connection_t* get() const noexcept { return connection_.get(); }
    [[nodiscard]] const xcb_screen_t& screen() const noexcept { return *screen_; }
    [[nodiscard]] xcb_window_t root() const noexcept { return screen_->root; }
    [[nodiscard]] const Extensions& extensions() const noexcept { return extensions_; }

    /// Current root geometry, queried because RandR can change it at run time.
    [[nodiscard]] Result<Rect> rootGeometry() const;
    /// \return the atom, or XCB_ATOM_NONE if it was never interned.
    [[nodiscard]] xcb_atom_t atom(const std::string& name) const;
    [[nodiscard]] std::string atomName(xcb_atom_t atom) const;

    /// Reads a whole 32-bit property; empty when absent.
    [[nodiscard]] std::vector<std::uint32_t> cardinals(xcb_window_t window,
                                                       const std::string& property) const;
    /// Reads a whole 8-bit property; empty when absent.
    [[nodiscard]] std::string text(xcb_window_t window, const std::string& property) const;

private:
    XcbConnection() = default;
    void negotiateExtensions();
    [[nodiscard]] MallocHandle<xcb_get_property_reply_t> property(xcb_window_t window,
                                                                  const std::string& name) const;

    CHandle<xcb_connection_t, xcb_disconnect> connection_;
    xcb_screen_t* screen_ = nullptr;
    Extensions extensions_;
};

/// Converts and frees an XCB error.
[[nodiscard]] Error toError(xcb_generic_error_t* error, ErrorCode code, const std::string& what);

} // namespace lcs::x11
