// SPDX-License-Identifier: MIT
#include "core/Logger.h"
#include "core/ProjectInfo.h"
#include "gui/FileActions.h"
#include "gui/Icons.h"
#include "gui/MediaViewer.h"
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
#include <QSignalBlocker>
#include <QSplitter>
#include <QTabBar>
#include <QTableWidget>
#include <QTime>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>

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

namespace {
enum HistoryColumn { kDate, kDuration, kFile };
enum HistoryTab { kImages, kVideos };
} // namespace

HistoryPage::HistoryPage(AppController& controller, QWidget* parent)
    : QWidget(parent), controller_(controller), tabs_(new QTabBar(this)),
      table_(makeTable({tr("Date"), tr("Duration"), tr("File")})),
      viewer_(new MediaViewer(controller, this)),
      clear_(new QPushButton(tr("Clear the history"), this)) {
    tabs_->setObjectName(QStringLiteral("historyTabs"));
    table_->setObjectName(QStringLiteral("historyTable"));
    tabs_->addTab(icon(Glyph::Camera), QString());
    tabs_->addTab(icon(Glyph::Video), QString());
    tabs_->setExpanding(false);
    auto* header = new QHBoxLayout;
    header->addWidget(tabs_, 1);
    header->addWidget(clear_);
    auto* splitter = new QSplitter(Qt::Vertical, this);
    splitter->addWidget(table_);
    splitter->addWidget(viewer_);
    splitter->setChildrenCollapsible(false);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 3);
    auto* layout = new QVBoxLayout(this);
    layout->addLayout(header);
    layout->addWidget(splitter, 1);

    connect(tabs_, &QTabBar::currentChanged, this, [this] { fill({}); });
    connect(table_, &QTableWidget::itemSelectionChanged, this, &HistoryPage::preview);
    connect(table_, &QTableWidget::cellDoubleClicked, &viewer_->actions(), &FileActions::open);
    connect(clear_, &QPushButton::clicked, this, [this] {
        if (QMessageBox::question(this, tr("Clear the history"),
                                  tr("Forget all entries? The captured files are kept.")) ==
            QMessageBox::Yes) {
            if (const Status status = controller_.history().clear(); !status) {
                logError("gui.history", status.error());
            }
            refresh();
        }
    });
    const auto refreshIfVisible = [this] {
        if (isVisible()) {
            refresh();
        }
    };
    connect(&controller, &AppController::screenshotSaved, this, refreshIfVisible);
    connect(&controller, &AppController::recordingSaved, this, refreshIfVisible);
}

void HistoryPage::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    refresh();
}

bool HistoryPage::videos() const {
    return tabs_->currentIndex() == kVideos;
}

void HistoryPage::refresh() {
    const auto& entries = controller_.history().entries();
    const auto videoCount = std::count_if(entries.begin(), entries.end(),
                                          [](const HistoryEntry& entry) { return entry.video; });
    tabs_->setTabText(kImages, tr("Images (%1)").arg(entries.size() - videoCount));
    tabs_->setTabText(kVideos, tr("Videos (%1)").arg(videoCount));
    clear_->setEnabled(!entries.isEmpty());

    QString selected = selectedPath();
    const QString newest = entries.isEmpty() ? QString() : entries.first().path;
    if (newest != newest_ && !entries.isEmpty()) { // Show what was captured last.
        const QSignalBlocker blocker(tabs_);
        tabs_->setCurrentIndex(entries.first().video ? kVideos : kImages);
        selected = newest;
    }
    newest_ = newest;
    fill(selected);
}

void HistoryPage::fill(const QString& path) {
    {
        const QSignalBlocker blocker(table_);
        table_->setRowCount(0);
        table_->setColumnHidden(kDuration, !videos());
        int selected = 0;
        for (const auto& entry : controller_.history().entries()) {
            if (entry.video != videos()) {
                continue;
            }
            const int row = table_->rowCount();
            addRow(*table_, {QLocale().toString(entry.created, QLocale::ShortFormat),
                             QTime(0, 0)
                                 .addMSecs(static_cast<int>(entry.durationMs))
                                 .toString(QStringLiteral("HH:mm:ss")),
                             entry.path});
            if (!QFileInfo::exists(entry.path)) {
                auto* item = table_->item(row, kFile);
                item->setToolTip(tr("The file was moved or deleted."));
                item->setForeground(palette().color(QPalette::Disabled, QPalette::Text));
            }
            if (entry.path == path && selected == 0) {
                selected = row;
            }
        }
        if (table_->rowCount() > 0) {
            table_->selectRow(selected);
        }
    }
    preview();
}

void HistoryPage::preview() {
    if (const QString path = selectedPath(); !path.isEmpty()) {
        viewer_->showMedia(path, videos());
    } else {
        viewer_->clear(videos() ? tr("No video yet.") : tr("No image yet."));
    }
}

QString HistoryPage::selectedPath() const {
    const auto rows = table_->selectionModel()->selectedRows(kFile);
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
    return QStringLiteral("<h2>%1</h2><p>%2</p><p>%3</p><p>%4</p><p><b>%5</b></p><p>%6</p>")
        .arg(QLatin1String(project::kName),
             AboutPage::tr("Version %1").arg(QLatin1String(project::kVersion)),
             AboutPage::tr("Screen capture and video recording for the Linux desktop."),
             AboutPage::tr("Project page: %1").arg(link),
             AboutPage::tr("License: %1").arg(QStringLiteral("MIT")),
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

QPlainTextEdit* licenseText(const QString& name) {
    auto* license = new QPlainTextEdit;
    license->setObjectName(name);
    license->setReadOnly(true);
    license->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    QFile file(QStringLiteral(":/LICENSE"));
    if (file.open(QIODevice::ReadOnly)) {
        license->setPlainText(QString::fromUtf8(file.readAll()));
    }
    return license;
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
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    auto* open = buttons->addButton(tr("Open the project page"), QDialogButtonBox::ActionRole);
    connect(open, &QPushButton::clicked, this,
            [] { QDesktopServices::openUrl(QUrl(QLatin1String(project::kHomepage))); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);
    auto* layout = new QVBoxLayout(this);
    layout->addWidget(aboutImage(96));
    layout->addWidget(aboutLabel());
    layout->addWidget(new QLabel(tr("License:")));
    layout->addWidget(licenseText(QStringLiteral("licenseText")), 1);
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
    layout->addWidget(aboutImage(96));
    layout->addWidget(aboutLabel());
    layout->addWidget(licenseText(QStringLiteral("aboutLicense")), 1);
    layout->addWidget(details, 0, Qt::AlignCenter);
}

} // namespace lcs::gui
