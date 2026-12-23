// SPDX-License-Identifier: MIT
/// \file FileActions.h
/// \brief Buttons that hand a captured file to other applications.
#pragma once

#include "desktop/ExternalApplications.h"

#include <QWidget>
#include <optional>

class QMenu;
class QPushButton;

namespace lcs::gui {

/// "Open", "Open with", "Open in GIMP" for images, and "Show in the folder".
class FileActions : public QWidget {
    Q_OBJECT
public:
    explicit FileActions(QWidget* parent = nullptr);
    /// An empty path, or a file that no longer exists, disables what is impossible.
    void setFile(const QString& path);
    void open();

private:
    void fillMenu();
    void launch(const ExternalApplication& application);

    QString path_;
    QPushButton* open_;
    QPushButton* with_;
    QPushButton* gimp_;
    QPushButton* folder_;
    QMenu* menu_;
    std::optional<ExternalApplication> gimpApplication_;
};

} // namespace lcs::gui
