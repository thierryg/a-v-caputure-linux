// SPDX-License-Identifier: MIT
#include "gui/AudioSelector.h"

#include "gui/Text.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QFormLayout>
#include <QSignalBlocker>

namespace lcs::gui {

AudioSelector::AudioSelector(QFormLayout& form)
    : system(new QComboBox), microphone(new QComboBox), application(new QComboBox) {
    constexpr int kVisibleCharacters = 18;
    for (auto* combo : {system, microphone, application}) {
        combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        combo->setMinimumContentsLength(kVisibleCharacters);
    }
    system->setObjectName(QStringLiteral("systemCombo"));
    microphone->setObjectName(QStringLiteral("microphoneCombo"));
    application->setObjectName(QStringLiteral("applicationCombo"));
    form.addRow(QCoreApplication::translate("lcs::gui::VideoPage", "System audio:"), system);
    form.addRow(QCoreApplication::translate("lcs::gui::VideoPage", "Microphone:"), microphone);
    form.addRow(QCoreApplication::translate("lcs::gui::VideoPage", "Application:"), application);
}

void AudioSelector::fill(AppController& controller) const {
    for (auto* combo : {system, microphone, application}) {
        const QSignalBlocker blocker(combo);
        combo->clear();
        combo->addItem(QCoreApplication::translate("lcs::gui::VideoPage", "Not recorded"),
                       QString());
    }
    const auto sources = controller.audio().sources();
    for (auto* combo : {system, microphone, application}) {
        combo->setEnabled(static_cast<bool>(sources));
        combo->setToolTip(sources ? QString() : Text::explain(sources.error()));
    }
    if (!sources) {
        return;
    }
    const QSignalBlocker systemBlocker(system);
    const QSignalBlocker microphoneBlocker(microphone);
    const auto byDefault = QStringLiteral("default");
    system->addItem(QCoreApplication::translate("lcs::gui::VideoPage", "Default output"),
                    byDefault);
    microphone->addItem(QCoreApplication::translate("lcs::gui::VideoPage", "Default input"),
                        byDefault);
    for (const auto& source : *sources) {
        const QString label = QString::fromStdString(source.description);
        const QString id = QString::fromStdString(source.id);
        switch (source.kind) {
        case AudioSourceKind::Microphone:
            microphone->addItem(label, id);
            break;
        case AudioSourceKind::SystemOutput:
            system->addItem(label, id);
            break;
        case AudioSourceKind::Application:
            application->addItem(label, source.streamIndex);
            break;
        }
    }
    for (auto* combo : {system, microphone, application}) {
        for (int i = 0; i < combo->count(); ++i) {
            combo->setItemData(i, combo->itemText(i), Qt::ToolTipRole); // Long names are cut.
        }
    }
    show(controller.settings());
}

void AudioSelector::show(const Settings& settings) const {
    if (!system->isEnabled()) {
        return;
    }
    const auto choose = [](QComboBox* combo, bool enabled, const std::string& id) {
        const QSignalBlocker blocker(combo);
        const int index = combo->findData(QString::fromStdString(id));
        combo->setCurrentIndex(!enabled ? 0 : index > 0 ? index : 1);
    };
    choose(system, settings.video.recordSystemAudio, settings.video.systemAudio);
    choose(microphone, settings.video.recordMicrophone, settings.video.microphone);
}

void AudioSelector::store(Settings& settings) const {
    auto& video = settings.video;
    if (!system->isEnabled()) {
        video.recordSystemAudio = false; // No audio server: record a silent video.
        video.recordMicrophone = false;
        return;
    }
    video.recordSystemAudio = system->currentIndex() > 0;
    video.recordMicrophone = microphone->currentIndex() > 0;
    if (video.recordSystemAudio) {
        video.systemAudio = system->currentData().toString().toStdString();
    }
    if (video.recordMicrophone) {
        video.microphone = microphone->currentData().toString().toStdString();
    }
}

std::vector<AudioSource> AudioSelector::applications() const {
    if (application->currentIndex() <= 0) {
        return {};
    }
    return {{AudioSourceKind::Application,
             {},
             application->currentText().toStdString(),
             application->currentData().toUInt()}};
}

} // namespace lcs::gui
