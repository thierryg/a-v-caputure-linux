// SPDX-License-Identifier: MIT
/// \file Text.h
/// \brief Translated labels for domain values. The domain itself stays language-neutral.
#pragma once

#include "configuration/Settings.h"
#include "core/Error.h"
#include "domain/RecordingState.h"

#include <QCoreApplication>
#include <QString>

namespace lcs::gui {

class Text {
    Q_DECLARE_TR_FUNCTIONS(lcs::gui::Text)
public:
    [[nodiscard]] static QString of(TargetKind v);
    [[nodiscard]] static QString of(Limitation v);
    [[nodiscard]] static QString of(RecordingState v);
    [[nodiscard]] static QString of(Theme v);
    [[nodiscard]] static QString of(CaptureMode v);
    [[nodiscard]] static QString of(PostAction v);
    [[nodiscard]] static QString of(RateControl v);
    [[nodiscard]] static QString of(HardwareMode v);
    [[nodiscard]] static QString of(ColorRange v);
    [[nodiscard]] static QString of(PngStrategy v);
    [[nodiscard]] static QString of(ImageFormat v);
    [[nodiscard]] static QString of(Container v);
    [[nodiscard]] static QString of(VideoCodec v);
    [[nodiscard]] static QString of(AudioCodec v);
    [[nodiscard]] static QString of(ChromaSubsampling v);
    [[nodiscard]] static QString of(TiffCompression v);
    [[nodiscard]] static QString of(ColorSpace v);
    [[nodiscard]] static QString of(Feature v);
    [[nodiscard]] static QString of(BackendPreference v);
    [[nodiscard]] static QString of(AudioServer v);

    /// User-facing explanation of an error, without developer details.
    [[nodiscard]] static QString explain(const Error& error);
    [[nodiscard]] static QString shortcutAction(const QString& action);
};

} // namespace lcs::gui
