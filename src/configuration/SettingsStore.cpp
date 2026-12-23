// SPDX-License-Identifier: MIT
#include "configuration/SettingsStore.h"

#include "core/Logger.h"
#include "core/ProjectInfo.h"
#include "domain/OutputPath.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>

namespace lcs {
namespace {

/// Reads each setting from JSON, leaving the default in place on a type mismatch.
class JsonReader {
public:
    explicit JsonReader(const QJsonObject& root) : root_(root) {}

    template <typename T>
    void operator()(const char* section, const char* key, T& value) const {
        const QJsonValue json =
            root_.value(QLatin1String(section)).toObject().value(QLatin1String(key));
        if (json.isUndefined()) {
            return;
        }
        if constexpr (std::is_same_v<T, bool>) {
            value = json.toBool(value);
        } else if constexpr (std::is_same_v<T, int>) {
            value = json.toInt(value);
        } else if constexpr (std::is_same_v<T, std::string>) {
            value = json.toString(QString::fromStdString(value)).toStdString();
        } else {
            value = fromString<T>(json.toString().toStdString()).value_or(value);
        }
    }

private:
    const QJsonObject& root_;
};

class JsonWriter {
public:
    explicit JsonWriter(QJsonObject& root) : root_(root) {}

    template <typename T>
    void operator()(const char* section, const char* key, const T& value) const {
        QJsonObject object = root_.value(QLatin1String(section)).toObject();
        if constexpr (std::is_same_v<T, bool> || std::is_same_v<T, int>) {
            object.insert(QLatin1String(key), value);
        } else if constexpr (std::is_same_v<T, std::string>) {
            object.insert(QLatin1String(key), QString::fromStdString(value));
        } else {
            const std::string text(toString(value));
            object.insert(QLatin1String(key), QString::fromStdString(text));
        }
        root_.insert(QLatin1String(section), object);
    }

private:
    QJsonObject& root_;
};

std::filesystem::path directoryOr(const std::string& configured,
                                  QStandardPaths::StandardLocation location, const char* homeFolder,
                                  const char* subdirectory) {
    if (!configured.empty()) {
        return expandUserPath(configured);
    }
    // QStandardPaths honors ~/.config/user-dirs.dirs. It returns $HOME when the
    // XDG directory is undefined or disabled; use the conventional folder then.
    const QString base = QStandardPaths::writableLocation(location);
    const std::filesystem::path root =
        base.isEmpty() || QDir(base) == QDir::home()
            ? std::filesystem::path(QDir::homePath().toStdString()) / homeFolder
            : std::filesystem::path(base.toStdString());
    return leaveSnapHome(root) / subdirectory;
}

} // namespace

QString JsonSettingsStore::defaultPath() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
           QLatin1Char('/') + QLatin1String(project::kExecutable) + QStringLiteral("/config.json");
}

Settings JsonSettingsStore::fromJson(const QJsonObject& root) {
    Settings settings;
    visitSettings(settings, JsonReader(root));
    const QJsonObject bindings = root.value(QStringLiteral("shortcuts"))
                                     .toObject()
                                     .value(QStringLiteral("bindings"))
                                     .toObject();
    for (auto& [action, sequence] : settings.shortcuts.bindings) {
        const QJsonValue value = bindings.value(QString::fromStdString(action));
        if (value.isString()) {
            sequence = value.toString().toStdString();
        }
    }
    // Print opened no panel before "capture-menu" existed; it took the default target at once.
    auto& keys = settings.shortcuts.bindings;
    if (!bindings.contains(QLatin1String("capture-menu")) &&
        keys["capture-default"] == keys["capture-menu"]) {
        keys["capture-default"].clear();
    }
    // Version 1 saved every default, and copying was off by default. The value there says
    // nothing about a choice of the user, so the new default applies once.
    if (root.value(QStringLiteral("schemaVersion")).toInt(1) < 2) {
        settings.image.copyToClipboard = true;
    }
    for (const auto& note : settings.sanitize()) {
        logWarning("configuration", "corrected an invalid setting", {{"detail", note}});
    }
    return settings;
}

QJsonObject JsonSettingsStore::toJson(const Settings& settings, QJsonObject base) {
    visitSettings(settings, JsonWriter(base));
    QJsonObject shortcuts = base.value(QStringLiteral("shortcuts")).toObject();
    QJsonObject bindings = shortcuts.value(QStringLiteral("bindings")).toObject();
    for (const auto& [action, sequence] : settings.shortcuts.bindings) {
        bindings.insert(QString::fromStdString(action), QString::fromStdString(sequence));
    }
    shortcuts.insert(QStringLiteral("bindings"), bindings);
    base.insert(QStringLiteral("shortcuts"), shortcuts);
    base.insert(QStringLiteral("schemaVersion"), kSchemaVersion);
    return base;
}

Result<Settings> JsonSettingsStore::load() {
    QFile file(path_);
    if (!file.exists()) {
        return Settings{};
    }
    if (!file.open(QIODevice::ReadOnly)) {
        return Error(ErrorCode::PermissionDenied,
                     "cannot read the configuration: " + file.errorString().toStdString());
    }
    QJsonParseError parse{};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parse);
    file.close();
    if (parse.error != QJsonParseError::NoError || !document.isObject()) {
        const QString backup = path_ + QStringLiteral(".corrupt");
        QFile::remove(backup);
        QFile::rename(path_, backup);
        logWarning(
            "configuration", "the configuration was corrupt; defaults are in use",
            {{"backup", backup.toStdString()}, {"error", parse.errorString().toStdString()}});
        return Settings{};
    }
    document_ = document.object();
    return fromJson(document_);
}

Status JsonSettingsStore::save(const Settings& settings) {
    if (!QDir().mkpath(QFileInfo(path_).absolutePath())) {
        return Error(ErrorCode::PermissionDenied, "cannot create the configuration directory");
    }
    document_ = toJson(settings, document_);
    QSaveFile file(path_); // Atomic replacement.
    if (!file.open(QIODevice::WriteOnly) ||
        file.write(QJsonDocument(document_).toJson(QJsonDocument::Indented)) < 0 ||
        !file.commit()) {
        return Error(ErrorCode::PermissionDenied,
                     "cannot write the configuration: " + file.errorString().toStdString());
    }
    return {};
}

std::filesystem::path imageDirectory(const Settings& settings) {
    return directoryOr(settings.image.directory, QStandardPaths::PicturesLocation, "Pictures",
                       "Screenshots");
}

std::filesystem::path videoDirectory(const Settings& settings) {
    return directoryOr(settings.video.directory, QStandardPaths::MoviesLocation, "Videos",
                       "Captures");
}

} // namespace lcs
