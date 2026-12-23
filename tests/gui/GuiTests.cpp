// SPDX-License-Identifier: MIT
/// Drives the real widgets with simulated input and a fake capture backend.
#include "TestSupport.h"
#include "core/ProjectInfo.h"
#include "encoding/video/MediaWriter.h"
#include "gui/Application.h"
#include "gui/GalleryPage.h"
#include "gui/MediaViewer.h"
#include "gui/Pages.h"
#include "gui/SettingsPage.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QSlider>
#include <QSpinBox>
#include <QTabBar>
#include <QTableWidget>
#include <QTest>
#include <QToolBar>
#include <QToolButton>
#include <atomic>
#include <thread>

namespace lcs {
namespace {

using namespace test;

class MemoryStore final : public ISettingsStore {
public:
    explicit MemoryStore(std::shared_ptr<Settings> s) : settings_(std::move(s)) {}
    Result<Settings> load() override { return *settings_; }
    Status save(const Settings& s) override {
        *settings_ = s;
        return {};
    }

private:
    std::shared_ptr<Settings> settings_;
};

/// 200x100 desktop: red left half, blue right half, one window at 20,20.
class FakeBackend final : public ICaptureBackend, IMonitorProvider, IWindowProvider {
public:
    struct Control {
        std::vector<CaptureTarget> targets;
        std::optional<Error> error;
        bool windows = true;
        std::shared_ptr<FakeVideoCapture::Control> video =
            std::make_shared<FakeVideoCapture::Control>();
    };
    explicit FakeBackend(std::shared_ptr<Control> c) : control_(std::move(c)) {}
    std::string name() const override { return "Fake"; }
    CapabilityMatrix capabilities() const override {
        CapabilityMatrix m;
        for (std::size_t i = 0; i < kFeatureCount; ++i)
            m.allow(static_cast<Feature>(i));
        if (!control_->windows) {
            for (const auto f :
                 {Feature::WindowList, Feature::ImageActiveWindow, Feature::VideoActiveWindow})
                m.deny(f, Limitation::WaylandSecurityModel);
        }
        return m;
    }
    std::unique_ptr<IImageCapture> createImageCapture() override {
        class Capture final : public IImageCapture {
        public:
            explicit Capture(std::shared_ptr<Control> c) : control_(std::move(c)) {}
            Result<Image> capture(const ImageCaptureRequest& request, std::stop_token) override {
                control_->targets.push_back(request.target);
                if (control_->error)
                    return *control_->error;
                Image image = solid({200, 100}, {255, 0, 0});
                for (int y = 0; y < 100; ++y)
                    for (int x = 100; x < 200; ++x)
                        setPixel(image, x, y, {0, 0, 255});
                return image;
            }

        private:
            std::shared_ptr<Control> control_;
        };
        return std::make_unique<Capture>(control_);
    }
    std::unique_ptr<IVideoCapture> createVideoCapture() override {
        return std::make_unique<FakeVideoCapture>(control_->video);
    }
    IMonitorProvider& monitorProvider() override { return *this; }
    IWindowProvider* windowProvider() override { return control_->windows ? this : nullptr; }
    Result<Rect> desktopBounds() override { return Rect{0, 0, 200, 100}; }
    Result<std::vector<MonitorInfo>> monitors() override {
        return std::vector<MonitorInfo>{{"FAKE-1", {0, 0, 200, 100}, true}};
    }
    Result<std::vector<WindowInfo>> windows() override {
        return std::vector<WindowInfo>{{42, "Editor", "editor", 1, {20, 20, 60, 40}, false}};
    }
    Result<WindowInfo> activeWindow() override { return windows()->front(); }

private:
    std::shared_ptr<Control> control_;
};

/// One second of green at 10 frames per second. \return false without a VP8 encoder.
bool writeGreenClip(const std::filesystem::path& clip) {
    VideoEncodingOptions options;
    options.container = Container::Mkv;
    options.videoCodec = VideoCodec::Vp8;
    options.framesPerSecond = 10;
    options.hardware = HardwareMode::SoftwareOnly;
    const auto encoder = createFfmpegMediaWriter();
    if (!encoder->open({clip, options, {64, 48}, false}))
        return false;
    const Image green = solid({64, 48}, {0, 200, 0}, PixelFormat::BGRx);
    const FrameView view = green.view();
    for (int i = 0; i < 10; ++i)
        EXPECT_TRUE(encoder->writeVideo(&view, i));
    EXPECT_TRUE(encoder->finish());
    return true;
}

/// Error has no default constructor, which QVariant::value() would need.
ErrorCode codeOf(const QSignalSpy& failures) {
    return static_cast<const Error*>(failures[0][0].constData())->code();
}

struct Gui : testing::Test {
    TempDir dir;
    ScopedEnv configHome{"XDG_CONFIG_HOME", dir.path().string()};
    std::shared_ptr<Settings> stored = std::make_shared<Settings>();
    std::shared_ptr<FakeBackend::Control> backend = std::make_shared<FakeBackend::Control>();
    std::shared_ptr<FakeWriter::Control> writer = std::make_shared<FakeWriter::Control>();
    std::unique_ptr<gui::AppController> controller;
    SingleInstance instance;
    std::unique_ptr<gui::Application> app;

    Gui() {
        stored->image.directory = (dir / "images").string();
        stored->video.directory = (dir / "videos").string();
        stored->capture.countdownSeconds = 0;
        stored->general.language = "en";
        stored->general.notifications = false;
        stored->performance.minimumFreeMegabytes = 16;
    }
    ~Gui() override {
        app.reset();
        controller.reset();
    }
    std::function<HardwareReport(const std::stop_token&)> detector;
    void createController(bool withBackend = true) {
        gui::ControllerDependencies d;
        if (withBackend)
            d.backend = std::make_unique<FakeBackend>(backend);
        else
            d.backendError = Error(ErrorCode::UnsupportedDisplay, "none");
        d.audio = std::make_unique<FakeAudioBackend>();
        d.store = std::make_unique<MemoryStore>(stored);
        d.history = std::make_unique<HistoryRepository>(
            QString::fromStdString((dir / "history.json").string()));
        d.writerFactory = [this] { return std::make_unique<FakeWriter>(writer); };
        d.hardwareDetector = detector;
        controller = std::make_unique<gui::AppController>(std::move(d));
    }
    gui::MainWindow& launch() {
        createController();
        app = std::make_unique<gui::Application>(*controller, instance);
        app->start({});
        return *app->mainWindow();
    }
    template <typename T>
    static T& child(QWidget& parent, const char* name) {
        T* widget = parent.findChild<T*>(QLatin1String(name));
        if (!widget)
            throw std::runtime_error(std::string("no widget ") + name);
        return *widget;
    }
    template <typename T>
    static T& child(QWidget& parent) {
        T* widget = parent.findChild<T*>();
        if (!widget)
            throw std::runtime_error("no such widget");
        return *widget;
    }
    static QWidget* overlay() {
        for (QWidget* w : QApplication::topLevelWidgets())
            if (w->objectName() == QLatin1String("selectorOverlay") && w->isVisible())
                return w;
        return nullptr;
    }
};

TEST_F(Gui, ShowsEverySection) {
    auto& window = launch();
    EXPECT_TRUE(window.isVisible());
    auto& sidebar = child<QListWidget>(window, "sidebar");
    ASSERT_EQ(sidebar.count(), 8);
    for (int i = 0; i < sidebar.count(); ++i) {
        sidebar.setCurrentRow(i);
        QApplication::processEvents();
        EXPECT_EQ(window.currentPage(), i);
        EXPECT_FALSE(window.grab().isNull());
    }
}

TEST_F(Gui, CapturesTheDesktopFromTheButton) {
    auto& window = launch();
    QSignalSpy saved(controller.get(), &gui::AppController::screenshotSaved);
    QTest::mouseClick(&child<QPushButton>(window, "captureButton"), Qt::LeftButton);
    EXPECT_TRUE(controller->busy());
    ASSERT_TRUE(saved.wait(5000));
    const QString path = saved[0][0].toString();
    const QImage image(path);
    EXPECT_EQ(image.size(), QSize(200, 100));
    EXPECT_EQ(image.pixelColor(10, 10), QColor(255, 0, 0));
    EXPECT_FALSE(controller->busy());
    EXPECT_TRUE(window.isVisible()) << "restored after hiding for the capture";
    EXPECT_EQ(controller->history().entries().size(), 1);
}

TEST_F(Gui, CopiesEachCaptureAndAgainOnRequest) {
    auto& window = launch();
    auto& copy = child<QPushButton>(window, "copyButton");
    EXPECT_FALSE(copy.isEnabled()) << "nothing to copy yet";
    QSignalSpy saved(controller.get(), &gui::AppController::screenshotSaved);
    controller->takeScreenshot({});
    ASSERT_TRUE(saved.wait(5000));
    EXPECT_EQ(QApplication::clipboard()->image().size(), QSize(200, 100)) << "on by default";
    QApplication::clipboard()->clear();
    ASSERT_TRUE(copy.isEnabled());
    copy.click();
    EXPECT_EQ(QApplication::clipboard()->image().size(), QSize(200, 100)) << "not the preview";

    Settings settings = controller->settings();
    settings.image.copyToClipboard = false;
    controller->updateSettings(settings);
    QApplication::clipboard()->clear();
    controller->takeScreenshot({});
    ASSERT_TRUE(saved.wait(5000));
    EXPECT_TRUE(QApplication::clipboard()->image().isNull());
}

TEST_F(Gui, GalleryShowsImagesAndPlaysVideos) {
    const auto clip = dir / "clip.mkv";
    if (!writeGreenClip(clip))
        GTEST_SKIP() << "no VP8 encoder";
    auto& window = launch();
    auto& page = child<gui::GalleryPage>(window);
    auto& list = child<QListWidget>(window, "galleryList");
    auto& picture = child<gui::PictureView>(page, "mediaView");
    auto& transport = child<QWidget>(page, "mediaTransport");
    window.showPage(gui::MainWindow::Gallery);
    EXPECT_EQ(list.count(), 0);
    EXPECT_FALSE(transport.isVisible());

    ASSERT_TRUE(controller->history().add(
        {QString::fromStdString(clip.string()), true, QDateTime::currentDateTime(), 1000}));
    ASSERT_TRUE(controller->history().add(
        {QStringLiteral("/nonexistent/x.png"), false, QDateTime::currentDateTime(), 0}));
    QSignalSpy saved(controller.get(), &gui::AppController::screenshotSaved);
    controller->takeScreenshot({});
    ASSERT_TRUE(saved.wait(5000));
    ASSERT_EQ(list.count(), 2) << "deleted files are left out";
    EXPECT_EQ(list.currentRow(), 0) << "the new capture is shown";
    EXPECT_EQ(picture.picture().size(), QSize(200, 100));
    EXPECT_FALSE(transport.isVisible());
    QApplication::clipboard()->clear();
    child<QPushButton>(page, "mediaCopy").click();
    EXPECT_EQ(QApplication::clipboard()->image().size(), QSize(200, 100));

    const auto& info = child<QLabel>(page, "mediaInfo");
    ASSERT_TRUE(QTest::qWaitFor([&] {
        return info.text().contains(QLatin1String("<b>Colors used</b><br>2<"));
    })) << info.text().toStdString();
    EXPECT_TRUE(info.text().contains(QString::fromUtf8("200 × 100 (2:1)")));

    list.setCurrentRow(1);
    EXPECT_TRUE(transport.isVisible());
    ASSERT_TRUE(QTest::qWaitFor([&] {
        return info.text().contains(QLatin1String("<b>Number of frames</b><br>10<"));
    })) << info.text().toStdString();
    EXPECT_TRUE(info.text().contains(QLatin1String("<b>Frames per second</b><br>10<")));
    EXPECT_TRUE(info.text().contains(QString::fromUtf8("64 × 48 (4:3)")));
    EXPECT_FALSE(info.text().contains(QLatin1String("Colors used")));
    EXPECT_FALSE(child<QPushButton>(page, "mediaCopy").isVisible());
    ASSERT_TRUE(QTest::qWaitFor([&] { return picture.picture().size() == QSize(64, 48); }));
    EXPECT_GT(picture.picture().pixelColor(30, 20).green(), 170);
    const auto& viewer = child<gui::MediaViewer>(page);
    ASSERT_NE(viewer.player(), nullptr);
    auto& play = child<QToolButton>(page, "mediaPlay");
    play.click();
    EXPECT_TRUE(viewer.player()->playing());
    ASSERT_TRUE(QTest::qWaitFor([&] { return !viewer.player()->playing(); }));
    EXPECT_EQ(child<QSlider>(page, "mediaSlider").value(), 1000);
    play.click();
    EXPECT_TRUE(viewer.player()->playing());
    window.showPage(gui::MainWindow::About);
    EXPECT_FALSE(viewer.player()->playing()) << "a hidden page is silent";
}

TEST_F(Gui, HistorySeparatesImagesAndVideosAndPreviewsThem) {
    const auto clip = dir / "clip.mkv";
    if (!writeGreenClip(clip))
        GTEST_SKIP() << "no VP8 encoder";
    auto& window = launch();
    auto& page = child<gui::HistoryPage>(window);
    auto& tabs = child<QTabBar>(page, "historyTabs");
    auto& table = child<QTableWidget>(page, "historyTable");
    auto& picture = child<gui::PictureView>(page, "mediaView");
    const auto& info = child<QLabel>(page, "mediaInfo");
    auto& gimp = child<QPushButton>(page, "openInGimp");
    const auto now = QDateTime::currentDateTime();
    ASSERT_TRUE(controller->history().add({QStringLiteral("/nonexistent/x.png"), false, now, 0}));
    ASSERT_TRUE(
        controller->history().add({QString::fromStdString(clip.string()), true, now, 1000}));
    QSignalSpy saved(controller.get(), &gui::AppController::screenshotSaved);
    controller->takeScreenshot({});
    ASSERT_TRUE(saved.wait(5000));
    window.showPage(gui::MainWindow::History);

    EXPECT_EQ(tabs.tabText(0), QStringLiteral("Images (2)"));
    EXPECT_EQ(tabs.tabText(1), QStringLiteral("Videos (1)"));
    ASSERT_EQ(table.rowCount(), 2);
    EXPECT_EQ(picture.picture().size(), QSize(200, 100));
    EXPECT_TRUE(gimp.isVisible());
    EXPECT_TRUE(info.text().contains(QString::fromUtf8("200 × 100")));
    table.selectRow(1);
    EXPECT_TRUE(picture.picture().isNull()) << "the file does not exist";
    EXPECT_FALSE(gimp.isEnabled());
    EXPECT_TRUE(info.text().isEmpty());

    tabs.setCurrentIndex(1);
    ASSERT_EQ(table.rowCount(), 1);
    EXPECT_FALSE(gimp.isVisible()) << "GIMP is for images";
    ASSERT_TRUE(QTest::qWaitFor([&] { return picture.picture().size() == QSize(64, 48); }));
    ASSERT_TRUE(QTest::qWaitFor(
        [&] { return info.text().contains(QLatin1String("<b>Number of frames</b><br>10<")); }));
    child<QToolButton>(page, "mediaPlay").click();
    EXPECT_TRUE(child<gui::MediaViewer>(page).player()->playing());

    controller->takeScreenshot({});
    ASSERT_TRUE(saved.wait(5000));
    EXPECT_EQ(tabs.currentIndex(), 0) << "a new capture is shown";
    EXPECT_EQ(table.rowCount(), 3);
    EXPECT_EQ(picture.picture().size(), QSize(200, 100));
}

TEST_F(Gui, FileActionsFollowTheCapture) {
    auto& window = launch();
    auto* page = window.findChild<gui::ImagePage*>();
    ASSERT_NE(page, nullptr);
    for (const char* name : {"openFile", "openWith", "showInFolder"})
        EXPECT_FALSE(child<QPushButton>(*page, name).isEnabled()) << name;
    QSignalSpy saved(controller.get(), &gui::AppController::screenshotSaved);
    controller->takeScreenshot({});
    ASSERT_TRUE(saved.wait(5000));
    for (const char* name : {"openFile", "openWith", "showInFolder"})
        EXPECT_TRUE(child<QPushButton>(*page, name).isEnabled()) << name;
}

TEST_F(Gui, AboutPageShowsTheLicense) {
    auto& window = launch();
    window.showPage(gui::MainWindow::About);
    EXPECT_TRUE(child<QLabel>(window, "aboutText").text().contains(QLatin1String("License: MIT")));
    EXPECT_TRUE(child<QPlainTextEdit>(window, "aboutLicense")
                    .toPlainText()
                    .startsWith(QLatin1String("MIT License")));
}

TEST_F(Gui, AboutDialogShowsTheProjectPageAndTheLicense) {
    auto& window = launch();
    child<QPushButton>(window, "aboutButton").click();
    auto* dialog = window.findChild<QDialog*>(QStringLiteral("aboutDialog"));
    ASSERT_NE(dialog, nullptr);
    EXPECT_TRUE(dialog->isVisible());
    const QString text = child<QLabel>(*dialog, "aboutText").text();
    EXPECT_TRUE(text.contains(QLatin1String(project::kHomepage)));
    EXPECT_TRUE(QLatin1String(project::kHomepage).startsWith(QLatin1String("https://github.com/")));
    EXPECT_TRUE(text.contains(QLatin1String(project::kVersion)));
    const QString license = child<QPlainTextEdit>(*dialog, "licenseText").toPlainText();
    EXPECT_TRUE(license.contains(QLatin1String("MIT License")));
    EXPECT_TRUE(license.contains(QLatin1String("WITHOUT WARRANTY OF ANY KIND")));
    child<QPushButton>(window, "aboutButton").click();
    EXPECT_EQ(window.findChildren<QDialog*>(QStringLiteral("aboutDialog")).size(), 1);
}

TEST_F(Gui, ShowsTheHardwareFoundAtStartup) {
    std::atomic<std::thread::id> thread;
    detector = [&thread](const std::stop_token&) {
        thread = std::this_thread::get_id();
        HardwareReport report;
        report.graphics.known = true;
        GpuDevice gpu;
        gpu.name = "Test GPU 9000";
        report.graphics.gpus.push_back(gpu);
        report.encoders.push_back({VideoCodec::Hevc,
                                   {{"hevc_vaapi", HardwareMode::VaApi, false, "broken"},
                                    {"hevc_nvenc", HardwareMode::Nvenc, true, "usable"}}});
        return report;
    };
    createController();
    QSignalSpy detected(controller.get(), &gui::AppController::hardwareDetected);
    app = std::make_unique<gui::Application>(*controller, instance);
    app->start({});
    const auto& label = child<QLabel>(*app->mainWindow(), "encoderLabel");
    ASSERT_TRUE(detected.count() > 0 || detected.wait(5000)) << "the detection starts by itself";
    EXPECT_NE(thread.load(), std::this_thread::get_id()) << "the window must not wait";
    EXPECT_TRUE(label.text().contains(QLatin1String("Test GPU 9000")));
    EXPECT_TRUE(label.text().contains(QLatin1String("NVIDIA NVENC")));
}

TEST_F(Gui, EndsDuringTheHardwareDetection) {
    std::atomic<bool> running = false;
    detector = [&running](const std::stop_token& stop) {
        running = true;
        while (!stop.stop_requested())
            std::this_thread::yield();
        return HardwareReport{};
    };
    launch();
    ASSERT_TRUE(eventually([&] { return running.load(); }));
    controller->shutdown(); // Must return.
    EXPECT_FALSE(controller->hardware());
}

TEST_F(Gui, HidesItselfDuringACapture) {
    auto& window = launch();
    bool visible = true;
    QObject::connect(controller.get(), &gui::AppController::captureAboutToStart, controller.get(),
                     [&] { visible = window.isVisible(); });
    QSignalSpy saved(controller.get(), &gui::AppController::screenshotSaved);
    controller->takeScreenshot({});
    ASSERT_TRUE(saved.wait(5000));
    EXPECT_FALSE(visible);
}

TEST_F(Gui, RegionSelectionByMouse) {
    launch();
    QSignalSpy saved(controller.get(), &gui::AppController::screenshotSaved);
    controller->takeScreenshot({TargetKind::Region, {}, {}, 0});
    ASSERT_TRUE(QTest::qWaitFor([] { return overlay() != nullptr; }));
    QWidget* w = overlay();
    // The overlay shows the 200x100 picture on the whole screen.
    const auto at = [w](int x, int y) {
        return QPoint(x * w->width() / 200, y * w->height() / 100);
    };
    QTest::mousePress(w, Qt::LeftButton, {}, at(80, 20));
    // QTest::mouseMove() moves the real pointer, which the offscreen platform lacks.
    QMouseEvent move(QEvent::MouseMove, at(120, 60), w->mapToGlobal(at(120, 60)), Qt::NoButton,
                     Qt::LeftButton, {});
    QApplication::sendEvent(w, &move);
    QTest::mouseRelease(w, Qt::LeftButton, {}, at(120, 60));
    QTest::keyClick(w, Qt::Key_Return);
    ASSERT_TRUE(saved.wait(5000));
    const QImage image(saved[0][0].toString());
    EXPECT_NEAR(image.width(), 40, 1);
    EXPECT_NEAR(image.height(), 40, 1);
    EXPECT_EQ(image.pixelColor(2, 2), QColor(255, 0, 0));
    EXPECT_EQ(image.pixelColor(image.width() - 2, 2), QColor(0, 0, 255));
}

QWidget* panel() {
    for (QWidget* w : QApplication::topLevelWidgets())
        if (w->objectName() == QLatin1String("capturePanel") && w->isVisible())
            return w;
    return nullptr;
}

TEST_F(Gui, PrintKeyAsksWhatToCapture) {
    launch();
    controller->performAction(QStringLiteral("capture-menu"));
    ASSERT_NE(panel(), nullptr);
    EXPECT_TRUE(backend->targets.empty()) << "nothing is captured before the choice";
    EXPECT_FALSE(child<QComboBox>(*panel(), "systemCombo").isVisible()) << "images are silent";
    for (const char* name : {"panel-desktop", "panel-region", "panel-window"})
        EXPECT_TRUE(child<QToolButton>(*panel(), name).isEnabled()) << name;
    QSignalSpy saved(controller.get(), &gui::AppController::screenshotSaved);
    child<QToolButton>(*panel(), "panel-desktop").click();
    child<QPushButton>(*panel(), "panelStart").click();
    EXPECT_EQ(panel(), nullptr) << "the panel is not in the picture";
    ASSERT_TRUE(saved.wait(5000));
    EXPECT_EQ(backend->targets.back().kind, TargetKind::Desktop);
}

TEST_F(Gui, PanelLeadsToTheRegionSelection) {
    launch();
    controller->performAction(QStringLiteral("capture-menu"));
    child<QToolButton>(*panel(), "panel-region").click();
    child<QPushButton>(*panel(), "panelStart").click();
    ASSERT_TRUE(QTest::qWaitFor([] { return overlay() != nullptr; }));
    controller->performAction(QStringLiteral("capture-menu"));
    EXPECT_EQ(panel(), nullptr) << "a second Print does not disturb the selection";
    QTest::keyClick(overlay(), Qt::Key_Escape);
}

TEST_F(Gui, PanelRecordsAVideoWithTheChosenSourcesAndStopsIt) {
    stored->video.recordSystemAudio = false;
    auto& window = launch();
    controller->performAction(QStringLiteral("capture-menu"));
    child<QToolButton>(*panel(), "panelVideo").click();
    auto& system = child<QComboBox>(*panel(), "systemCombo");
    auto& microphone = child<QComboBox>(*panel(), "microphoneCombo");
    auto& application = child<QComboBox>(*panel(), "applicationCombo");
    EXPECT_TRUE(system.isVisible());
    EXPECT_EQ(system.currentIndex(), 0) << "starts with the setting: not recorded";
    system.setCurrentIndex(system.findText(QStringLiteral("Test speakers")));
    microphone.setCurrentIndex(microphone.findText(QStringLiteral("Test microphone")));
    application.setCurrentIndex(application.findText(QStringLiteral("Test player")));
    QSignalSpy saved(controller.get(), &gui::AppController::recordingSaved);
    child<QToolButton>(*panel(), "panel-desktop").click();
    child<QPushButton>(*panel(), "panelStart").click();
    ASSERT_TRUE(QTest::qWaitFor(
        [&] { return controller->recordingStatus().state == RecordingState::Recording; }));
    std::vector<std::string> ids;
    for (const auto& source : static_cast<FakeAudioBackend&>(controller->audio()).started)
        ids.push_back(source.kind == AudioSourceKind::Application ? source.description : source.id);
    std::sort(ids.begin(), ids.end());
    EXPECT_EQ(ids, (std::vector<std::string>{"Test player", "mic", "out.monitor"}));
    controller->performAction(QStringLiteral("capture-menu"));
    ASSERT_NE(panel(), nullptr);
    child<QPushButton>(*panel(), "panelStop").click();
    ASSERT_TRUE(saved.wait(5000));
    // The choice is remembered, and the other pages follow instead of undoing it.
    EXPECT_EQ(stored->video.systemAudio, "out.monitor");
    EXPECT_EQ(stored->video.microphone, "mic");
    EXPECT_EQ(child<QComboBox>(window, "systemCombo").currentText(),
              QStringLiteral("Test speakers"));
    child<QPushButton>(*window.findChild<gui::SettingsPage*>(), "applySettings").click();
    EXPECT_EQ(stored->video.systemAudio, "out.monitor");
    EXPECT_TRUE(stored->video.recordMicrophone);
}

TEST_F(Gui, PrintThenEnterTakesTheDefaultTarget) {
    stored->capture.target = TargetKind::Desktop;
    launch();
    controller->performAction(QStringLiteral("capture-menu"));
    child<QToolButton>(*panel(), "panel-window").click();
    EXPECT_NE(panel(), nullptr) << "a choice alone starts nothing";
    child<QToolButton>(*panel(), "panel-desktop").click();
    QSignalSpy saved(controller.get(), &gui::AppController::screenshotSaved);
    QTest::keyClick(panel(), Qt::Key_Return);
    ASSERT_TRUE(saved.wait(5000));
    EXPECT_EQ(backend->targets.back().kind, TargetKind::Desktop);
}

TEST_F(Gui, EscapeClosesThePanel) {
    launch();
    controller->performAction(QStringLiteral("capture-menu"));
    QTest::keyClick(panel(), Qt::Key_Escape);
    EXPECT_EQ(panel(), nullptr);
    EXPECT_FALSE(controller->busy());
    EXPECT_TRUE(backend->targets.empty());
}

TEST_F(Gui, EscapeCancelsTheSelection) {
    launch();
    QSignalSpy failed(controller.get(), &gui::AppController::failed);
    controller->takeScreenshot({TargetKind::Region, {}, {}, 0});
    ASSERT_TRUE(QTest::qWaitFor([] { return overlay() != nullptr; }));
    QTest::keyClick(overlay(), Qt::Key_Escape);
    ASSERT_EQ(failed.count(), 1);
    EXPECT_EQ(codeOf(failed), ErrorCode::Cancelled);
    EXPECT_FALSE(controller->busy());
    EXPECT_FALSE(std::filesystem::exists(dir / "images"));
}

TEST_F(Gui, RegionIsConfirmedOrCancelledWithTheButtons) {
    launch();
    const auto drag = [] {
        QWidget* w = overlay();
        const auto at = [w](int x, int y) {
            return QPoint(x * w->width() / 200, y * w->height() / 100);
        };
        QTest::mousePress(w, Qt::LeftButton, {}, at(20, 20));
        QMouseEvent move(QEvent::MouseMove, at(120, 60), w->mapToGlobal(at(120, 60)), Qt::NoButton,
                         Qt::LeftButton, {});
        QApplication::sendEvent(w, &move);
        EXPECT_FALSE(child<QWidget>(*w, "selectorButtons").isVisible()) << "not while dragging";
        QTest::mouseRelease(w, Qt::LeftButton, {}, at(120, 60));
        auto& buttons = child<QWidget>(*w, "selectorButtons");
        EXPECT_TRUE(buttons.isVisible());
        EXPECT_TRUE(w->rect().contains(buttons.geometry()));
    };
    QSignalSpy saved(controller.get(), &gui::AppController::screenshotSaved);
    controller->takeScreenshot({TargetKind::Region, {}, {}, 0});
    ASSERT_TRUE(QTest::qWaitFor([] { return overlay() != nullptr; }));
    EXPECT_FALSE(child<QWidget>(*overlay(), "selectorButtons").isVisible()) << "nothing selected";
    drag();
    QTest::mouseClick(&child<QPushButton>(*overlay(), "selectorConfirm"), Qt::LeftButton);
    ASSERT_TRUE(saved.wait(5000));
    EXPECT_NEAR(QImage(saved[0][0].toString()).width(), 100, 1);

    QSignalSpy failed(controller.get(), &gui::AppController::failed);
    controller->takeScreenshot({TargetKind::Region, {}, {}, 0});
    ASSERT_TRUE(QTest::qWaitFor([] { return overlay() != nullptr; }));
    drag();
    QTest::mouseClick(&child<QPushButton>(*overlay(), "selectorCancel"), Qt::LeftButton);
    ASSERT_EQ(failed.count(), 1);
    EXPECT_EQ(codeOf(failed), ErrorCode::Cancelled);
}

TEST_F(Gui, PicksAWindowWithTheMouse) {
    launch();
    QSignalSpy saved(controller.get(), &gui::AppController::screenshotSaved);
    controller->takeScreenshot({TargetKind::Window, {}, {}, 0});
    ASSERT_TRUE(QTest::qWaitFor([] { return overlay() != nullptr; }));
    QWidget* w = overlay();
    QTest::mouseClick(w, Qt::LeftButton, {}, {30 * w->width() / 200, 30 * w->height() / 100});
    ASSERT_TRUE(saved.wait(5000));
    EXPECT_EQ(backend->targets.back().window, 42U);
}

TEST_F(Gui, ReportsCaptureErrors) {
    launch();
    backend->error = Error(ErrorCode::PermissionDenied, "refused");
    controller->takeScreenshot({});
    ASSERT_TRUE(QTest::qWaitFor(
        [] { return qobject_cast<QMessageBox*>(QApplication::activeModalWidget()) != nullptr; }));
    auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
    EXPECT_FALSE(box->text().isEmpty());
    box->close();
    EXPECT_FALSE(controller->busy());
}

TEST_F(Gui, RecordsPausesAndStops) {
    auto& window = launch();
    window.showPage(gui::MainWindow::VideoRecording);
    auto& start = child<QPushButton>(window, "startButton");
    auto& pause = child<QPushButton>(window, "pauseButton");
    auto& stop = child<QPushButton>(window, "stopButton");
    EXPECT_FALSE(pause.isEnabled());
    EXPECT_FALSE(stop.isEnabled());
    QSignalSpy saved(controller.get(), &gui::AppController::recordingSaved);
    QTest::mouseClick(&start, Qt::LeftButton);
    ASSERT_TRUE(QTest::qWaitFor([&] { return pause.isEnabled(); }));
    EXPECT_FALSE(start.isEnabled());
    QWidget* indicator = nullptr;
    for (QWidget* w : QApplication::topLevelWidgets())
        if (w->objectName() == QLatin1String("recordingIndicator"))
            indicator = w;
    ASSERT_NE(indicator, nullptr);
    EXPECT_TRUE(indicator->isVisible()) << "a recording is always indicated";
    QTest::mouseClick(&pause, Qt::LeftButton);
    ASSERT_TRUE(QTest::qWaitFor(
        [&] { return controller->recordingStatus().state == RecordingState::Paused; }));
    EXPECT_TRUE(indicator->isVisible());
    controller->performAction(QStringLiteral("record-pause"));
    ASSERT_TRUE(QTest::qWaitFor(
        [&] { return controller->recordingStatus().state == RecordingState::Recording; }));
    controller->stopRecording();
    ASSERT_TRUE(saved.wait(5000));
    EXPECT_TRUE(std::filesystem::exists(saved[0][0].toString().toStdString()));
    ASSERT_TRUE(QTest::qWaitFor([&] { return start.isEnabled(); }));
    EXPECT_FALSE(indicator->isVisible());
    EXPECT_TRUE(controller->history().entries().front().video);
}

TEST_F(Gui, ShutdownFinalizesARecording) {
    launch();
    controller->startRecording({});
    ASSERT_TRUE(QTest::qWaitFor([&] { return writer->frames() > 2; }));
    controller->shutdown();
    EXPECT_TRUE(writer->finished);
    EXPECT_FALSE(std::filesystem::is_empty(dir / "videos"));
}

TEST_F(Gui, SettingsAreAppliedOnlyOnRequest) {
    auto& window = launch();
    auto* page = window.findChild<gui::SettingsPage*>();
    ASSERT_NE(page, nullptr);
    auto& quality = child<QSpinBox>(*page, "jpegQuality");
    EXPECT_EQ(quality.value(), stored->image.encoding.jpegQuality);
    quality.setValue(55);
    EXPECT_NE(stored->image.encoding.jpegQuality, 55);
    child<QPushButton>(*page, "applySettings").click();
    EXPECT_EQ(stored->image.encoding.jpegQuality, 55);
}

TEST_F(Gui, EverySettingHasAnEditor) {
    auto& window = launch();
    auto* page = window.findChild<gui::SettingsPage*>();
    for (const char* name : {"language",
                             "theme",
                             "defaultMode",
                             "filenamePattern",
                             "confirmOverwrite",
                             "notifications",
                             "trayEnabled",
                             "startAtLogin",
                             "imageFormat",
                             "pngCompression",
                             "pngStrategy",
                             "jpegQuality",
                             "jpegSubsampling",
                             "jpegProgressive",
                             "tiffCompression",
                             "embedMetadata",
                             "copyToClipboard",
                             "postAction",
                             "container",
                             "videoCodec",
                             "hardware",
                             "framesPerSecond",
                             "videoWidth",
                             "videoHeight",
                             "rateControl",
                             "videoQuality",
                             "videoBitrate",
                             "preset",
                             "profile",
                             "pixelFormat",
                             "colorSpace",
                             "colorRange",
                             "gopSize",
                             "fastStart",
                             "stopAfterSeconds",
                             "stopAfterMegabytes",
                             "recordSystemAudio",
                             "recordMicrophone",
                             "systemGain",
                             "microphoneGain",
                             "audioCodec",
                             "audioBitrate",
                             "audioSampleRate",
                             "audioChannels",
                             "audioOffset",
                             "backend",
                             "defaultTarget",
                             "defaultMonitor",
                             "cursorInImages",
                             "cursorInVideos",
                             "highlightClicks",
                             "windowDecorations",
                             "hideMainWindow",
                             "delaySeconds",
                             "countdownSeconds",
                             "shortcutsEnabled",
                             "shortcut-capture-menu",
                             "shortcut-capture-region",
                             "encoderThreads",
                             "audioBuffer",
                             "imageDirectory",
                             "videoDirectory",
                             "minimumFree",
                             "logLevel",
                             "logToFile",
                             "logToSyslog"}) {
        EXPECT_NE(page->findChild<QWidget*>(QLatin1String(name)), nullptr) << name;
    }
}

TEST_F(Gui, ContainerChangeKeepsCodecsCompatible) {
    auto& window = launch();
    auto* page = window.findChild<gui::SettingsPage*>();
    auto& container = child<QComboBox>(*page, "container");
    container.setCurrentIndex(container.findData(static_cast<int>(Container::WebM)));
    QApplication::processEvents();
    EXPECT_TRUE(page->working().video.encoding.validate());
    auto& codec = child<QComboBox>(*page, "videoCodec");
    EXPECT_EQ(codec.findData(static_cast<int>(VideoCodec::H264)), -1);
}

TEST_F(Gui, StartAtLoginWritesTheAutostartEntry) {
    auto& window = launch();
    auto* page = window.findChild<gui::SettingsPage*>();
    child<QCheckBox>(*page, "startAtLogin").setChecked(true);
    child<QPushButton>(*page, "applySettings").click();
    EXPECT_TRUE(std::filesystem::exists(dir / "autostart/org.linuxcapture.Studio.desktop"));
    EXPECT_TRUE(stored->general.trayEnabled);
}

TEST_F(Gui, UnsupportedTargetsAreDisabledWithAReason) {
    backend->windows = false;
    auto& window = launch();
    auto& button = child<QToolButton>(window, "target-active-window");
    EXPECT_FALSE(button.isEnabled());
    EXPECT_FALSE(button.toolTip().isEmpty());
    EXPECT_TRUE(child<QToolButton>(window, "target-desktop").isEnabled());
}

TEST_F(Gui, WorksWithoutABackend) {
    createController(false);
    gui::MainWindow window(*controller);
    window.show();
    EXPECT_FALSE(child<QPushButton>(window, "captureButton").isEnabled());
    QSignalSpy failed(controller.get(), &gui::AppController::failed);
    controller->takeScreenshot({});
    EXPECT_EQ(failed.count(), 1);
}

TEST_F(Gui, SecondCaptureIsRejectedWhileBusy) {
    launch();
    QSignalSpy failed(controller.get(), &gui::AppController::failed);
    QSignalSpy saved(controller.get(), &gui::AppController::screenshotSaved);
    controller->takeScreenshot({});
    controller->takeScreenshot({});
    ASSERT_EQ(failed.count(), 1);
    EXPECT_EQ(codeOf(failed), ErrorCode::InvalidState);
    ASSERT_TRUE(saved.wait(5000));
}

TEST_F(Gui, ThemesChangeThePalette) {
    launch();
    gui::Application::applyTheme(Theme::Dark);
    EXPECT_LT(QApplication::palette().color(QPalette::Window).lightness(), 100);
    gui::Application::applyTheme(Theme::Light);
    EXPECT_GT(QApplication::palette().color(QPalette::Window).lightness(), 200);
    gui::Application::applyTheme(Theme::System);
}

class Languages : public Gui, public testing::WithParamInterface<const char*> {};
TEST_P(Languages, SwitchAtRuntimeAndPersist) {
    launch();
    app->mainWindow()->showPage(gui::MainWindow::SettingsSection);
    const QString english = child<QListWidget>(*app->mainWindow(), "sidebar")
                                .item(gui::MainWindow::SettingsSection)
                                ->text();
    auto* page = app->mainWindow()->findChild<gui::SettingsPage*>();
    auto& language = child<QComboBox>(*page, "language");
    language.setCurrentIndex(language.findData(QLatin1String(GetParam())));
    child<QPushButton>(*page, "applySettings").click();
    QApplication::processEvents();
    EXPECT_EQ(stored->general.language, GetParam());
    EXPECT_NE(child<QListWidget>(*app->mainWindow(), "sidebar")
                  .item(gui::MainWindow::SettingsSection)
                  ->text(),
              english);
    EXPECT_EQ(app->mainWindow()->currentPage(), gui::MainWindow::SettingsSection)
        << "the page is kept";
    app->applyLanguage("en");
}
INSTANTIATE_TEST_SUITE_P(Translations, Languages,
                         testing::Values("fr", "es", "de", "nl", "pt", "it"),
                         [](const auto& tested) { return std::string(tested.param); });

} // namespace
} // namespace lcs

int main(int argc, char** argv) {
    // Never open windows on the desktop of the person who builds the project.
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
    QApplication app(argc, argv);
    testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
