// SPDX-License-Identifier: MIT
/// \file HistoryRepository.h
/// \brief Persistent list of recent captures (Repository pattern).
#pragma once

#include "core/Result.h"

#include <QDateTime>
#include <QString>
#include <QVector>

namespace lcs {

struct HistoryEntry {
    QString path;
    bool video = false;
    QDateTime created;
    qint64 durationMs = 0;
};

/// Stores paths and dates only, in $XDG_STATE_HOME; never image content.
class HistoryRepository {
public:
    static constexpr int kMaximumEntries = 200;

    explicit HistoryRepository(QString path) : path_(std::move(path)) {}
    [[nodiscard]] static QString defaultPath();

    [[nodiscard]] Status load();
    [[nodiscard]] Status add(const HistoryEntry& entry);
    /// Forgets the list; the captured files are not touched.
    [[nodiscard]] Status clear();
    /// Newest first.
    [[nodiscard]] const QVector<HistoryEntry>& entries() const { return entries_; }

private:
    [[nodiscard]] Status save() const;
    QString path_;
    QVector<HistoryEntry> entries_;
};

/// Directory for logs and history: $XDG_STATE_HOME/linux-capture-studio.
[[nodiscard]] QString stateDirectory();

} // namespace lcs
