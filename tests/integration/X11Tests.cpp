// SPDX-License-Identifier: MIT
/// Runs against a real X server and window manager started by private-session.sh.
#include "TestSupport.h"
#include "application/FrameMailbox.h"
#include "capture/x11/X11CaptureBackend.h"
#include "desktop/GlobalShortcuts.h"

#include <QCoreApplication>
#include <xcb/xcb.h>

namespace lcs {
namespace {

using namespace test;
using namespace std::chrono_literals;

constexpr std::uint32_t kRed = 0xc81e1e;
constexpr std::uint32_t kGreen = 0x1ea03c;
constexpr std::uint32_t kBlue = 0x1e3cc8;
Rgba rgba(std::uint32_t c) {
    return {static_cast<int>(c >> 16 & 255), static_cast<int>(c >> 8 & 255),
            static_cast<int>(c & 255)};
}

/// X client that owns solid-color windows.
class Client {
public:
    Client()
        : c_(xcb_connect(nullptr, nullptr)),
          screen_(xcb_setup_roots_iterator(xcb_get_setup(c_)).data) {}
    ~Client() { xcb_disconnect(c_); }
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    void root(std::uint32_t color) {
        xcb_change_window_attributes(c_, screen_->root, XCB_CW_BACK_PIXEL, &color);
        xcb_clear_area(c_, 0, screen_->root, 0, 0, 0, 0);
        sync();
    }
    /// \param managed false bypasses the window manager (no decorations, exact position).
    xcb_window_t window(Rect r, std::uint32_t color, bool managed = false,
                        const std::string& title = "test") {
        // The server gives the identifiers of a closed connection to the next one. A busy window
        // manager would then apply the geometry of an old window to a new one: never reuse them.
        static int used = 0;
        for (; skipped_ < used; ++skipped_) {
            xcb_generate_id(c_);
        }
        const xcb_window_t id = xcb_generate_id(c_);
        skipped_ = ++used;
        const std::uint32_t values[] = {color, managed ? 0U : 1U};
        xcb_create_window(c_, XCB_COPY_FROM_PARENT, id, screen_->root,
                          static_cast<std::int16_t>(r.x), static_cast<std::int16_t>(r.y),
                          static_cast<std::uint16_t>(r.width), static_cast<std::uint16_t>(r.height),
                          0, XCB_WINDOW_CLASS_INPUT_OUTPUT, screen_->root_visual,
                          XCB_CW_BACK_PIXEL | XCB_CW_OVERRIDE_REDIRECT, values);
        xcb_change_property(c_, XCB_PROP_MODE_REPLACE, id, XCB_ATOM_WM_NAME, XCB_ATOM_STRING, 8,
                            static_cast<std::uint32_t>(title.size()), title.data());
        const std::string cls("tester\0Tester\0", 14);
        xcb_change_property(c_, XCB_PROP_MODE_REPLACE, id, XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 8,
                            14, cls.data());
        xcb_map_window(c_, id);
        sync();
        std::this_thread::sleep_for(150ms); // The server paints the background on exposure.
        return id;
    }
    void recolor(xcb_window_t w, std::uint32_t color) {
        xcb_change_window_attributes(c_, w, XCB_CW_BACK_PIXEL, &color);
        xcb_clear_area(c_, 0, w, 0, 0, 0, 0);
        sync();
    }
    void resize(xcb_window_t w, Size s) {
        const std::uint32_t values[] = {static_cast<std::uint32_t>(s.width),
                                        static_cast<std::uint32_t>(s.height)};
        xcb_configure_window(c_, w, XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT, values);
        sync();
    }
    void destroy(xcb_window_t w) {
        xcb_destroy_window(c_, w);
        sync();
    }
    void movePointer(int x, int y) {
        xcb_warp_pointer(c_, XCB_NONE, screen_->root, 0, 0, 0, 0, static_cast<std::int16_t>(x),
                         static_cast<std::int16_t>(y));
        sync();
    }

private:
    void sync() { free(xcb_get_input_focus_reply(c_, xcb_get_input_focus(c_), nullptr)); }
    xcb_connection_t* c_;
    xcb_screen_t* screen_;
    int skipped_ = 0; ///< Identifiers of this connection that are used or skipped.
};

struct X11 : testing::Test {
    Client client;
    std::unique_ptr<ICaptureBackend> backend;
    void SetUp() override {
        auto created = createX11CaptureBackend();
        ASSERT_TRUE(created) << created.error().describe();
        backend = std::move(*created);
        client.root(kBlue);
        client.movePointer(1200, 780);
    }
    Result<Image> shoot(CaptureTarget target, bool cursor = false, bool decorations = true) {
        return backend->createImageCapture()->capture({std::move(target), cursor, decorations}, {});
    }
};

TEST_F(X11, DescribesTheScreen) {
    const auto monitors = backend->monitorProvider().monitors();
    ASSERT_TRUE(monitors);
    ASSERT_EQ(monitors->size(), 1U);
    EXPECT_EQ((*monitors)[0].geometry, (Rect{0, 0, 1280, 800}));
    EXPECT_EQ(*backend->desktopBounds(), (Rect{0, 0, 1280, 800}));
    for (const auto f : {Feature::ImageDesktop, Feature::ImageWindow, Feature::VideoRegion,
                         Feature::WindowList, Feature::SilentCapture}) {
        EXPECT_TRUE(backend->capabilities().supports(f)) << toString(f);
    }
}

TEST_F(X11, CapturesExactPixels) {
    client.window({100, 100, 50, 40}, kRed);
    const auto image = shoot({});
    ASSERT_TRUE(image) << image.error().describe();
    EXPECT_EQ(image->size(), (Size{1280, 800}));
    EXPECT_EQ(pixelAt(image->view(), 99, 100), rgba(kBlue));
    EXPECT_EQ(pixelAt(image->view(), 100, 100), rgba(kRed));
    EXPECT_EQ(pixelAt(image->view(), 149, 139), rgba(kRed));
    EXPECT_EQ(pixelAt(image->view(), 150, 139), rgba(kBlue));
}

TEST_F(X11, CapturesARegion) {
    client.window({100, 100, 50, 40}, kRed);
    const auto image = shoot({TargetKind::Region, {}, {90, 95, 20, 10}, 0});
    ASSERT_TRUE(image);
    EXPECT_EQ(image->size(), (Size{20, 10}));
    EXPECT_EQ(pixelAt(image->view(), 9, 5), rgba(kBlue));
    EXPECT_EQ(pixelAt(image->view(), 10, 5), rgba(kRed));
}

TEST_F(X11, ClipsARegionThatLeavesTheScreen) {
    const auto image = shoot({TargetKind::Region, {}, {1270, 790, 100, 100}, 0});
    ASSERT_TRUE(image);
    EXPECT_EQ(image->size(), (Size{10, 10}));
    EXPECT_FALSE(shoot({TargetKind::Region, {}, {5000, 5000, 10, 10}, 0}));
}

TEST_F(X11, CapturesANamedMonitorOnly) {
    const auto name = backend->monitorProvider().monitors()->front().name;
    EXPECT_TRUE(shoot({TargetKind::Monitor, name, {}, 0}));
    EXPECT_TRUE(shoot({TargetKind::Monitor, "", {}, 0})) << "empty means primary";
    EXPECT_EQ(shoot({TargetKind::Monitor, "HDMI-99", {}, 0}).error().code(),
              ErrorCode::SourceUnavailable);
}

TEST_F(X11, ListsManagedWindows) {
    const auto id = client.window({200, 200, 300, 200}, kGreen, true, "Überschrift");
    const auto windows = backend->windowProvider()->windows();
    ASSERT_TRUE(windows);
    const auto it =
        std::find_if(windows->begin(), windows->end(), [id](const auto& w) { return w.id == id; });
    ASSERT_NE(it, windows->end());
    EXPECT_EQ(it->applicationClass, "Tester");
    EXPECT_GE(it->geometry.width, 300);
    EXPECT_GE(it->geometry.height, 200);
    EXPECT_FALSE(it->minimized);
}

TEST_F(X11, CapturesAWindowThatIsCovered) {
    const auto id = client.window({300, 300, 200, 100}, kGreen, true);
    client.window({250, 250, 400, 300}, kRed); // On top.
    const auto image = shoot({TargetKind::Window, {}, {}, id}, false, false);
    ASSERT_TRUE(image) << image.error().describe();
    EXPECT_EQ(image->size(), (Size{200, 100}));
    EXPECT_EQ(pixelAt(image->view(), 100, 50), rgba(kGreen));
}

TEST_F(X11, DecorationsAreOptional) {
    const auto id = client.window({300, 300, 200, 100}, kGreen, true);
    const auto with = shoot({TargetKind::Window, {}, {}, id}, false, true);
    ASSERT_TRUE(with);
    EXPECT_GT(with->size().height, 100);
    EXPECT_EQ(shoot({TargetKind::Window, {}, {}, id}, false, false)->size(), (Size{200, 100}));
}

TEST_F(X11, FindsTheActiveWindow) {
    const auto id = client.window({100, 400, 150, 80}, kGreen, true);
    ASSERT_EQ(std::system(("xdotool windowactivate --sync " + std::to_string(id)).c_str()), 0);
    const auto active = backend->windowProvider()->activeWindow();
    ASSERT_TRUE(active);
    EXPECT_EQ(active->id, id);
    const auto image = shoot({TargetKind::ActiveWindow, {}, {}, 0}, false, false);
    ASSERT_TRUE(image);
    EXPECT_EQ(image->size(), (Size{150, 80}));
}

TEST_F(X11, ReportsHiddenAndMissingWindows) {
    const auto id = client.window({100, 400, 150, 80}, kGreen, true);
    ASSERT_EQ(std::system(("xdotool windowminimize --sync " + std::to_string(id)).c_str()), 0);
    EXPECT_EQ(shoot({TargetKind::Window, {}, {}, id}).error().code(), ErrorCode::SourceHidden);
    client.destroy(id);
    EXPECT_EQ(shoot({TargetKind::Window, {}, {}, id}).error().code(), ErrorCode::SourceUnavailable);
}

TEST_F(X11, CursorIsOptional) {
    client.movePointer(640, 400);
    const CaptureTarget area{TargetKind::Region, {}, {620, 380, 40, 40}, 0};
    const auto differing = [](const Image& image) {
        int count = 0;
        for (int y = 0; y < 40; ++y)
            for (int x = 0; x < 40; ++x)
                count += pixelAt(image.view(), x, y) == rgba(kBlue) ? 0 : 1;
        return count;
    };
    EXPECT_EQ(differing(*shoot(area, false)), 0);
    EXPECT_GT(differing(*shoot(area, true)), 5);
}

struct Collector final : IFrameSink {
    FrameMailbox mailbox;
    std::atomic<int> frames{0};
    std::atomic<int> width{0};
    std::atomic<bool> ended{false};
    void onFrame(const FrameView& f) override {
        ++frames;
        width = f.size.width;
        mailbox.onFrame(f);
    }
    void onStreamEnded(const Error& e) override {
        mailbox.onStreamEnded(e);
        ended = true;
    }
};
VideoCaptureRequest videoOf(CaptureTarget target) {
    return {std::move(target), 30, false, false, false};
}

TEST_F(X11, StreamsChangesAtTheRequestedRate) {
    const auto id = client.window({0, 0, 320, 200}, kRed);
    Collector sink;
    const auto capture = backend->createVideoCapture();
    const auto info =
        capture->start(videoOf({TargetKind::Region, {}, {0, 0, 320, 200}, 0}), sink, {});
    ASSERT_TRUE(info) << info.error().describe();
    EXPECT_EQ(info->size, (Size{320, 200}));
    const int before = sink.frames;
    std::this_thread::sleep_for(1s);
    EXPECT_NEAR(sink.frames - before, 30, 4);
    client.recolor(id, kGreen);
    EXPECT_TRUE(eventually([&] {
        const Image* frame = sink.mailbox.take();
        return frame && pixelAt(frame->view(), 10, 10) == rgba(kGreen);
    }));
    capture->stop();
}

TEST_F(X11, FollowsAResizedWindow) {
    const auto id = client.window({50, 50, 200, 100}, kRed, true);
    Collector sink;
    const auto capture = backend->createVideoCapture();
    ASSERT_TRUE(capture->start(videoOf({TargetKind::Window, {}, {}, id}), sink, {}));
    EXPECT_EQ(sink.width, 200);
    client.resize(id, {260, 120});
    EXPECT_TRUE(eventually([&] { return sink.width == 260; }));
    EXPECT_FALSE(sink.ended);
}

TEST_F(X11, EndsWhenTheWindowCloses) {
    const auto id = client.window({50, 50, 200, 100}, kRed, true);
    Collector sink;
    const auto capture = backend->createVideoCapture();
    ASSERT_TRUE(capture->start(videoOf({TargetKind::Window, {}, {}, id}), sink, {}));
    client.destroy(id);
    EXPECT_TRUE(eventually([&] { return sink.ended.load(); }));
    EXPECT_EQ(sink.mailbox.endReason()->code(), ErrorCode::SourceLost);
}

TEST_F(X11, ShortcutsFireAndConflictsAreReported) {
    auto first = createX11Shortcuts();
    auto second = createX11Shortcuts();
    ASSERT_TRUE(first && second);
    const QString action = QStringLiteral("capture-region");
    const std::vector<ShortcutBinding> bindings{{action, {}, QStringLiteral("Shift+F9")}};
    EXPECT_TRUE((*first)->setBindings(bindings).empty());
    EXPECT_EQ((*second)->setBindings(bindings).count(action), 1U)
        << "the key belongs to the first client";
    QStringList fired;
    QObject::connect(first->get(), &IGlobalShortcuts::activated, first->get(),
                     [&](const QString& a) { fired << a; });
    ASSERT_EQ(std::system("xdotool key shift+F9"), 0);
    EXPECT_TRUE(eventually([&] {
        QCoreApplication::processEvents();
        return !fired.isEmpty();
    }));
    EXPECT_EQ(fired.value(0), action);
    (*first)->setBindings({});
    EXPECT_TRUE((*second)->setBindings(bindings).empty()) << "released keys are available again";
}

TEST(X11Connection, FailsCleanlyWithoutAServer) {
    const auto backend = createX11CaptureBackend(":987");
    ASSERT_FALSE(backend);
    EXPECT_EQ(backend.error().code(), ErrorCode::UnsupportedDisplay);
}

} // namespace
} // namespace lcs

int main(int argc, char** argv) {
    const QCoreApplication app(argc, argv);
    testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
