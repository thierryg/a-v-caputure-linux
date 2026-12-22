// SPDX-License-Identifier: MIT
/// \file Forms.h
/// \brief Helpers that bind widgets to values, shared by all pages.
#pragma once

#include "gui/Text.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QSpinBox>
#include <functional>

namespace lcs::gui {

using ChangeHandler = std::function<void()>;

/// Each function adds one row to \p form. The widget starts with \p value and
/// writes every change back; \p value must outlive the widget.
inline QCheckBox* addCheck(QFormLayout& form, const char* name, const QString& label, bool& value,
                           const ChangeHandler& changed = {}) {
    auto* box = new QCheckBox(label);
    box->setObjectName(QLatin1String(name));
    box->setChecked(value);
    QObject::connect(box, &QCheckBox::toggled, box, [&value, changed](bool on) {
        value = on;
        if (changed)
            changed();
    });
    form.addRow(box);
    return box;
}

inline QSpinBox* addSpin(QFormLayout& form, const char* name, const QString& label, int& value,
                         int minimum, int maximum, const QString& suffix = {},
                         const QString& zeroText = {}, const ChangeHandler& changed = {}) {
    auto* box = new QSpinBox;
    box->setObjectName(QLatin1String(name));
    box->setRange(minimum, maximum);
    box->setSuffix(suffix);
    if (minimum == 0) {
        box->setSpecialValueText(zeroText);
    }
    box->setValue(value);
    QObject::connect(box, &QSpinBox::valueChanged, box, [&value, changed](int v) {
        value = v;
        if (changed)
            changed();
    });
    form.addRow(label, box);
    return box;
}

inline QLineEdit* addText(QFormLayout& form, const char* name, const QString& label,
                          std::string& value, const QString& placeholder = {}) {
    auto* edit = new QLineEdit(QString::fromStdString(value));
    edit->setObjectName(QLatin1String(name));
    edit->setPlaceholderText(placeholder);
    QObject::connect(edit, &QLineEdit::textChanged, edit,
                     [&value](const QString& text) { value = text.toStdString(); });
    form.addRow(label, edit);
    return edit;
}

template <typename E>
QComboBox* addEnum(
    QFormLayout& form, const char* name, const QString& label, E& value,
    const ChangeHandler& changed = {},
    const std::function<bool(E)>& accept = [](E) { return true; }) {
    auto* combo = new QComboBox;
    combo->setObjectName(QLatin1String(name));
    for (const E candidate : allValues<E>()) {
        if (accept(candidate)) {
            combo->addItem(Text::of(candidate), static_cast<int>(candidate));
        }
    }
    combo->setCurrentIndex(std::max(0, combo->findData(static_cast<int>(value))));
    QObject::connect(combo, &QComboBox::currentIndexChanged, combo, [combo, &value, changed] {
        value = static_cast<E>(combo->currentData().toInt());
        if (changed)
            changed();
    });
    form.addRow(label, combo);
    return combo;
}

} // namespace lcs::gui
