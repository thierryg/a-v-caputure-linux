// SPDX-License-Identifier: MIT
#include "gui/Text.h"

namespace lcs::gui {

QString Text::of(TargetKind v) {
    switch (v) {
    case TargetKind::Desktop:
        return tr("Entire desktop");
    case TargetKind::Monitor:
        return tr("Monitor");
    case TargetKind::Region:
        return tr("Region");
    case TargetKind::Window:
        return tr("Window");
    case TargetKind::ActiveWindow:
        return tr("Active window");
    }
    return {};
}
QString Text::of(Limitation v) {
    switch (v) {
    case Limitation::None:
        return {};
    case Limitation::NotProbed:
        return tr("Not available in this session.");
    case Limitation::PortalMissing:
        return tr("The desktop does not provide the required XDG Desktop Portal interface.");
    case Limitation::SourceTypeNotOffered:
        return tr("The desktop portal does not offer this source.");
    case Limitation::WaylandSecurityModel:
        return tr("Wayland does not let applications access other windows without your consent.");
    case Limitation::PipeWireNotBuilt:
        return tr("This build does not include PipeWire support.");
    case Limitation::ExtensionMissing:
        return tr("The X server lacks a required extension.");
    }
    return {};
}
QString Text::of(RecordingState v) {
    switch (v) {
    case RecordingState::Idle:
        return tr("Ready");
    case RecordingState::Starting:
        return tr("Starting…");
    case RecordingState::Recording:
        return tr("Recording");
    case RecordingState::Paused:
        return tr("Paused");
    case RecordingState::Stopping:
        return tr("Finalizing…");
    }
    return {};
}
QString Text::of(Theme v) {
    switch (v) {
    case Theme::System:
        return tr("Follow the system");
    case Theme::Light:
        return tr("Light");
    case Theme::Dark:
        return tr("Dark");
    }
    return {};
}
QString Text::of(CaptureMode v) {
    return v == CaptureMode::Video ? tr("Video recording") : tr("Image capture");
}
QString Text::of(PostAction v) {
    switch (v) {
    case PostAction::None:
        return tr("Do nothing");
    case PostAction::OpenFile:
        return tr("Open the image");
    case PostAction::OpenFolder:
        return tr("Open the folder");
    }
    return {};
}
QString Text::of(RateControl v) {
    switch (v) {
    case RateControl::ConstantQuality:
        return tr("Constant quality");
    case RateControl::VariableBitrate:
        return tr("Variable bitrate (VBR)");
    case RateControl::ConstantBitrate:
        return tr("Constant bitrate (CBR)");
    }
    return {};
}
QString Text::of(HardwareMode v) {
    switch (v) {
    case HardwareMode::Automatic:
        return tr("Automatic");
    case HardwareMode::SoftwareOnly:
        return tr("Software only");
    case HardwareMode::VaApi:
        return QStringLiteral("VA-API");
    case HardwareMode::Nvenc:
        return QStringLiteral("NVIDIA NVENC");
    case HardwareMode::QuickSync:
        return QStringLiteral("Intel Quick Sync");
    case HardwareMode::Amf:
        return QStringLiteral("AMD AMF");
    case HardwareMode::Vulkan:
        return QStringLiteral("Vulkan Video");
    case HardwareMode::V4l2:
        return QStringLiteral("V4L2 M2M");
    case HardwareMode::RockchipMpp:
        return QStringLiteral("Rockchip MPP");
    case HardwareMode::Jetson:
        return QStringLiteral("NVIDIA Jetson");
    case HardwareMode::OpenMax:
        return QStringLiteral("OpenMAX");
    }
    return {};
}
QString Text::of(ColorRange v) {
    return v == ColorRange::Full ? tr("Full") : tr("Limited");
}
QString Text::of(PngStrategy v) {
    switch (v) {
    case PngStrategy::Default:
        return tr("Default");
    case PngStrategy::Filtered:
        return tr("Filtered");
    case PngStrategy::HuffmanOnly:
        return QStringLiteral("Huffman");
    case PngStrategy::Rle:
        return QStringLiteral("RLE");
    }
    return {};
}
// Format and codec names are proper nouns and are not translated.
QString Text::of(ImageFormat v) {
    switch (v) {
    case ImageFormat::Png:
        return QStringLiteral("PNG");
    case ImageFormat::Jpeg:
        return QStringLiteral("JPEG");
    case ImageFormat::WebP:
        return QStringLiteral("WebP");
    case ImageFormat::Bmp:
        return QStringLiteral("BMP");
    case ImageFormat::Tiff:
        return QStringLiteral("TIFF");
    case ImageFormat::Avif:
        return QStringLiteral("AVIF");
    }
    return {};
}
QString Text::of(Container v) {
    switch (v) {
    case Container::Mp4:
        return QStringLiteral("MP4");
    case Container::Mkv:
        return QStringLiteral("Matroska (MKV)");
    case Container::WebM:
        return QStringLiteral("WebM");
    case Container::Mov:
        return QStringLiteral("QuickTime (MOV)");
    }
    return {};
}
QString Text::of(VideoCodec v) {
    switch (v) {
    case VideoCodec::H264:
        return QStringLiteral("H.264 / AVC");
    case VideoCodec::Hevc:
        return QStringLiteral("H.265 / HEVC");
    case VideoCodec::Av1:
        return QStringLiteral("AV1");
    case VideoCodec::Vp9:
        return QStringLiteral("VP9");
    case VideoCodec::Vp8:
        return QStringLiteral("VP8");
    }
    return {};
}
QString Text::of(AudioCodec v) {
    switch (v) {
    case AudioCodec::Aac:
        return QStringLiteral("AAC");
    case AudioCodec::Opus:
        return QStringLiteral("Opus");
    case AudioCodec::Flac:
        return QStringLiteral("FLAC");
    case AudioCodec::Pcm:
        return QStringLiteral("PCM");
    }
    return {};
}
QString Text::of(ChromaSubsampling v) {
    switch (v) {
    case ChromaSubsampling::Yuv420:
        return QStringLiteral("4:2:0");
    case ChromaSubsampling::Yuv422:
        return QStringLiteral("4:2:2");
    case ChromaSubsampling::Yuv444:
        return QStringLiteral("4:4:4");
    }
    return {};
}
QString Text::of(TiffCompression v) {
    switch (v) {
    case TiffCompression::None:
        return tr("None");
    case TiffCompression::Lzw:
        return QStringLiteral("LZW");
    case TiffCompression::Deflate:
        return QStringLiteral("Deflate");
    }
    return {};
}
QString Text::of(ColorSpace v) {
    return v == ColorSpace::Bt601 ? QStringLiteral("BT.601") : QStringLiteral("BT.709");
}
QString Text::of(Feature v) {
    switch (v) {
    case Feature::ImageDesktop:
        return tr("Image: entire desktop");
    case Feature::ImageMonitor:
        return tr("Image: monitor");
    case Feature::ImageRegion:
        return tr("Image: region");
    case Feature::ImageWindow:
        return tr("Image: window");
    case Feature::ImageActiveWindow:
        return tr("Image: active window");
    case Feature::VideoDesktop:
        return tr("Video: entire desktop");
    case Feature::VideoMonitor:
        return tr("Video: monitor");
    case Feature::VideoRegion:
        return tr("Video: region");
    case Feature::VideoWindow:
        return tr("Video: window");
    case Feature::VideoActiveWindow:
        return tr("Video: active window");
    case Feature::CursorToggle:
        return tr("Show or hide the cursor");
    case Feature::ClickHighlight:
        return tr("Highlight mouse clicks");
    case Feature::WindowList:
        return tr("List open windows");
    case Feature::SilentCapture:
        return tr("Capture without a permission dialog");
    case Feature::Count:
        break;
    }
    return {};
}

QString Text::of(AudioServer v) {
    switch (v) {
    case AudioServer::Automatic:
        return tr("Automatic");
    case AudioServer::PulseAudio:
        return QStringLiteral("PulseAudio / pipewire-pulse");
    case AudioServer::PipeWire:
        return QStringLiteral("PipeWire");
    case AudioServer::Jack:
        return QStringLiteral("JACK");
    case AudioServer::Alsa:
        return tr("ALSA (no sound server)");
    }
    return {};
}

QString Text::of(BackendPreference v) {
    switch (v) {
    case BackendPreference::Automatic:
        return tr("Automatic");
    case BackendPreference::X11:
        return QStringLiteral("X11");
    case BackendPreference::Portal:
        return tr("Desktop portal and PipeWire");
    case BackendPreference::WaylandNative:
        return tr("Native Wayland protocols");
    case BackendPreference::XWayland:
        return tr("XWayland (X11 applications only)");
    }
    return {};
}

QString Text::explain(const Error& error) {
    switch (error.code()) {
    case ErrorCode::Cancelled:
        return tr("The operation was cancelled.");
    case ErrorCode::UnsupportedDisplay:
        return tr("No supported display server was found.");
    case ErrorCode::UnsupportedFeature:
        return tr("This feature is not available in this session.");
    case ErrorCode::PipeWireUnavailable:
        return tr("PipeWire is not available. Check that its user service is running.");
    case ErrorCode::PortalUnavailable:
        return tr("The XDG Desktop Portal is not available. Install the portal package for your "
                  "desktop.");
    case ErrorCode::PermissionDenied:
        return tr("Permission was denied.");
    case ErrorCode::SourceUnavailable:
        return tr("The selected source is not available.");
    case ErrorCode::SourceHidden:
        return tr("The selected window is minimized or hidden.");
    case ErrorCode::SourceLost:
        return tr("The captured source disappeared.");
    case ErrorCode::AudioUnavailable:
        return tr("The audio source cannot be opened.");
    case ErrorCode::AudioDeviceLost:
        return tr("The audio device was disconnected.");
    case ErrorCode::EncoderInitFailed:
        return tr("No encoder could be started with these settings.");
    case ErrorCode::UnsupportedCodec:
        return tr("This codec cannot be used with the selected file format.");
    case ErrorCode::UnsupportedFormat:
        return tr("The file format is not supported.");
    case ErrorCode::EncodingFailed:
        return tr("Encoding failed.");
    case ErrorCode::InvalidDestination:
        return tr("The destination cannot be used.");
    case ErrorCode::DestinationExists:
        return tr("The destination file already exists.");
    case ErrorCode::InsufficientDiskSpace:
        return tr("There is not enough free disk space.");
    case ErrorCode::InvalidArgument:
        return tr("A setting has an invalid value.");
    case ErrorCode::InvalidState:
        return tr("This action is not possible right now.");
    case ErrorCode::Timeout:
        return tr("The desktop did not answer in time.");
    case ErrorCode::Internal:
        return tr("An unexpected error occurred.");
    }
    return {};
}

QString Text::shortcutAction(const QString& action) {
    if (action == QLatin1String("capture-menu"))
        return tr("Choose what to capture");
    if (action == QLatin1String("capture-default"))
        return tr("Capture the default target");
    if (action == QLatin1String("capture-region"))
        return tr("Capture a region");
    if (action == QLatin1String("capture-window"))
        return tr("Capture a window");
    if (action == QLatin1String("capture-active-window"))
        return tr("Capture the active window");
    if (action == QLatin1String("record-toggle"))
        return tr("Start or stop recording");
    return action;
}

} // namespace lcs::gui
