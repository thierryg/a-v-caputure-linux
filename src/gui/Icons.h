// SPDX-License-Identifier: MIT
/// \file Icons.h
/// \brief Icons drawn at run time in the palette color, so they suit every theme.
#pragma once

#include "domain/Capture.h"
#include "domain/RecordingState.h"

#include <QIcon>

namespace lcs::gui {

enum class Glyph {
    Camera,
    Video,
    Sources,
    Settings,
    History,
    Diagnostics,
    About,
    Record,
    Pause,
    Stop,
    Gallery,
    Copy,
    Play,
    Sound,
    Muted
};

[[nodiscard]] QIcon applicationIcon();
[[nodiscard]] QIcon icon(Glyph glyph);
[[nodiscard]] QIcon targetIcon(TargetKind kind);
/// Application icon with a red or amber badge while recording or paused.
[[nodiscard]] QIcon trayIcon(RecordingState state);

} // namespace lcs::gui
