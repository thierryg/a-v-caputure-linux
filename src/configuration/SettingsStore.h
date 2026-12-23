// SPDX-License-Identifier: MIT
/// \file SettingsStore.h
/// \brief Persistence of Settings (Repository pattern).
#pragma once

#include "configuration/Settings.h"
#include "core/Result.h"

#include <QJsonObject>
#include <QString>
#include <filesystem>

namespace lcs {

class ISettingsStore {
public:
    virtual ~ISettingsStore() = default;
    /// \return stored settings, or defaults when nothing is stored yet.
    [[nodiscard]] virtual Result<Settings> load() = 0;
    [[nodiscard]] virtual Status save(const Settings& settings) = 0;
};

/// JSON document at $XDG_CONFIG_HOME/linux-capture-studio/config.json.
///
/// Unknown keys written by a newer version are preserved. A corrupt file is
/// renamed to config.json.corrupt instead of being overwritten.
class JsonSettingsStore final : public ISettingsStore {
public:
    static constexpr int kSchemaVersion = 2;

    explicit JsonSettingsStore(QString path) : path_(std::move(path)) {}
    [[nodiscard]] static QString defaultPath();

    Result<Settings> load() override;
    Status save(const Settings& settings) override;

    /// Pure conversions, exposed for tests.
    [[nodiscard]] static Settings fromJson(const QJsonObject& root);
    [[nodiscard]] static QJsonObject toJson(const Settings& settings, QJsonObject base);

private:
    QString path_;
    QJsonObject document_; ///< Last known content, including unknown keys.
};

/// Resolves the configured or default directory for each media type.
[[nodiscard]] std::filesystem::path imageDirectory(const Settings& settings);
[[nodiscard]] std::filesystem::path videoDirectory(const Settings& settings);

} // namespace lcs
