// SPDX-License-Identifier: MIT
#include "core/Logger.h"
#include "core/ProjectInfo.h"
#include "gui/Icons.h"
#include "gui/Pages.h"
#include "gui/Text.h"

#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QSaveFile>
#include <QTableWidget>
#include <QTime>
#include <QUrl>
#include <QVBoxLayout>

namespace lcs::gui {
namespace {

QTableWidget* makeTable(const QStringList& headers) {
    auto* table = new QTableWidget(0, static_cast<int>(headers.size()));
    table->setHorizontalHeaderLabels(headers);
    table->horizontalHeader()->setStretchLastSection(true);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->verticalHeader()->hide();
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setAlternatingRowColors(true);
    return table;
}

void addRow(QTableWidget& table, const QStringList& cells) {
    const int row = table.rowCount();
    table.insertRow(row);
    for (int column = 0; column < cells.size(); ++column) {
        table.setItem(row, column, new QTableWidgetItem(cells[column]));
    }
}

} // namespace

SourcesPage::SourcesPage(AppController& controller, QWidget* parent)
    : QWidget(parent), controller_(controller),
      monitors_(makeTable({tr("Monitor"), tr("Resolution"), tr("Position"), tr("Primary")})),
      windows_(makeTable({tr("Application"), tr("Size and position"), tr("Title")})),
      audio_(makeTable({tr("Type"), tr("Description")})) {
    auto* layout = new QVBoxLayout(this);
    layout->addWidget(new QLabel(tr("Monitors")));
    layout->addWidget(monitors_, 1);
    layout->addWidget(new QLabel(tr("Windows")));
    layout->addWidget(windows_, 2);
    layout->addWidget(new QLabel(tr("Audio sources")));
    layout->addWidget(audio_, 2);
    auto* button = new QPushButton(tr("Refresh"));
    layout->addWidget(button, 0, Qt::AlignRight);
    connect(button, &QPushButton::clicked, this, &SourcesPage::refresh);
}

void SourcesPage::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    refresh();
}

void SourcesPage::refresh() {
    for (auto* table : {monitors_, windows_, audio_}) {
        table->setRowCount(0);
    }
    for (const auto& m : controller_.monitors()) {
        addRow(*monitors_, {QString::fromStdString(m.name),
                            QStringLiteral("%1 × %2").arg(m.geometry.width).arg(m.geometry.height),
                            QStringLiteral("%1, %2").arg(m.geometry.x).arg(m.geometry.y),
                            m.primary ? tr("Yes") : QString()});
    }
    const auto windowList = controller_.capabilities().of(Feature::WindowList);
    if (windowList.supported) {
        for (const auto& w : controller_.windows()) {
            addRow(*windows_, {QString::fromStdString(w.applicationClass),
                               QStringLiteral("%1 × %2 (%3, %4)")
                                   .arg(w.geometry.width)
                                   .arg(w.geometry.height)
                                   .arg(w.geometry.x)
                                   .arg(w.geometry.y),
                               QString::fromStdString(w.title)});
        }
    } else {
        addRow(*windows_, {QString(), QString(), Text::of(windowList.limitation)});
    }
    const auto sources = controller_.audio().sources();
    if (!sources) {
        addRow(*audio_, {QString(), Text::explain(sources.error())});
        return;
    }
    for (const auto& source : *sources) {
        const QString kind = source.kind == AudioSourceKind::Microphone     ? tr("Microphone")
                             : source.kind == AudioSourceKind::SystemOutput ? tr("System audio")
                                                                            : tr("Application");
        addRow(*audio_, {kind, QString::fromStdString(source.description)});
    }
}

HistoryPage::HistoryPage(AppController& controller, QWidget* parent)
    : QWidget(parent), controller_(controller),
      table_(makeTable({tr("Date"), tr("Type"), tr("Duration"), tr("File")})) {
    auto* layout = new QVBoxLayout(this);
    layout->addWidget(table_, 1);
    empty_ = new QLabel(tr("No capture yet. Your images and videos will be listed here."));
    empty_->setAlignment(Qt::AlignCenter);
    empty_->setWordWrap(true);
    layout->addWidget(empty_, 1);
    auto* open = new QPushButton(tr("Open"));
    auto* folder = new QPushButton(tr("Open the folder"));
    auto* clear = new QPushButton(tr("Clear the history"));
    auto* row = new QHBoxLayout;
    row->addWidget(open);
    row->addWidget(folder);
    row->addStretch(1);
    row->addWidget(clear);
    layout->addLayout(row);
    update_ = [this, open, folder, clear] {
        const bool selected = !selectedPath().isEmpty();
        open->setEnabled(selected && QFileInfo::exists(selectedPath()));
        folder->setEnabled(selected);
        clear->setEnabled(table_->rowCount() > 0);
        table_->setVisible(table_->rowCount() > 0);
        empty_->setVisible(table_->rowCount() == 0);
    };
    connect(table_, &QTableWidget::itemSelectionChanged, this, update_);
    const auto openSelected = [this] {
        if (const QString path = selectedPath(); !path.isEmpty()) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(path));
        }
    };
    connect(open, &QPushButton::clicked, this, openSelected);
    connect(table_, &QTableWidget::cellDoubleClicked, this, openSelected);
    connect(folder, &QPushButton::clicked, this, [this] {
        if (const QString path = selectedPath(); !path.isEmpty()) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
        }
    });
    connect(clear, &QPushButton::clicked, this, [this] {
        if (QMessageBox::question(this, tr("Clear the history"),
                                  tr("Forget all entries? The captured files are kept.")) ==
            QMessageBox::Yes) {
            if (const Status status = controller_.history().clear(); !status) {
                logError("gui.history", status.error());
            }
            refresh();
        }
    });
}

void HistoryPage::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    refresh();
}

void HistoryPage::refresh() {
    table_->setRowCount(0);
    for (const auto& entry : controller_.history().entries()) {
        addRow(*table_, {QLocale().toString(entry.created, QLocale::ShortFormat),
                         entry.video ? tr("Video") : tr("Image"),
                         entry.video ? QTime(0, 0)
                                           .addMSecs(static_cast<int>(entry.durationMs))
                                           .toString(QStringLiteral("HH:mm:ss"))
                                     : QString(),
                         entry.path});
        if (!QFileInfo::exists(entry.path)) {
            auto* item = table_->item(table_->rowCount() - 1, 3);
            item->setToolTip(tr("The file was moved or deleted."));
            item->setForeground(palette().color(QPalette::Disabled, QPalette::Text));
        }
    }
    if (table_->rowCount() > 0) {
        table_->selectRow(0);
    }
    update_();
}

QString HistoryPage::selectedPath() const {
    const auto rows = table_->selectionModel()->selectedRows(3);
    return rows.isEmpty() ? QString() : rows.first().data().toString();
}

DiagnosticsPage::DiagnosticsPage(AppController& controller, QWidget* parent)
    : QWidget(parent), controller_(controller),
      probe_(new QPushButton(tr("Test the encoders"), this)), report_(new QPlainTextEdit(this)),
      log_(new QPlainTextEdit(this)) {
    auto* layout = new QVBoxLayout(this);
    for (auto* view : {report_, log_}) {
        view->setReadOnly(true);
        view->setLineWrapMode(QPlainTextEdit::NoWrap);
        QFont fixed(QStringLiteral("monospace"));
        fixed.setStyleHint(QFont::Monospace);
        view->setFont(fixed);
    }
    report_->setObjectName(QStringLiteral("diagnosticReport"));
    layout->addWidget(new QLabel(tr("Environment and capabilities")));
    layout->addWidget(report_, 3);
    layout->addWidget(new QLabel(tr("Recent log messages")));
    layout->addWidget(log_, 2);
    auto* refresh = new QPushButton(tr("Refresh the log"), this);
    auto* save = new QPushButton(tr("Export the report…"), this);
    auto* row = new QHBoxLayout;
    row->addWidget(probe_);
    row->addWidget(refresh);
    row->addStretch(1);
    row->addWidget(save);
    layout->addLayout(row);
    report_->setPlainText(buildDiagnosticReport(controller_.environment(), controller_.backend(),
                                                &controller_.audio(), {}));
    refreshLog();
    connect(probe_, &QPushButton::clicked, this, &DiagnosticsPage::probe);
    connect(refresh, &QPushButton::clicked, this, &DiagnosticsPage::refreshLog);
    connect(save, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getSaveFileName(
            this, tr("Export the report"), QStringLiteral("linux-capture-studio-report.md"),
            QStringLiteral("Markdown (*.md)"));
        if (path.isEmpty()) {
            return;
        }
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(report_->toPlainText().toUtf8()) < 0 ||
            !file.commit()) {
            QMessageBox::warning(this, tr("Export the report"), file.errorString());
        }
    });
}

DiagnosticsPage::~DiagnosticsPage() = default;

void DiagnosticsPage::probe() {
    probe_->setEnabled(false);
    probe_->setText(tr("Testing…"));
    worker_ = std::jthread([this] {
        auto encoders = probeEncoders();
        QMetaObject::invokeMethod(
            this,
            [this, encoders = std::move(encoders)] {
                report_->setPlainText(buildDiagnosticReport(controller_.environment(),
                                                            controller_.backend(),
                                                            &controller_.audio(), encoders));
                probe_->setText(tr("Test the encoders"));
                probe_->setEnabled(true);
            },
            Qt::QueuedConnection);
    });
}

void DiagnosticsPage::refreshLog() {
    QStringList lines;
    for (const auto& record : Logger::instance().recent()) {
        lines << QString::fromStdString(record.format());
    }
    log_->setPlainText(lines.join(QLatin1Char('\n')));
    log_->moveCursor(QTextCursor::End);
    log_->moveCursor(QTextCursor::StartOfLine); // Shows the start of the long lines.
}

namespace {

QString aboutText() {
    const QString link =
        QStringLiteral("<a href=\"%1\">%1</a>").arg(QLatin1String(project::kHomepage));
    return QStringLiteral("<h2>%1</h2><p>%2</p><p>%3</p><p>%4</p><p>%5</p>")
        .arg(QLatin1String(project::kName),
             AboutPage::tr("Version %1").arg(QLatin1String(project::kVersion)),
             AboutPage::tr("Screen capture and video recording for the Linux desktop."),
             AboutPage::tr("Project page: %1").arg(link),
             AboutPage::tr(
                 "Released under the MIT License. This program uses Qt, FFmpeg, PipeWire, "
                 "libxcb, PulseAudio, JACK, ALSA, libpng, libjpeg-turbo, libtiff, libwebp, and "
                 "libavif."));
}

QLabel* aboutLabel() {
    auto* text = new QLabel(aboutText());
    text->setObjectName(QStringLiteral("aboutText"));
    text->setAlignment(Qt::AlignCenter);
    text->setWordWrap(true);
    text->setTextInteractionFlags(Qt::TextBrowserInteraction);
    text->setOpenExternalLinks(true); // Only after a click; the program itself stays offline.
    return text;
}

QLabel* aboutImage(int size) {
    auto* image = new QLabel;
    image->setPixmap(applicationIcon().pixmap(size, size));
    image->setAlignment(Qt::AlignCenter);
    return image;
}

} // namespace

AboutDialog::AboutDialog(QWidget* parent) : QDialog(parent) {
    setObjectName(QStringLiteral("aboutDialog"));
    setWindowTitle(tr("About %1").arg(QLatin1String(project::kName)));
    setAttribute(Qt::WA_DeleteOnClose);
    auto* license = new QPlainTextEdit;
    license->setObjectName(QStringLiteral("licenseText"));
    license->setReadOnly(true);
    license->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    QFile file(QStringLiteral(":/LICENSE"));
    if (file.open(QIODevice::ReadOnly)) {
        license->setPlainText(QString::fromUtf8(file.readAll()));
    }
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    auto* open = buttons->addButton(tr("Open the project page"), QDialogButtonBox::ActionRole);
    connect(open, &QPushButton::clicked, this,
            [] { QDesktopServices::openUrl(QUrl(QLatin1String(project::kHomepage))); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);
    auto* layout = new QVBoxLayout(this);
    layout->addWidget(aboutImage(96));
    layout->addWidget(aboutLabel());
    layout->addWidget(new QLabel(tr("License:")));
    layout->addWidget(license, 1);
    layout->addWidget(buttons);
    resize(720, 640);
}

void AboutDialog::present(QWidget* parent) {
    static QPointer<AboutDialog> dialog;
    if (!dialog) {
        dialog = new AboutDialog(parent);
    }
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
}

AboutPage::AboutPage(QWidget* parent) : QWidget(parent) {
    auto* details = new QPushButton(tr("Project page and license…"));
    details->setObjectName(QStringLiteral("aboutButton"));
    connect(details, &QPushButton::clicked, this, [this] { AboutDialog::present(window()); });
    auto* layout = new QVBoxLayout(this);
    layout->addStretch(1);
    layout->addWidget(aboutImage(128));
    layout->addWidget(aboutLabel());
    layout->addWidget(details, 0, Qt::AlignCenter);
    layout->addStretch(2);
}

} // namespace lcs::gui
