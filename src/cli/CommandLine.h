// SPDX-License-Identifier: MIT
/// \file CommandLine.h
/// \brief Command line grammar.
#pragma once

#include "configuration/Settings.h"
#include "core/Result.h"

#include <QString>
#include <QStringList>
#include <filesystem>
#include <optional>

namespace lcs {

/// Parsed command line. Parsing has no side effects, which keeps it testable.
struct CommandLine {
    enum class Mode {
        Gui,
        Tray,
        Capture,
        Record,
        Action,
        ListMonitors,
        ListWindows,
        ListAudio,
        Diagnostics,
        Set,
        Help,
        Version
    };
    Mode mode = Mode::Gui;
    CaptureTarget target;
    QString action;
    std::optional<std::filesystem::path> output;
    bool overwrite = false;
    QStringList assignments; ///< "section.key=value" for Mode::Set.
    /// Per-invocation settings that are not persisted.
    std::optional<int> delaySeconds;
    std::optional<int> durationSeconds;
    std::optional<ImageFormat> imageFormat;
    std::optional<Container> container;
    std::optional<bool> cursor;
    std::optional<BackendPreference> backend;
    std::optional<AudioServer> audioServer;
    bool noAudio = false;
    std::optional<QString> logLevel;
    QString helpText;
};

[[nodiscard]] Result<CommandLine> parseCommandLine(const QStringList& arguments);
/// Parses X11-style geometry: WIDTHxHEIGHT{+-}X{+-}Y.
[[nodiscard]] std::optional<Rect> parseGeometry(const QString& text);
/// Applies "section.key=value" to \p settings.
[[nodiscard]] Status applyAssignment(Settings& settings, const QString& assignment);

} // namespace lcs
