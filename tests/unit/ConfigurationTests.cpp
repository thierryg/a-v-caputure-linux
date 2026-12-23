// SPDX-License-Identifier: MIT
#include "TestSupport.h"
#include "application/HistoryRepository.h"
#include "application/JobFactory.h"
#include "configuration/SettingsStore.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace lcs {
namespace {

using namespace test;

QString q(const std::filesystem::path& path) {
    return QString::fromStdString(path.string());
}

/// Every setting differs from its default.
Settings changedSettings() {
    Settings s;
    visitSettings(s, [](const char* section, const char* key, auto& value) {
        using T = std::decay_t<decltype(value)>;
        const std::string name = std::string(section) + "." + key;
        if constexpr (std::is_same_v<T, bool>) {
            value = !value;
        } else if constexpr (std::is_same_v<T, int>) {
            value = name == "video.audioSampleRate" ? 96000
                    : name == "video.audioChannels" ? 1
                    : name == "image.jpegQuality"   ? 50
                    : value == 0                    ? 2
                                                    : value - 1;
        } else if constexpr (std::is_same_v<T, std::string>) {
            value = name == "general.filenamePattern" ? "{n}"
                    : name == "diagnostics.logLevel"  ? "DEBUG"
                    : name == "general.language"      ? "fr"
                                                      : "custom";
        } else if (name != "video.container") { // MKV accepts every codec; see below.
            const auto values = allValues<T>();
            value = values.back() == value ? values.front() : values.back();
        }
    });
    s.video.encoding.container = Container::Mkv;
    s.shortcuts.bindings["capture-region"] = "Ctrl+Alt+R";
    return s;
}

TEST(Settings, PrintOfAnEarlierVersionOpensThePanel) {
    const auto load = [](const char* json) {
        return JsonSettingsStore::fromJson(QJsonDocument::fromJson(json).object())
            .shortcuts.bindings;
    };
    auto keys = load(R"({"shortcuts":{"bindings":{"capture-default":"Print"}}})");
    EXPECT_EQ(keys["capture-menu"], "Print");
    EXPECT_EQ(keys["capture-default"], "") << "one key cannot start two actions";
    keys = load(R"({"shortcuts":{"bindings":{"capture-default":"F9"}}})");
    EXPECT_EQ(keys["capture-default"], "F9") << "a key chosen by the user stays";
}

TEST(Settings, CopyingIsOnByDefaultAndStaysOffOnceTurnedOff) {
    EXPECT_TRUE(Settings{}.image.copyToClipboard);
    const auto load = [](const char* json) {
        return JsonSettingsStore::fromJson(QJsonDocument::fromJson(json).object())
            .image.copyToClipboard;
    };
    EXPECT_TRUE(load(R"({"schemaVersion":1,"image":{"copyToClipboard":false}})"))
        << "version 1 stored its default";
    EXPECT_FALSE(load(R"({"schemaVersion":2,"image":{"copyToClipboard":false}})"))
        << "a choice of the user stays";
}

TEST(Settings, DefaultsNeedNoCorrection) {
    Settings s;
    EXPECT_TRUE(s.sanitize().empty());
    EXPECT_FALSE(s.general.trayEnabled) << "the tray is opt-in";
    EXPECT_TRUE(s.capture.countdownSeconds > 0);
}

TEST(Settings, SanitizeClampsAndReports) {
    Settings s;
    s.video.encoding.framesPerSecond = 100000;
    s.image.encoding.jpegQuality = -5;
    const auto notes = s.sanitize();
    EXPECT_EQ(notes.size(), 2U);
    EXPECT_EQ(s.video.encoding.framesPerSecond, 240);
    EXPECT_EQ(s.image.encoding.jpegQuality, 1);
}

TEST(Settings, SanitizeMakesEveryContainerRecordable) {
    for (const auto container : allValues<Container>()) {
        for (const auto video : allValues<VideoCodec>()) {
            for (const auto audio : allValues<AudioCodec>()) {
                Settings s;
                s.video.encoding.container = container;
                s.video.encoding.videoCodec = video;
                s.video.encoding.audioCodec = audio;
                s.video.encoding.audioSampleRate = 44100;
                s.sanitize();
                EXPECT_EQ(s.video.encoding.container, container);
                EXPECT_TRUE(s.video.encoding.validate());
            }
        }
    }
}

TEST(SettingsStore, RoundTripsEverySetting) {
    const TempDir dir;
    const Settings changed = changedSettings();
    ASSERT_TRUE(JsonSettingsStore(q(dir / "sub/config.json")).save(changed));
    const auto loaded = JsonSettingsStore(q(dir / "sub/config.json")).load();
    ASSERT_TRUE(loaded);
    EXPECT_EQ(JsonSettingsStore::toJson(*loaded, {}), JsonSettingsStore::toJson(changed, {}));
    EXPECT_NE(JsonSettingsStore::toJson(changed, {}), JsonSettingsStore::toJson(Settings{}, {}));
}

TEST(SettingsStore, MissingFileYieldsDefaults) {
    const TempDir dir;
    const auto loaded = JsonSettingsStore(q(dir / "none.json")).load();
    ASSERT_TRUE(loaded);
    EXPECT_EQ(JsonSettingsStore::toJson(*loaded, {}), JsonSettingsStore::toJson(Settings{}, {}));
    EXPECT_EQ(dir.fileCount(), 0U) << "loading must not write";
}

TEST(SettingsStore, KeepsUnknownKeysOfNewerVersions) {
    const TempDir dir;
    writeFile(dir / "c.json", R"({"future":{"x":1},"general":{"language":"de","futureKey":true}})");
    JsonSettingsStore store(q(dir / "c.json"));
    auto settings = store.load();
    ASSERT_TRUE(settings);
    EXPECT_EQ(settings->general.language, "de");
    settings->general.language = "it";
    ASSERT_TRUE(store.save(*settings));
    const std::string text = readFile(dir / "c.json");
    EXPECT_NE(text.find("futureKey"), std::string::npos);
    EXPECT_NE(text.find("\"x\": 1"), std::string::npos);
    EXPECT_NE(text.find("\"it\""), std::string::npos);
}

TEST(SettingsStore, IgnoresWrongTypesAndUnknownNames) {
    const auto root =
        QJsonDocument::fromJson(
            R"({"video":{"container":"avi","framesPerSecond":"fast","fastStart":3},"general":{"theme":"dark"}})")
            .object();
    const Settings s = JsonSettingsStore::fromJson(root);
    EXPECT_EQ(s.video.encoding.container, Container::Mp4);
    EXPECT_EQ(s.video.encoding.framesPerSecond, 30);
    EXPECT_TRUE(s.video.encoding.fastStart);
    EXPECT_EQ(s.general.theme, Theme::Dark);
}

TEST(SettingsStore, BacksUpACorruptFile) {
    const TempDir dir;
    writeFile(dir / "c.json", "{ broken");
    EXPECT_TRUE(JsonSettingsStore(q(dir / "c.json")).load());
    EXPECT_EQ(readFile(dir / "c.json.corrupt"), "{ broken");
    EXPECT_FALSE(std::filesystem::exists(dir / "c.json"));
}

TEST(SettingsStore, ReportsAnUnwritableLocation) {
    const TempDir dir;
    writeFile(dir / "file", "");
    EXPECT_EQ(JsonSettingsStore(q(dir / "file/c.json")).save({}).error().code(),
              ErrorCode::PermissionDenied);
}

TEST(Directories, FollowXdgAndUserSettings) {
    const TempDir dir;
    const ScopedEnv home("HOME", dir.path().string());
    const ScopedEnv config("XDG_CONFIG_HOME", (dir / "config").string());
    Settings s;
    EXPECT_EQ(imageDirectory(s), dir / "Pictures/Screenshots");
    EXPECT_EQ(videoDirectory(s), dir / "Videos/Captures");
    std::filesystem::create_directory(dir / "config");
    writeFile(dir / "config/user-dirs.dirs",
              "XDG_VIDEOS_DIR=\"$HOME/Vidéos\"\nXDG_PICTURES_DIR=\"$HOME/Images\"\n");
    EXPECT_EQ(videoDirectory(s), dir / "Vidéos/Captures");
    EXPECT_EQ(imageDirectory(s), dir / "Images/Screenshots");
    s.video.directory = "~/Video/capture/";
    EXPECT_EQ(videoDirectory(s) / "", dir / "Video/capture/");
}

TEST(Directories, SurviveTheRemovalOfTheSnap) {
    const TempDir dir;
    const ScopedEnv home("HOME", (dir / "snap/x1").string());
    const ScopedEnv config("XDG_CONFIG_HOME", (dir / "snap/x1/.config").string());
    const ScopedEnv real("SNAP_REAL_HOME", dir.path().string());
    const ScopedEnv snap("SNAP", "/snap/linux-capture-studio/x1");
    const ScopedEnv name("SNAP_NAME", "linux-capture-studio");
    EXPECT_EQ(imageDirectory({}), dir / "Pictures/Screenshots");
    EXPECT_EQ(videoDirectory({}), dir / "Videos/Captures");
}

TEST(History, StoresNewestFirstAndSurvivesARestart) {
    const TempDir dir;
    HistoryRepository history(q(dir / "state/history.json"));
    ASSERT_TRUE(history.load());
    const QDateTime when(QDate(2026, 1, 2), QTime(3, 4, 5));
    ASSERT_TRUE(history.add({QStringLiteral("/a.png"), false, when, 0}));
    ASSERT_TRUE(history.add({QStringLiteral("/b.mp4"), true, when, 1500}));
    HistoryRepository again(q(dir / "state/history.json"));
    ASSERT_TRUE(again.load());
    ASSERT_EQ(again.entries().size(), 2);
    EXPECT_EQ(again.entries()[0].path, QStringLiteral("/b.mp4"));
    EXPECT_EQ(again.entries()[0].durationMs, 1500);
    EXPECT_TRUE(again.entries()[0].video);
    EXPECT_EQ(again.entries()[1].created, when);
    ASSERT_TRUE(again.clear());
    ASSERT_TRUE(history.load());
    EXPECT_TRUE(history.entries().isEmpty());
}

TEST(History, IsBoundedAndToleratesGarbage) {
    const TempDir dir;
    HistoryRepository history(q(dir / "h.json"));
    for (int i = 0; i < HistoryRepository::kMaximumEntries + 5; ++i) {
        ASSERT_TRUE(history.add({QString::number(i), false, {}, 0}));
    }
    EXPECT_EQ(history.entries().size(), HistoryRepository::kMaximumEntries);
    writeFile(dir / "h.json", "[1, {}, {\"path\":\"ok\"}, null]");
    ASSERT_TRUE(history.load());
    EXPECT_EQ(history.entries().size(), 1);
}

TEST(JobFactory, TranslatesSettings) {
    Settings s;
    s.capture.cursorInImages = true;
    s.capture.windowDecorations = false;
    s.video.recordMicrophone = true;
    s.video.microphoneGainPercent = 150;
    s.video.audioOffsetMs = -40;
    s.video.stopAfterSeconds = 9;
    s.video.stopAfterMegabytes = 2;
    s.video.encoding.framesPerSecond = 50;
    const CaptureTarget target{TargetKind::Region, {}, {1, 2, 3, 4}, 0};
    const auto image = makeImageRequest(s, target);
    EXPECT_TRUE(image.includeCursor);
    EXPECT_FALSE(image.includeDecorations);
    EXPECT_EQ(image.target.region, (Rect{1, 2, 3, 4}));
    const auto config =
        makeRecordingConfig(s, target, {{AudioSourceKind::Application, "stream:7", "Player", 7}});
    ASSERT_EQ(config.audio.size(), 3U);
    EXPECT_EQ(config.audio[0].source.kind, AudioSourceKind::Microphone);
    EXPECT_FLOAT_EQ(config.audio[0].gain, 1.5F);
    EXPECT_EQ(config.audio[1].source.kind, AudioSourceKind::SystemOutput);
    EXPECT_EQ(config.audio[2].source.streamIndex, 7U);
    EXPECT_EQ(config.audioOffset.count(), -40);
    EXPECT_EQ(config.maximumDuration.count(), 9);
    EXPECT_EQ(config.maximumBytes, 2U * 1024 * 1024);
    EXPECT_EQ(config.capture.framesPerSecond, 50);
}

} // namespace
} // namespace lcs

namespace lcs {
namespace {

TEST(Documentation, DescribesEverySetting) {
    const std::string text =
        test::readFile(std::filesystem::path(LCS_SOURCE_DIR) / "docs/CONFIGURATION.md");
    if (text.empty()) {
        GTEST_SKIP() << "the source tree has no documentation";
    }
    const Settings settings;
    visitSettings(settings, [&](const char* section, const char* key, const auto&) {
        EXPECT_NE(text.find("| `" + std::string(section) + "." + key + "` |"), std::string::npos)
            << section << '.' << key << " is missing in docs/CONFIGURATION.md";
    });
}

} // namespace
} // namespace lcs
