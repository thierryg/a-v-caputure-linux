// SPDX-License-Identifier: MIT
/// \file SingleInstance.h
/// \brief One GUI process per session, remotely controllable over D-Bus.
#pragma once

#include <QObject>
#include <QString>

namespace lcs {

/// Exported on the session bus under the application identifier.
///
/// Desktop shortcuts run `linux-capture-studio --capture …`; when an instance is
/// running the command line forwards the action here instead of starting twice.
class SingleInstance : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.linuxcapture.Studio")
public:
    using QObject::QObject;

    /// \return true if this process now owns the application name.
    [[nodiscard]] bool acquire();
    /// Sends \p action to the running instance. \return false if there is none.
    [[nodiscard]] static bool forward(const QString& action);

    /// Action identifiers accepted by Activate().
    [[nodiscard]] static bool isKnownAction(const QString& action);

public slots:
    /// D-Bus method. Unknown actions are rejected.
    Q_SCRIPTABLE bool Activate(const QString& action);

signals:
    void actionRequested(const QString& action);
};

} // namespace lcs
