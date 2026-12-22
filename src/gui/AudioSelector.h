// SPDX-License-Identifier: MIT
/// \file AudioSelector.h
/// \brief The three lists of sound sources, shared by the video page and the capture panel.
#pragma once

#include "gui/AppController.h"

class QComboBox;
class QFormLayout;

namespace lcs::gui {

/// The widgets belong to the form. In each list, the first entry means "not recorded".
struct AudioSelector {
    explicit AudioSelector(QFormLayout& form);

    /// Lists the current sources. Without a sound server, the lists are disabled.
    void fill(AppController& controller) const;
    /// Selects what \p settings contain; the default device replaces a missing one.
    void show(const Settings& settings) const;
    void store(Settings& settings) const;
    [[nodiscard]] std::vector<AudioSource> applications() const;

    QComboBox* system;
    QComboBox* microphone;
    QComboBox* application;
};

} // namespace lcs::gui
