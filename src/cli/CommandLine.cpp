// SPDX-License-Identifier: MIT
#include "cli/CommandLine.h"

#include "configuration/SettingsStore.h"
#include "core/Logger.h"
#include "core/ProjectInfo.h"
#include "desktop/SingleInstance.h"
#include "domain/OutputPath.h"

#include <QCommandLineParser>
#include <QJsonObject>
#include <QRegularExpression>

namespace lcs {
namespace {

Error usage(const QString& message) {
    return {ErrorCode::InvalidArgument, message.toStdString()};
}

} // namespace

std::optional<Rect> parseGeometry(const QString& text) {
    static const QRegularExpression pattern(
        QStringLiteral("^(\\d{1,5})x(\\d{1,5})([+-]\\d{1,5})([+-]\\d{1,5})$"));
    const auto match = pattern.match(text);
    if (!match.hasMatch()) {
        return std::nullopt;
    }
    const Rect rect{match.captured(3).toInt(), match.captured(4).toInt(), match.captured(1).toInt(),
                    match.captured(2).toInt()};
    return rect.empty() ? std::nullopt : std::optional(rect);
}

Status applyAssignment(Settings& settings, const QString& assignment) {
    const auto equals = assignment.indexOf(QLatin1Char('='));
    const auto dot = assignment.indexOf(QLatin1Char('.'));
    if (equals < 0 || dot < 0 || dot > equals) {
        return usage(QStringLiteral("expected section.key=value, got '%1'").arg(assignment));
    }
    const std::string section = assignment.left(dot).toStdString();
    const std::string key = assignment.mid(dot + 1, equals - dot - 1).toStdString();
    const std::string value = assignment.mid(equals + 1).toStdString();
    bool found = false;
    bool valid = true;
    if (section == "shortcuts" && settings.shortcuts.bindings.contains(key)) {
        settings.shortcuts.bindings[key] = value;
        return {};
    }
    visitSettings(settings, [&](const char* s, const char* k, auto& target) {
        if (section != s || key != k) {
            return;
        }
        found = true;
        using T = std::decay_t<decltype(target)>;
        if constexpr (std::is_same_v<T, bool>) {
            valid = value == "true" || value == "false";
            target = valid ? value == "true" : target;
        } else if constexpr (std::is_same_v<T, int>) {
            const int parsed = QString::fromStdString(value).toInt(&valid);
            target = valid ? parsed : target;
        } else if constexpr (std::is_same_v<T, std::string>) {
            target = value;
        } else {
            const auto parsed = fromString<T>(value);
            valid = parsed.has_value();
            target = parsed.value_or(target);
        }
    });
    if (!found) {
        return usage(QStringLiteral("unknown setting '%1'").arg(assignment.left(equals)));
    }
    if (!valid) {
        return usage(QStringLiteral("invalid value in '%1'").arg(assignment));
    }
    return {};
}

Result<CommandLine> parseCommandLine(const QStringList& arguments) {
    const QString targets = QStringLiteral("desktop|monitor|region|window|active-window");
    const auto option = [](const char* name, const QString& description,
                           const char* value = nullptr) {
        return QCommandLineOption(QLatin1String(name), description,
                                  value ? QLatin1String(value) : QString());
    };
    const QCommandLineOption help({QStringLiteral("h"), QStringLiteral("help")},
                                  QStringLiteral("Show this help."));
    const QCommandLineOption version({QStringLiteral("v"), QStringLiteral("version")},
                                     QStringLiteral("Show the version."));
    const auto capture = option(
        "capture", QStringLiteral("Take one screenshot of <target>: %1.").arg(targets), "target");
    const auto record = option(
        "record",
        QStringLiteral(
            "Record a video of <target>. Stop with Ctrl+C, --duration, or --action record-stop."),
        "target");
    const auto action = option(
        "action",
        QStringLiteral("Run an action in the running instance, or stand-alone: capture-menu, "
                       "capture-default, "
                       "capture-region, capture-window, capture-active-window, record-toggle, "
                       "record-pause, record-stop, show, settings."),
        "name");
    const auto monitor =
        option("monitor", QStringLiteral("Monitor name for the monitor target."), "name");
    const auto window =
        option("window", QStringLiteral("Window identifier for the window target (X11)."), "id");
    const auto region =
        option("region", QStringLiteral("Geometry for the region target, e.g. 640x480+10+20."),
               "geometry");
    const QCommandLineOption output(
        {QStringLiteral("o"), QStringLiteral("output")},
        QStringLiteral("Output file; its extension selects the format."), QStringLiteral("file"));
    const auto overwrite =
        option("overwrite", QStringLiteral("Replace the output file if it exists."));
    const auto format =
        option("format", QStringLiteral("Image format or video container."), "format");
    const auto delay =
        option("delay", QStringLiteral("Seconds to wait before the capture."), "seconds");
    const auto duration =
        option("duration", QStringLiteral("Stop recording after this many seconds."), "seconds");
    const auto cursor =
        option("cursor", QStringLiteral("Include the mouse cursor: yes or no."), "yes|no");
    const auto backend =
        option("backend",
               QStringLiteral("Capture backend: auto, x11, portal, wayland, or xwayland."), "name");
    const auto audioServer =
        option("audio-backend",
               QStringLiteral("Audio backend: auto, pulseaudio, pipewire, jack, or alsa."), "name");
    const auto noAudio = option("no-audio", QStringLiteral("Record without sound."));
    const auto tray = option("tray", QStringLiteral("Start hidden in the system tray."));
    const auto listMonitors = option("list-monitors", QStringLiteral("List monitors."));
    const auto listWindows = option("list-windows", QStringLiteral("List windows (X11)."));
    const auto listAudio = option("list-audio", QStringLiteral("List audio sources."));
    const auto diagnostics = option("diagnostics", QStringLiteral("Print a diagnostic report."));
    const auto set = option(
        "set", QStringLiteral("Change a stored setting, e.g. general.language=fr. Repeatable."),
        "section.key=value");
    const auto logLevel =
        option("log-level", QStringLiteral("ERROR, WARNING, INFO, DEBUG, or TRACE."), "level");

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("%1: screen capture and video recording.")
                                         .arg(QLatin1String(project::kName)));
    parser.addOptions({help,         version,     capture,   record,      action,  monitor,
                       window,       region,      output,    overwrite,   format,  delay,
                       duration,     cursor,      backend,   audioServer, noAudio, tray,
                       listMonitors, listWindows, listAudio, diagnostics, set,     logLevel});
    if (!parser.parse(arguments)) {
        return usage(parser.errorText());
    }
    if (!parser.positionalArguments().isEmpty()) {
        return usage(
            QStringLiteral("unexpected argument '%1'").arg(parser.positionalArguments().first()));
    }

    using Mode = CommandLine::Mode;
    CommandLine command;
    int modes = 0;
    const auto mode = [&](const QCommandLineOption& o, Mode m) {
        if (parser.isSet(o)) {
            command.mode = m;
            ++modes;
        }
    };
    mode(help, Mode::Help);
    mode(version, Mode::Version);
    mode(capture, Mode::Capture);
    mode(record, Mode::Record);
    mode(action, Mode::Action);
    mode(tray, Mode::Tray);
    mode(listMonitors, Mode::ListMonitors);
    mode(listWindows, Mode::ListWindows);
    mode(listAudio, Mode::ListAudio);
    mode(diagnostics, Mode::Diagnostics);
    mode(set, Mode::Set);
    if (modes > 1) {
        return usage(QStringLiteral("the requested operations are mutually exclusive"));
    }
    if (command.mode == Mode::Help) {
        command.helpText = parser.helpText();
        return command;
    }

    if (command.mode == Mode::Capture || command.mode == Mode::Record) {
        const QString text = parser.value(command.mode == Mode::Capture ? capture : record);
        const auto kind = fromString<TargetKind>(text.toStdString());
        if (!kind) {
            return usage(QStringLiteral("unknown target '%1'").arg(text));
        }
        command.target.kind = *kind;
    }
    if (parser.isSet(action)) {
        command.action = parser.value(action);
        if (!SingleInstance::isKnownAction(command.action)) {
            return usage(QStringLiteral("unknown action '%1'").arg(command.action));
        }
    }
    command.target.monitor = parser.value(monitor).toStdString();
    if (parser.isSet(window)) {
        bool ok = false;
        command.target.window = parser.value(window).toULongLong(&ok, 0); // Accepts 0x prefixes.
        if (!ok || command.target.window == 0) {
            return usage(QStringLiteral("invalid window identifier"));
        }
    }
    if (parser.isSet(region)) {
        const auto rect = parseGeometry(parser.value(region));
        if (!rect) {
            return usage(QStringLiteral("invalid geometry; expected WIDTHxHEIGHT+X+Y"));
        }
        command.target.region = *rect;
    }
    if (parser.isSet(output)) {
        command.output = expandUserPath(parser.value(output).toStdString());
    }
    command.overwrite = parser.isSet(overwrite);
    if (parser.isSet(format)) {
        const std::string text = parser.value(format).toStdString();
        command.imageFormat = imageFormatFromPath("x." + text);
        command.container = fromString<Container>(text);
        if (!command.imageFormat && !command.container) {
            return usage(QStringLiteral("unknown format '%1'").arg(parser.value(format)));
        }
    }
    const auto seconds = [&parser](const QCommandLineOption& o, std::optional<int>& out) {
        bool ok = true;
        if (parser.isSet(o)) {
            out = parser.value(o).toInt(&ok);
        }
        return ok && out.value_or(0) >= 0;
    };
    if (!seconds(delay, command.delaySeconds) || !seconds(duration, command.durationSeconds)) {
        return usage(QStringLiteral("a time in seconds must be a non-negative integer"));
    }
    if (parser.isSet(cursor)) {
        const QString text = parser.value(cursor);
        if (text != QLatin1String("yes") && text != QLatin1String("no")) {
            return usage(QStringLiteral("--cursor expects yes or no"));
        }
        command.cursor = text == QLatin1String("yes");
    }
    if (parser.isSet(backend)) {
        command.backend = fromString<BackendPreference>(parser.value(backend).toStdString());
        if (!command.backend) {
            return usage(QStringLiteral("unknown backend '%1'").arg(parser.value(backend)));
        }
    }
    if (parser.isSet(audioServer)) {
        command.audioServer = fromString<AudioServer>(parser.value(audioServer).toStdString());
        if (!command.audioServer) {
            return usage(
                QStringLiteral("unknown audio backend '%1'").arg(parser.value(audioServer)));
        }
    }
    command.noAudio = parser.isSet(noAudio);
    command.assignments = parser.values(set);
    if (parser.isSet(logLevel)) {
        if (!parseLogLevel(parser.value(logLevel).toStdString())) {
            return usage(QStringLiteral("unknown log level"));
        }
        command.logLevel = parser.value(logLevel);
    }
    return command;
}

} // namespace lcs
