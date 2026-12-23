// SPDX-License-Identifier: MIT
/// \file ExternalApplications.h
/// \brief Opens files in other applications and shows them in the file manager.
#pragma once

#include "core/Result.h"

#include <QString>
#include <QStringList>
#include <QVector>
#include <optional>

namespace lcs {

/// An installed application, read from its desktop entry.
struct ExternalApplication {
    QString id;   ///< Name of the entry, such as "gimp.desktop".
    QString name; ///< In the language of the user.
    QString icon; ///< Theme icon name or absolute path.
    QString exec; ///< The Exec key, with its field codes.
    QString entryPath;
};

/// Applications that declare support for the type of \p file. The user's default comes
/// first, then the associations the user added, then the others by name.
[[nodiscard]] QVector<ExternalApplication> applicationsFor(const QString& file);

/// The first installed application among \p ids, names of desktop entries.
[[nodiscard]] std::optional<ExternalApplication> findApplication(const QStringList& ids);

/// Program and arguments that open \p file, according to the Desktop Entry specification.
[[nodiscard]] QStringList commandLine(const ExternalApplication& application, const QString& file);

[[nodiscard]] Status openWith(const ExternalApplication& application, const QString& file);

/// Asks the desktop to let the user choose among all applications.
void openWithChooser(const QString& file);

/// Opens the file manager of the desktop with \p file selected: Nautilus, Dolphin, Nemo, Caja,
/// Thunar, and others share one D-Bus interface. Otherwise only the folder is opened.
void showInFileManager(const QString& file);

} // namespace lcs
