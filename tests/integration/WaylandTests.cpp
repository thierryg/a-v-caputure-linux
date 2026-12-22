// SPDX-License-Identifier: MIT
/// Runs against a headless Sway with two outputs started by private-session.sh:
/// HEADLESS-1 is 1280x720 at 0,0 and #204080; HEADLESS-2 is 800x600 at 1280,0 and #802040.
#include "TestSupport.h"
#include "application/FrameMailbox.h"
#include "capture/wayland/WaylandCaptureBackend.h"

namespace lcs {
namespace {

using namespace test;

constexpr Rgba kLeft{0x20, 0x40, 0x80};
constexpr Rgba kRight{0x80, 0x20, 0x40};

struct Wayland : testing::Test {
    std::unique_ptr<ICaptureBackend> backend;
    void SetUp() override {
        auto created = createWaylandCaptureBackend();
        ASSERT_TRUE(created) << created.error().describe();
        backend = std::move(*created);
        // The compositor draws its backgrounds some time after it accepts connections.
        ASSERT_TRUE(eventually([&] {
            const auto image = shoot({});
            return image && image->size() == Size{2080, 720} &&
                   pixelAt(image->view(), 5, 5) == kLeft &&
                   pixelAt(image->view(), 1285, 5) == kRight;
        })) << "the test session never showed its backgrounds";
    }
    /// Repeats the capture until the compositor has applied a change.
    Result<Image> shootUntil(const CaptureTarget& target, Size size, int x, int y, Rgba color) {
        Result<Image> image = shoot(target);
        eventually([&] {
            image = shoot(target);
            return image && image->size() == size && pixelAt(image->view(), x, y) == color;
        });
        return image;
    }
    Result<Image> shoot(CaptureTarget target) {
        return backend->createImageCapture()->capture({std::move(target), false, true}, {});
    }
    static void sway(const std::string& command) {
        ASSERT_EQ(
            std::system(
                ("swaymsg -q -s \"$(ls $XDG_RUNTIME_DIR/sway-ipc.*)\" '" + command + "'").c_str()),
            0);
    }
};

TEST_F(Wayland, ListsOutputsWithLogicalGeometry) {
    const auto monitors = backend->monitorProvider().monitors();
    ASSERT_TRUE(monitors);
    ASSERT_EQ(monitors->size(), 2U);
    EXPECT_EQ((*monitors)[0].name, "HEADLESS-1");
    EXPECT_EQ((*monitors)[0].geometry, (Rect{0, 0, 1280, 720}));
    EXPECT_TRUE((*monitors)[0].primary);
    EXPECT_EQ((*monitors)[1].geometry, (Rect{1280, 0, 800, 600}));
    EXPECT_EQ(*backend->desktopBounds(), (Rect{0, 0, 2080, 720}));
}

TEST_F(Wayland, ComposesTheDesktop) {
    const auto image = shoot({});
    ASSERT_TRUE(image) << image.error().describe();
    EXPECT_EQ(image->size(), (Size{2080, 720}));
    EXPECT_EQ(pixelAt(image->view(), 1279, 300), kLeft);
    EXPECT_EQ(pixelAt(image->view(), 1280, 300), kRight);
    EXPECT_EQ(pixelAt(image->view(), 1500, 700), (Rgba{0, 0, 0}))
        << "no monitor covers this corner";
}

TEST_F(Wayland, CapturesMonitorsAndRegions) {
    const auto monitor = shoot({TargetKind::Monitor, "HEADLESS-2", {}, 0});
    ASSERT_TRUE(monitor);
    EXPECT_EQ(monitor->size(), (Size{800, 600}));
    EXPECT_EQ(pixelAt(monitor->view(), 5, 5), kRight);
    const auto region = shoot({TargetKind::Region, {}, {1270, 10, 20, 8}, 0});
    ASSERT_TRUE(region);
    EXPECT_EQ(region->size(), (Size{20, 8}));
    EXPECT_EQ(pixelAt(region->view(), 9, 0), kLeft);
    EXPECT_EQ(pixelAt(region->view(), 10, 0), kRight);
    EXPECT_EQ(shoot({TargetKind::Monitor, "nope", {}, 0}).error().code(),
              ErrorCode::SourceUnavailable);
    EXPECT_FALSE(shoot({TargetKind::Region, {}, {9000, 0, 10, 10}, 0}));
}

TEST_F(Wayland, HandlesRotationAndScale) {
    sway("output HEADLESS-2 transform 90");
    const auto rotated =
        shootUntil({TargetKind::Monitor, "HEADLESS-2", {}, 0}, {600, 800}, 599, 799, kRight);
    sway("output HEADLESS-2 transform normal scale 2");
    const auto scaled = shootUntil({}, {3360, 1440}, 2570, 100, kRight);
    sway("output HEADLESS-2 scale 1");
    ASSERT_TRUE(rotated && scaled);
    EXPECT_EQ(rotated->size(), (Size{600, 800}));
    EXPECT_EQ(pixelAt(rotated->view(), 599, 799), kRight);
    // The logical desktop is 1680x720; the picture uses the highest density.
    EXPECT_EQ(scaled->size(), (Size{3360, 1440}));
    EXPECT_EQ(pixelAt(scaled->view(), 100, 100), kLeft);
    EXPECT_EQ(pixelAt(scaled->view(), 2570, 100), kRight);
}

TEST_F(Wayland, DeclaresWhatTheProtocolCannotDo) {
    const auto matrix = backend->capabilities();
    EXPECT_TRUE(matrix.supports(Feature::VideoRegion));
    EXPECT_FALSE(matrix.supports(Feature::ImageActiveWindow));
    EXPECT_EQ(matrix.of(Feature::ImageActiveWindow).limitation, Limitation::WaylandSecurityModel);
    EXPECT_EQ(shoot({TargetKind::ActiveWindow, {}, {}, 0}).error().code(),
              ErrorCode::UnsupportedFeature);
}

TEST_F(Wayland, StreamsAndSeesChanges) {
    FrameMailbox mailbox;
    const auto capture = backend->createVideoCapture();
    const auto info = capture->start(
        {{TargetKind::Monitor, "HEADLESS-1", {}, 0}, 30, false, true, false}, mailbox, {});
    ASSERT_TRUE(info) << info.error().describe();
    EXPECT_EQ(info->size, (Size{1280, 720}));
    sway("output HEADLESS-1 background #10c020 solid_color");
    EXPECT_TRUE(eventually([&] {
        const Image* frame = mailbox.take();
        return frame && pixelAt(frame->view(), 640, 360) == (Rgba{0x10, 0xc0, 0x20});
    }));
    capture->stop();
    sway("output HEADLESS-1 background #204080 solid_color");
    EXPECT_FALSE(mailbox.endReason());
}

TEST(WaylandConnection, FailsCleanlyWithoutACompositor) {
    const ScopedEnv display("WAYLAND_DISPLAY", "wayland-does-not-exist");
    EXPECT_EQ(createWaylandCaptureBackend().error().code(), ErrorCode::UnsupportedDisplay);
}

} // namespace
} // namespace lcs
