// SPDX-License-Identifier: MIT
/// \file WaylandGrabbers.h
/// \brief Frame acquisition through wlr-screencopy or ext-image-copy-capture.
#pragma once

#include "capture/PacedVideoCapture.h"
#include "capture/wayland/WaylandConnection.h"

namespace lcs::wayland {

/// Captures one output or toplevel (Strategy, one implementation per protocol).
class ISourceCapture {
public:
    virtual ~ISourceCapture() = default;
    /// Requests a frame and waits for it.
    /// \return true if view() changed; false if the content is unchanged.
    [[nodiscard]] virtual Result<bool> update() = 0;
    /// Raw buffer, valid until the next update().
    [[nodiscard]] virtual FrameView view() const = 0;
    /// Orientation of view() relative to the upright picture.
    [[nodiscard]] virtual Transform transform() const = 0;
};

[[nodiscard]] std::unique_ptr<ISourceCapture>
captureWithScreencopy(WaylandConnection& connection, const Output& output, bool cursor);
[[nodiscard]] std::unique_ptr<ISourceCapture> captureWithExt(WaylandConnection& connection,
                                                             const Output& output, bool cursor);
[[nodiscard]] std::unique_ptr<ISourceCapture> captureWithExt(WaylandConnection& connection,
                                                             const Toplevel& toplevel, bool cursor);

/// Composes the outputs that intersect a logical area into one upright picture.
/// The picture uses the highest scale among them, so no detail is lost.
class DesktopGrabber final : public IFrameGrabber {
public:
    [[nodiscard]] static Result<std::unique_ptr<IFrameGrabber>> create(const CaptureTarget& target,
                                                                       bool cursor);
    Result<std::optional<FrameView>> grab() override;

private:
    struct Tile {
        std::unique_ptr<ISourceCapture> capture;
        Rect geometry; ///< Logical.
    };
    explicit DesktopGrabber(std::unique_ptr<WaylandConnection> connection)
        : connection_(std::move(connection)) {}

    std::unique_ptr<WaylandConnection> connection_; ///< Declared first: tiles refer to it.
    std::vector<Tile> tiles_;
    Rect area_;
    double scale_ = 0.0;
    Image picture_;
};

/// Captures one toplevel; requires the ext protocols.
class ToplevelGrabber final : public IFrameGrabber {
public:
    [[nodiscard]] static Result<std::unique_ptr<IFrameGrabber>> create(std::uint64_t window,
                                                                       bool cursor);
    Result<std::optional<FrameView>> grab() override;

private:
    explicit ToplevelGrabber(std::unique_ptr<WaylandConnection> connection)
        : connection_(std::move(connection)) {}
    std::unique_ptr<WaylandConnection> connection_;
    const Toplevel* toplevel_ = nullptr;
    std::unique_ptr<ISourceCapture> capture_;
    Image picture_;
};

/// Numeric identifier derived from the stable toplevel identifier.
[[nodiscard]] std::uint64_t windowId(const Toplevel& toplevel);

} // namespace lcs::wayland
