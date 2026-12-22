// SPDX-License-Identifier: MIT
#include "desktop/Autostart.h"

#include "core/ProjectInfo.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

namespace lcs {

QString Autostart::entryPath() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
           QStringLiteral("/autostart/") + QLatin1String(project::kApplicationId) +
           QStringLiteral(".desktop");
}

bool Autostart::isEnabled() {
    return QFileInfo::exists(entryPath());
}

Status Autostart::setEnabled(bool enabled) {
    const QString path = entryPath();
    if (!enabled) {
        if (QFile::exists(path) && !QFile::remove(path)) {
            return Error(ErrorCode::PermissionDenied, "cannot remove the autostart entry");
        }
        return {};
    }
    // An absolute path: many sessions start without ~/.local/bin in PATH.
    const QString content =
        QStringLiteral("[Desktop Entry]\n"
                       "Type=Application\n"
                       "Name=%1\n"
                       "Exec=%2 --tray\n"
                       "TryExec=%2\n"
                       "Icon=%3\n"
                       "Terminal=false\n"
                       "X-GNOME-Autostart-Delay=5\n")
            .arg(QLatin1String(project::kName), QCoreApplication::applicationFilePath(),
                 QLatin1String(project::kApplicationId));
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(content.toUtf8()) < 0 || !file.commit()) {
        return Error(ErrorCode::PermissionDenied, "cannot write the autostart entry");
    }
    return {};
}

} // namespace lcs
