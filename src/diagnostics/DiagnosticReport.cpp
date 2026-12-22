// SPDX-License-Identifier: MIT
#include "diagnostics/DiagnosticReport.h"

#include "capture/portal/PortalClient.h"
#include "core/Logger.h"
#include "core/ProjectInfo.h"
#include "encoding/image/ImageEncoder.h"
#include "encoding/video/EncoderSelector.h"
#ifdef LCS_HAVE_PIPEWIRE
#include "capture/pipewire/PipeWireVideoStream.h"
#endif

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

#include <QStringList>
#include <QTextStream>
#include <QtGlobal>

namespace lcs {
namespace {

QString q(std::string_view text) {
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

QString limitationText(Limitation why) {
    switch (why) {
    case Limitation::None:
        return {};
    case Limitation::NotProbed:
        return QStringLiteral("not probed");
    case Limitation::PortalMissing:
        return QStringLiteral("portal interface missing");
    case Limitation::SourceTypeNotOffered:
        return QStringLiteral("not offered by the desktop portal");
    case Limitation::WaylandSecurityModel:
        return QStringLiteral("forbidden by the Wayland security model");
    case Limitation::PipeWireNotBuilt:
        return QStringLiteral("built without PipeWire");
    case Limitation::ExtensionMissing:
        return QStringLiteral("X server extension missing");
    }
    return {};
}

QString avVersion(unsigned version) {
    return QStringLiteral("%1.%2.%3")
        .arg(AV_VERSION_MAJOR(version))
        .arg(AV_VERSION_MINOR(version))
        .arg(AV_VERSION_MICRO(version));
}

std::vector<EncoderReport> test(const GraphicsInventory& graphics, bool software,
                                const std::stop_token& stop) {
    constexpr Size kProbeSize{1280, 720};
    const auto probe = ffmpegEncoderProbe();
    std::vector<EncoderReport> reports;
    for (const auto codec : allValues<VideoCodec>()) {
        VideoEncodingOptions options;
        options.videoCodec = codec;
        options.container = Container::Mkv;
        EncoderReport report{codec, {}};
        for (const auto& candidate : encoderCandidates(codec)) {
            if (stop.stop_requested()) {
                return reports;
            }
            if (candidate.technology == HardwareMode::SoftwareOnly && !software) {
                continue;
            }
            if (const auto missing = whyUnusable(candidate.technology, graphics, {})) {
                report.attempts.push_back({candidate.name, candidate.technology, false, *missing});
                continue;
            }
            const Status status = probe(candidate, options, kProbeSize);
            report.attempts.push_back({candidate.name, candidate.technology, status.ok(),
                                       status ? "usable" : status.error().message()});
        }
        reports.push_back(std::move(report));
    }
    return reports;
}

} // namespace

const EncoderAttempt* HardwareReport::encoderFor(VideoCodec codec) const {
    for (const auto& report : encoders) {
        for (const auto& attempt : report.attempts) {
            if (report.codec == codec && attempt.accepted) {
                return &attempt;
            }
        }
    }
    return nullptr;
}

std::vector<EncoderReport> probeEncoders() {
    return test(detectGraphics(), true, {});
}

HardwareReport detectHardware(const std::stop_token& stop) {
    HardwareReport report{detectGraphics(), {}};
    for (const auto& gpu : report.graphics.gpus) {
        logInfo("encoding.gpu", "graphics processor found",
                {{"name", gpu.name}, {"driver", gpu.driver}, {"id", gpu.id}});
    }
    report.encoders = test(report.graphics, false, stop);
    for (const auto codec : allValues<VideoCodec>()) {
        const auto* encoder = report.encoderFor(codec);
        logInfo(
            "encoding.gpu", encoder ? "hardware encoder available" : "no hardware encoder",
            {{"codec", std::string(toString(codec))}, {"encoder", encoder ? encoder->name : ""}});
    }
    return report;
}

QString buildDiagnosticReport(const Environment& environment, ICaptureBackend* backend,
                              IAudioBackend* audio, const std::vector<EncoderReport>& encoders) {
    QString text;
    QTextStream out(&text);
    const auto line = [&out](const QString& key, const QString& value) {
        out << "- " << key << ": " << (value.isEmpty() ? QStringLiteral("unknown") : value) << '\n';
    };
    out << "# " << project::kName << " diagnostic report\n\n## Application\n\n";
    line(QStringLiteral("Version"), QLatin1String(project::kVersion));
    line(QStringLiteral("Qt"), QLatin1String(qVersion()));
    line(QStringLiteral("libavcodec"), avVersion(avcodec_version()));
    line(QStringLiteral("libavformat"), avVersion(avformat_version()));
#ifdef LCS_HAVE_PIPEWIRE
    line(QStringLiteral("PipeWire library"),
         QString::fromStdString(PipeWireVideoStream::libraryVersion()));
#else
    line(QStringLiteral("PipeWire library"), QStringLiteral("not compiled in"));
#endif
    QStringList formats;
    for (const auto format : availableImageFormats()) {
        formats << q(toString(format));
    }
    line(QStringLiteral("Image formats"), formats.join(QStringLiteral(", ")));

    out << "\n## System\n\n";
    line(QStringLiteral("Distribution"), QString::fromStdString(environment.distribution.name));
    line(QStringLiteral("Distribution family"), q(toString(environment.distribution.family)));
    line(QStringLiteral("Kernel"), QString::fromStdString(environment.kernel));
    line(QStringLiteral("Architecture"), QString::fromStdString(environment.architecture));
    line(QStringLiteral("Desktop"), q(toString(environment.desktop)));
    line(QStringLiteral("Display protocol"), q(toString(environment.session)));
    line(QStringLiteral("XWayland"),
         environment.xwayland ? QStringLiteral("available") : QStringLiteral("not detected"));
    if (audio) {
        const auto server = audio->serverDescription();
        line(QStringLiteral("Audio server"),
             QString::fromStdString(server ? *server : server.error().message()));
    }

    out << "\n## Desktop portal\n\n";
    const portal::PortalClient client;
    for (const char* interface :
         {portal::kScreenshot, portal::kScreenCast, portal::kGlobalShortcuts}) {
        const uint version = client.version(QLatin1String(interface));
        line(QLatin1String(interface),
             version > 0 ? QStringLiteral("version %1").arg(version) : QStringLiteral("absent"));
    }

    out << "\n## Capture backend\n\n";
    if (backend) {
        line(QStringLiteral("Selected"), QString::fromStdString(backend->name()));
        out << "\n| Feature | Available | Limitation |\n|---|---|---|\n";
        const auto matrix = backend->capabilities();
        for (std::size_t i = 0; i < kFeatureCount; ++i) {
            const auto feature = static_cast<Feature>(i);
            const auto& capability = matrix.of(feature);
            out << "| " << q(toString(feature)) << " | " << (capability.supported ? "yes" : "no")
                << " | " << limitationText(capability.limitation) << " |\n";
        }
    } else {
        out << "No capture backend is usable in this session.\n";
    }

    out << "\n## Graphics processors\n\n";
    const auto graphics = detectGraphics();
    if (graphics.gpus.empty()) {
        out << (graphics.known ? "None found.\n" : "The hardware information is not readable.\n");
    } else {
        out << "| Name | Driver | Identifier | Device | Access |\n|---|---|---|---|---|\n";
        for (const auto& gpu : graphics.gpus) {
            out << "| " << QString::fromStdString(gpu.name) << " | "
                << QString::fromStdString(gpu.driver) << " | " << QString::fromStdString(gpu.id)
                << " | " << QString::fromStdString(gpu.renderNode.string()) << " | "
                << (gpu.accessible ? "yes" : "no") << " |\n";
        }
    }

    out << "\n## Video encoders\n\n| Codec | Encoder | Usable | Detail |\n|---|---|---|---|\n";
    for (const auto& report : encoders) {
        for (const auto& attempt : report.attempts) {
            out << "| " << q(toString(report.codec)) << " | "
                << QString::fromStdString(attempt.name) << " | "
                << (attempt.accepted ? "yes" : "no") << " | "
                << QString::fromStdString(attempt.reason) << " |\n";
        }
    }
    return text;
}

} // namespace lcs
