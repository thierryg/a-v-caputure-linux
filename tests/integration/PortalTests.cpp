// SPDX-License-Identifier: MIT
/// Real* run against xdg-desktop-portal, xdg-desktop-portal-wlr, PipeWire, and Sway.
/// Mock* run against mock-portal.py. The CTest entries select one group with a filter.
#include "TestSupport.h"
#include "application/FrameMailbox.h"
#include "capture/portal/PortalCaptureBackend.h"
#include "desktop/GlobalShortcuts.h"

#include <QGuiApplication>

namespace lcs {
namespace {

using namespace test;
using namespace std::chrono_literals;

struct PortalBase : testing::Test {
    std::unique_ptr<ICaptureBackend> backend;
    void connect(std::vector<MonitorInfo> monitors) {
        auto created = createPortalCaptureBackend(std::move(monitors));
        ASSERT_TRUE(created) << created.error().describe();
        backend = std::move(*created);
    }
    Result<Image> shoot(CaptureTarget target, std::stop_token stop = {}) {
        return backend->createImageCapture()->capture({std::move(target), false, true},
                                                      std::move(stop));
    }
    static VideoCaptureRequest video(CaptureTarget target) {
        return {std::move(target), 30, false, true, false};
    }
};

struct RealPortal : PortalBase {
    void SetUp() override {
        connect(
            {{"HEADLESS-1", {0, 0, 1280, 720}, true}, {"HEADLESS-2", {1280, 0, 800, 600}, false}});
    }
    static constexpr Rgba kLeft{0x20, 0x40, 0x80};
    static constexpr Rgba kRight{0x80, 0x20, 0x40};
};

TEST_F(RealPortal, TakesAScreenshot) {
    const auto image = shoot({});
    ASSERT_TRUE(image) << image.error().describe();
    EXPECT_EQ(image->size(), (Size{2080, 720}));
    EXPECT_EQ(pixelAt(image->view(), 10, 10), kLeft);
    EXPECT_EQ(pixelAt(image->view(), 1300, 10), kRight);
}

TEST_F(RealPortal, CropsMonitorsAndRegions) {
    const auto monitor = shoot({TargetKind::Monitor, "HEADLESS-2", {}, 0});
    ASSERT_TRUE(monitor);
    EXPECT_EQ(monitor->size(), (Size{800, 600}));
    EXPECT_EQ(pixelAt(monitor->view(), 0, 0), kRight);
    const auto region = shoot({TargetKind::Region, {}, {1270, 10, 20, 8}, 0});
    ASSERT_TRUE(region);
    EXPECT_EQ(pixelAt(region->view(), 9, 0), kLeft);
    EXPECT_EQ(pixelAt(region->view(), 10, 0), kRight);
}

TEST_F(RealPortal, StreamsAMonitorThroughPipeWire) {
    FrameMailbox mailbox;
    const auto capture = backend->createVideoCapture();
    const auto info = capture->start(video({TargetKind::Monitor, "", {}, 0}), mailbox, {});
    ASSERT_TRUE(info) << info.error().describe();
    EXPECT_EQ(info->size, (Size{1280, 720}));
    // The screen is static, so the compositor stays silent until something changes.
    const Image* first = mailbox.take();
    ASSERT_NE(first, nullptr);
    EXPECT_EQ(pixelAt(first->view(), 100, 100), (Rgba{0, 0, 0}));
    ASSERT_EQ(std::system("swaymsg -q -s \"$(ls $XDG_RUNTIME_DIR/sway-ipc.*)\" 'output HEADLESS-1 "
                          "background #10c020 solid_color'"),
              0);
    EXPECT_TRUE(eventually([&] {
        const Image* frame = mailbox.take();
        return frame && pixelAt(frame->view(), 100, 100) == (Rgba{0x10, 0xc0, 0x20});
    }));
    ASSERT_EQ(std::system("swaymsg -q -s \"$(ls $XDG_RUNTIME_DIR/sway-ipc.*)\" 'output HEADLESS-1 "
                          "background #204080 solid_color'"),
              0);
    capture->stop();
    EXPECT_FALSE(mailbox.endReason());
}

TEST_F(RealPortal, StreamsCanBeRestarted) {
    const auto capture = backend->createVideoCapture();
    for (int i = 0; i < 3; ++i) {
        FrameMailbox mailbox;
        const auto info = capture->start(video({TargetKind::Monitor, "", {}, 0}), mailbox, {});
        ASSERT_TRUE(info) << "round " << i << ": " << info.error().describe();
        EXPECT_TRUE(eventually([&] { return mailbox.take() != nullptr; }));
        capture->stop();
    }
}

TEST_F(RealPortal, SilentCaptureIsNotPromised) {
    EXPECT_FALSE(backend->capabilities().supports(Feature::SilentCapture));
    EXPECT_FALSE(backend->capabilities().supports(Feature::ImageActiveWindow));
    EXPECT_EQ(backend->windowProvider(), nullptr);
}

struct MockPortal : PortalBase {
    void SetUp() override { connect({{"M", {0, 0, 4, 2}, true}}); }
    static bool mode(const char* name) { return qgetenv("MOCK_MODE") == name; }
    static int leftovers() {
        int count = 0;
        for (const auto& entry : std::filesystem::directory_iterator(qgetenv("HOME").toStdString()))
            count += entry.path().filename().string().starts_with("mock-shot-") ? 1 : 0;
        return count;
    }
};

TEST_F(MockPortal, ReadsAndDeletesTheFileOfThePortal) {
    if (!mode("allow"))
        GTEST_SKIP();
    const auto image = shoot({TargetKind::Region, {}, {1, 0, 2, 2}, 0});
    ASSERT_TRUE(image) << image.error().describe();
    EXPECT_EQ(image->size(), (Size{2, 2}));
    EXPECT_EQ(pixelAt(image->view(), 0, 0), (Rgba{255, 0, 0}));
    EXPECT_EQ(pixelAt(image->view(), 1, 0), (Rgba{0, 0, 255}));
    EXPECT_EQ(leftovers(), 0);
    EXPECT_FALSE(backend->capabilities().supports(Feature::VideoWindow))
        << "the mock offers monitors only";
    EXPECT_EQ(backend->capabilities().of(Feature::VideoWindow).limitation,
              Limitation::SourceTypeNotOffered);
}

TEST_F(MockPortal, ARefusalIsReportedAndRespected) {
    if (!mode("deny"))
        GTEST_SKIP();
    const auto image = shoot({});
    ASSERT_FALSE(image);
    EXPECT_TRUE(image.error().code() == ErrorCode::PermissionDenied ||
                image.error().code() == ErrorCode::Cancelled);
    FrameMailbox mailbox;
    const auto capture = backend->createVideoCapture();
    const auto stream = capture->start(video({TargetKind::Monitor, "", {}, 0}), mailbox, {});
    ASSERT_FALSE(stream);
    EXPECT_EQ(stream.error().code(), image.error().code());
    EXPECT_EQ(mailbox.take(), nullptr);
}

TEST_F(MockPortal, AnOpenDialogCanBeCancelled) {
    if (!mode("silent"))
        GTEST_SKIP();
    std::stop_source source;
    std::jthread canceller([&source] {
        std::this_thread::sleep_for(300ms);
        source.request_stop();
    });
    const auto before = std::chrono::steady_clock::now();
    const auto image = shoot({}, source.get_token());
    ASSERT_FALSE(image);
    EXPECT_EQ(image.error().code(), ErrorCode::Cancelled);
    EXPECT_LT(std::chrono::steady_clock::now() - before, 2s);
}

TEST_F(MockPortal, ShortcutsAreBoundAndDelivered) {
    if (!mode("shortcuts"))
        GTEST_SKIP();
    auto shortcuts = createPortalShortcuts();
    ASSERT_TRUE(shortcuts) << shortcuts.error().describe();
    QString fired;
    QObject::connect(shortcuts->get(), &IGlobalShortcuts::activated, shortcuts->get(),
                     [&](const QString& id) { fired = id; });
    EXPECT_TRUE((*shortcuts)
                    ->setBindings({{QStringLiteral("capture-region"), QStringLiteral("Region"),
                                    QStringLiteral("Shift+Print")}})
                    .empty());
    EXPECT_TRUE(eventually([&] {
        QCoreApplication::processEvents();
        return !fired.isEmpty();
    }));
    EXPECT_EQ(fired, QStringLiteral("capture-region"));
}

} // namespace
} // namespace lcs

int main(int argc, char** argv) {
    const QCoreApplication app(argc, argv);
    testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
