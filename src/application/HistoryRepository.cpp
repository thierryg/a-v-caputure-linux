// SPDX-License-Identifier: MIT
#include "application/HistoryRepository.h"

#include "core/ProjectInfo.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace lcs {

QString stateDirectory() {
    // QStandardPaths gained StateLocation only in Qt 6.7.
    QString base = qEnvironmentVariable("XDG_STATE_HOME");
    if (base.isEmpty() || !QDir::isAbsolutePath(base)) {
        base = QDir::homePath() + QStringLiteral("/.local/state");
    }
    return base + QLatin1Char('/') + QLatin1String(project::kExecutable);
}

QString HistoryRepository::defaultPath() {
    return stateDirectory() + QStringLiteral("/history.json");
}

Status HistoryRepository::load() {
    entries_.clear();
    QFile file(path_);
    if (!file.exists()) {
        return {};
    }
    if (!file.open(QIODevice::ReadOnly)) {
        return Error(ErrorCode::PermissionDenied, "cannot read the capture history");
    }
    const auto array = QJsonDocument::fromJson(file.readAll()).array();
    for (const auto& value : array) {
        const auto object = value.toObject();
        const HistoryEntry entry{
            object.value(QStringLiteral("path")).toString(),
            object.value(QStringLiteral("video")).toBool(),
            QDateTime::fromString(object.value(QStringLiteral("created")).toString(), Qt::ISODate),
            object.value(QStringLiteral("durationMs")).toInteger()};
        if (!entry.path.isEmpty() && entries_.size() < kMaximumEntries) {
            entries_.append(entry);
        }
    }
    return {};
}

Status HistoryRepository::add(const HistoryEntry& entry) {
    entries_.prepend(entry);
    if (entries_.size() > kMaximumEntries) {
        entries_.resize(kMaximumEntries);
    }
    return save();
}

Status HistoryRepository::clear() {
    entries_.clear();
    return save();
}

Status HistoryRepository::save() const {
    QDir().mkpath(QFileInfo(path_).absolutePath());
    QJsonArray array;
    for (const auto& entry : entries_) {
        array.append(QJsonObject{{QStringLiteral("path"), entry.path},
                                 {QStringLiteral("video"), entry.video},
                                 {QStringLiteral("created"), entry.created.toString(Qt::ISODate)},
                                 {QStringLiteral("durationMs"), entry.durationMs}});
    }
    QSaveFile file(path_);
    if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(array).toJson()) < 0 ||
        !file.commit()) {
        return Error(ErrorCode::PermissionDenied, "cannot write the capture history");
    }
    return {};
}

} // namespace lcs
