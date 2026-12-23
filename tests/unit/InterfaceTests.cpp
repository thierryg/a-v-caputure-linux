// SPDX-License-Identifier: MIT
#include "TestSupport.h"
#include "cli/CommandLine.h"
#include "desktop/Autostart.h"
#include "desktop/ExternalApplications.h"
#include "desktop/GlobalShortcuts.h"
#include "desktop/SingleInstance.h"
#include "gui/RegionModel.h"

#include <X11/keysym.h>
#include <xcb/xproto.h>

#include <QCoreApplication>
namespace lcs {
namespace {

using namespace test;
using gui::RegionModel;
using Mode = CommandLine::Mode;

Result<CommandLine> parse(QStringList arguments) {
    arguments.prepend(QStringLiteral("linux-capture-studio"));
    return parseCommandLine(arguments);
}
QStringList words(const char* text) {
    return QString::fromUtf8(text).split(QLatin1Char(' '), Qt::SkipEmptyParts);
}

TEST(ExternalApplications, ExpandsTheExecKey) {
    const QString file = QStringLiteral("/tmp/a b%20.png");
    const auto expand = [&file](const char* exec) {
        return commandLine({QStringLiteral("x.desktop"), QStringLiteral("My App"),
                            QStringLiteral("my-icon"), QString::fromUtf8(exec),
                            QStringLiteral("/x.desktop")},
                           file)
            .join(QLatin1Char('|'))
            .toStdString();
    };
    EXPECT_EQ(expand("gimp-2.10 %U"), "gimp-2.10|file:///tmp/a%20b%2520.png");
    EXPECT_EQ(expand("app --name %c %i -- %f"),
              "app|--name|My App|--icon|my-icon|--|/tmp/a b%20.png");
    EXPECT_EQ(expand(R"("/opt/My App/run" "say \"hi\"" 100%% %F)"),
              "/opt/My App/run|say \"hi\"|100%|/tmp/a b%20.png");
    EXPECT_EQ(expand("viewer %m"), "viewer|/tmp/a b%20.png") << "the file is always passed";
}

TEST(ExternalApplications, FollowsTheAssociationsOfTheUser) {
    const TempDir dir;
    const ScopedEnv data("XDG_DATA_HOME", (dir / "data").string());
    const ScopedEnv system("XDG_DATA_DIRS", (dir / "system").string());
    const ScopedEnv config("XDG_CONFIG_HOME", (dir / "config").string());
    const auto root = dir / "system/applications";
    std::filesystem::create_directories(root / "vendor");
    std::filesystem::create_directory_symlink("/usr/share/mime", dir / "system/mime");
    std::filesystem::create_directories(dir / "data/applications");
    std::filesystem::create_directories(dir / "config");
    const auto entry = [](const std::string& name, const std::string& extra) {
        return "[Desktop Entry]\nType=Application\nName=" + name + "\nExec=" + name + " %f\n" +
               extra + "\n[Desktop Action new]\nName=Wrong\nExec=wrong\n";
    };
    writeFile(root / "alpha.desktop", entry("Alpha", "MimeType=image/png;image/jpeg;"));
    writeFile(root / "vendor/beta.desktop", entry("Beta", "MimeType=image/png;"));
    writeFile(root / "added.desktop", entry("Added", ""));
    writeFile(root / "movie.desktop", entry("Movie", "MimeType=video/mp4;"));
    writeFile(root / "gone.desktop", entry("Gone", "MimeType=image/png;"));
    writeFile(dir / "data/applications/gone.desktop",
              entry("Gone", "MimeType=image/png;\nHidden=true"));
    writeFile(root / "missing.desktop", entry("M", "MimeType=image/png;\nTryExec=/nonexistent"));
    writeFile(root / "removed.desktop", entry("Removed", "MimeType=image/png;"));
    writeFile(dir / "config/mimeapps.list",
              "[Default Applications]\nimage/png=vendor-beta.desktop\n"
              "[Added Associations]\nimage/png=added.desktop;\n"
              "[Removed Associations]\nimage/png=removed.desktop;\n");
    QStringList names;
    for (const auto& application : applicationsFor(QStringLiteral("/tmp/picture.png"))) {
        names << application.name;
    }
    EXPECT_EQ(names.join(QLatin1Char(' ')).toStdString(), "Beta Added Alpha");
    const auto alpha =
        findApplication({QStringLiteral("none.desktop"), QStringLiteral("gone.desktop"),
                         QStringLiteral("alpha.desktop")});
    ASSERT_TRUE(alpha);
    EXPECT_EQ(alpha->name, QStringLiteral("Alpha"));
    EXPECT_FALSE(findApplication({QStringLiteral("missing.desktop")}));
    const auto movies = applicationsFor(QStringLiteral("/tmp/video.mp4"));
    ASSERT_EQ(movies.size(), 1);
    EXPECT_EQ(movies.front().id, QStringLiteral("movie.desktop"));
}

TEST(CommandLine, DefaultsToTheInterface) {
    EXPECT_EQ(parse({})->mode, Mode::Gui);
}

TEST(CommandLine, ParsesACapture) {
    const auto c = parse(words("--capture region --region 640x480+10-20 -o /tmp/a.png --overwrite "
                               "--delay 3 --cursor yes --format jpg"));
    ASSERT_TRUE(c) << c.error().message();
    EXPECT_EQ(c->mode, Mode::Capture);
    EXPECT_EQ(c->target.kind, TargetKind::Region);
    EXPECT_EQ(c->target.region, (Rect{10, -20, 640, 480}));
    EXPECT_EQ(c->output, "/tmp/a.png");
    EXPECT_TRUE(c->overwrite);
    EXPECT_EQ(c->delaySeconds, 3);
    EXPECT_EQ(c->cursor, true);
    EXPECT_EQ(c->imageFormat, ImageFormat::Jpeg);
}

TEST(CommandLine, ParsesARecording) {
    const auto c = parse(words("--record window --window 0x1a00003 --duration 10 --format webm "
                               "--no-audio --backend wayland"));
    ASSERT_TRUE(c) << c.error().message();
    EXPECT_EQ(c->target.window, 0x1a00003U);
    EXPECT_EQ(c->durationSeconds, 10);
    EXPECT_EQ(c->container, Container::WebM);
    EXPECT_TRUE(c->noAudio);
    EXPECT_EQ(c->backend, BackendPreference::WaylandNative);
}

TEST(CommandLine, ParsesOtherModes) {
    EXPECT_EQ(parse(words("--action record-toggle"))->action, QStringLiteral("record-toggle"));
    EXPECT_EQ(parse(words("--tray"))->mode, Mode::Tray);
    EXPECT_EQ(parse(words("--diagnostics"))->mode, Mode::Diagnostics);
    EXPECT_EQ(parse(words("--list-audio"))->mode, Mode::ListAudio);
    EXPECT_EQ(
        parse(words("--set general.language=fr --set general.theme=dark"))->assignments.size(), 2);
    EXPECT_FALSE(parse(words("--help"))->helpText.isEmpty());
    EXPECT_EQ(parse(words("--version"))->mode, Mode::Version);
}

class InvalidCommandLine : public testing::TestWithParam<const char*> {};
TEST_P(InvalidCommandLine, IsRejected) {
    const auto c = parse(words(GetParam()));
    ASSERT_FALSE(c);
    EXPECT_EQ(c.error().code(), ErrorCode::InvalidArgument);
    EXPECT_FALSE(c.error().message().empty());
}
INSTANTIATE_TEST_SUITE_P(
    Cases, InvalidCommandLine,
    testing::Values("--nonsense", "stray", "--capture moon", "--capture desktop --record desktop",
                    "--action rm", "--capture region --region 10x10",
                    "--capture region --region 0x10+0+0", "--capture window --window zero",
                    "--capture desktop --delay -1", "--capture desktop --delay soon",
                    "--format docx --capture desktop", "--cursor maybe", "--log-level LOUD",
                    "--backend directx", "--capture"));

TEST(Geometry, ParsesX11Syntax) {
    EXPECT_EQ(parseGeometry(QStringLiteral("1x2+3+4")), (Rect{3, 4, 1, 2}));
    EXPECT_FALSE(parseGeometry(QStringLiteral("1x2+3+4 ")));
    EXPECT_FALSE(parseGeometry(QStringLiteral("999999x2+3+4")));
}

TEST(Assignment, SetsEveryKindOfValue) {
    Settings s;
    EXPECT_TRUE(applyAssignment(s, QStringLiteral("general.language=fr")));
    EXPECT_TRUE(applyAssignment(s, QStringLiteral("general.trayEnabled=true")));
    EXPECT_TRUE(applyAssignment(s, QStringLiteral("video.framesPerSecond=60")));
    EXPECT_TRUE(applyAssignment(s, QStringLiteral("video.container=mkv")));
    EXPECT_TRUE(applyAssignment(s, QStringLiteral("video.directory=/a=b")));
    EXPECT_TRUE(applyAssignment(s, QStringLiteral("shortcuts.capture-region=Ctrl+R")));
    EXPECT_EQ(s.general.language, "fr");
    EXPECT_TRUE(s.general.trayEnabled);
    EXPECT_EQ(s.video.encoding.framesPerSecond, 60);
    EXPECT_EQ(s.video.encoding.container, Container::Mkv);
    EXPECT_EQ(s.video.directory, "/a=b");
    EXPECT_EQ(s.shortcuts.bindings["capture-region"], "Ctrl+R");
}

TEST(Assignment, RejectsMistakes) {
    Settings s;
    for (const char* text :
         {"language=fr", "general.language", "general.nope=1", "nope.language=fr",
          "video.framesPerSecond=fast", "video.container=avi", "general.trayEnabled=yes"}) {
        EXPECT_FALSE(applyAssignment(s, QString::fromLatin1(text))) << text;
    }
    EXPECT_EQ(s.video.encoding.framesPerSecond, 30) << "a rejected value changes nothing";
}

constexpr Rect kBounds{0, 0, 1000, 800};

TEST(RegionModel, CreatesInAnyDirection) {
    RegionModel model(kBounds, RegionModel::Mode::Region);
    EXPECT_FALSE(model.canConfirm());
    model.press({300, 300}, 5);
    model.move({100, 200});
    model.release();
    EXPECT_EQ(model.selection(), (Rect{100, 200, 200, 100}));
    EXPECT_TRUE(model.canConfirm());
    EXPECT_FALSE(model.dragging());
}

RegionModel selected() {
    RegionModel model(kBounds, RegionModel::Mode::Region);
    model.press({100, 100}, 5);
    model.move({300, 200});
    model.release();
    return model;
}

TEST(RegionModel, FindsHandles) {
    using H = RegionModel::Handle;
    const auto model = selected();
    EXPECT_EQ(model.handleAt({100, 100}, 5), H::TopLeft);
    EXPECT_EQ(model.handleAt({303, 198}, 5), H::BottomRight);
    EXPECT_EQ(model.handleAt({200, 97}, 5), H::Top);
    EXPECT_EQ(model.handleAt({200, 150}, 5), H::Move);
    EXPECT_EQ(model.handleAt({500, 500}, 5), H::Create);
}

TEST(RegionModel, ResizesMovesAndClamps) {
    auto model = selected();
    model.press({300, 150}, 5);
    model.move({400, 0});
    model.release();
    EXPECT_EQ(model.selection(), (Rect{100, 100, 300, 100})) << "an edge changes one axis";
    model.press({100, 150}, 5);
    model.move({500, 150});
    model.release();
    EXPECT_EQ(model.selection(), (Rect{400, 100, 100, 100}))
        << "an edge may cross the opposite one";
    model.press({450, 150}, 5);
    model.move({5000, 5000});
    model.release();
    EXPECT_EQ(model.selection(), (Rect{900, 700, 100, 100})) << "moving keeps the size";
    model.press({10, 10}, 5);
    model.move({-500, 2000});
    EXPECT_EQ(model.selection(), (Rect{0, 10, 10, 790}));
}

TEST(RegionModel, KeyboardNudges) {
    auto model = selected();
    model.nudge(-1, 2, false);
    EXPECT_EQ(model.selection(), (Rect{99, 102, 200, 100}));
    model.nudge(10, -500, true);
    EXPECT_EQ(model.selection(), (Rect{99, 102, 210, 1}));
    model.nudge(-5000, 0, false);
    EXPECT_EQ(model.selection().x, 0);
}

TEST(RegionModel, PicksTheTopmostWindow) {
    RegionModel model(kBounds, RegionModel::Mode::Pick,
                      {{100, 100, 100, 100}, {50, 50, 2000, 300}});
    model.move({150, 150});
    EXPECT_EQ(model.picked(), 0U);
    model.move({60, 60});
    EXPECT_EQ(model.picked(), 1U);
    EXPECT_EQ(model.selection(), (Rect{50, 50, 950, 300})) << "clipped to the desktop";
    model.move({5, 5});
    EXPECT_FALSE(model.picked());
    EXPECT_FALSE(model.canConfirm());
}

TEST(Shortcuts, TranslateToX11) {
    const auto print = toX11Key(QStringLiteral("Print"));
    ASSERT_TRUE(print);
    EXPECT_EQ(print->keysym, static_cast<std::uint32_t>(XK_Print));
    EXPECT_EQ(print->modifiers, 0);
    const auto record = toX11Key(QStringLiteral("Meta+Shift+R"));
    ASSERT_TRUE(record);
    EXPECT_EQ(record->keysym, static_cast<std::uint32_t>(XK_r));
    EXPECT_EQ(record->modifiers, XCB_MOD_MASK_4 | XCB_MOD_MASK_SHIFT);
    EXPECT_EQ(toX11Key(QStringLiteral("Ctrl+F12"))->keysym, static_cast<std::uint32_t>(XK_F12));
    EXPECT_FALSE(toX11Key(QString()));
    EXPECT_FALSE(toX11Key(QStringLiteral("Ctrl+K, Ctrl+C"))) << "chords cannot be grabbed";
}

TEST(Shortcuts, TranslateToThePortalFormat) {
    EXPECT_EQ(toPortalTrigger(QStringLiteral("Meta+Shift+R")), QStringLiteral("LOGO+SHIFT+r"));
    EXPECT_EQ(toPortalTrigger(QStringLiteral("Ctrl+Print")), QStringLiteral("CTRL+Print"));
}

TEST(SingleInstance, AcceptsOnlyKnownActions) {
    SingleInstance instance;
    QStringList received;
    QObject::connect(
        &instance, &SingleInstance::actionRequested, &instance,
        [&](const QString& a) { received << a; }, Qt::DirectConnection);
    EXPECT_FALSE(instance.Activate(QStringLiteral("rm -rf /")));
    EXPECT_TRUE(SingleInstance::isKnownAction(QStringLiteral("capture-region")));
    EXPECT_TRUE(received.isEmpty());
}

TEST(Autostart, WritesAndRemovesTheEntry) {
    const TempDir dir;
    const ScopedEnv config("XDG_CONFIG_HOME", dir.path().string());
    EXPECT_FALSE(Autostart::isEnabled());
    ASSERT_TRUE(Autostart::setEnabled(true));
    EXPECT_TRUE(Autostart::isEnabled());
    const std::string entry = readFile(dir / "autostart/org.linuxcapture.Studio.desktop");
    EXPECT_NE(
        entry.find("Exec=" + QCoreApplication::applicationFilePath().toStdString() + " --tray\n"),
        std::string::npos);
    ASSERT_TRUE(Autostart::setEnabled(false));
    EXPECT_FALSE(Autostart::isEnabled());
    EXPECT_TRUE(Autostart::setEnabled(false)) << "idempotent";
}

} // namespace
} // namespace lcs
