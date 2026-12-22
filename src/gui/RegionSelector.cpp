// SPDX-License-Identifier: MIT
#include "gui/RegionSelector.h"

#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QStyle>
#include <QWidget>

namespace lcs::gui {
namespace {

constexpr int kHandleTolerance = 8; ///< Logical pixels.
constexpr int kFastStep = 10;
const QColor kShade(0, 0, 0, 120);
const QColor kAccent(0x1a, 0x73, 0xe8);

QRect toQt(const Rect& r) {
    return {r.x, r.y, r.width, r.height};
}

} // namespace

/// One frameless full-screen window per monitor; all of them share the model.
class SelectorOverlay final : public QWidget {
public:
    SelectorOverlay(RegionSelector& owner, Rect imageArea)
        : QWidget(nullptr, Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint),
          owner_(owner), area_(imageArea) {
        setMouseTracking(true);
        setCursor(Qt::CrossCursor);
        setAttribute(Qt::WA_OpaquePaintEvent);
        setObjectName(QStringLiteral("selectorOverlay"));
        setAccessibleName(
            QCoreApplication::translate("lcs::gui::RegionSelector", "Region selection"));
        createButtons();
    }

    /// Repaints, and moves the buttons to the selection unless the user is dragging.
    void refresh() {
        update();
        const Rect s = owner_.model().selection();
        const bool here = !s.intersected(area_).empty() && s.x + s.width > area_.x &&
                          s.x + s.width <= area_.x + area_.width && s.y + s.height > area_.y &&
                          s.y + s.height <= area_.y + area_.height;
        if (!here || owner_.dragging() || !owner_.model().canConfirm() ||
            owner_.model().mode() != RegionModel::Mode::Region) {
            buttons_->hide();
            return;
        }
        constexpr int kGap = 8;
        const QRect target = toWidget(s);
        const QSize size = buttons_->sizeHint();
        int y = target.bottom() + kGap;
        if (y + size.height() > height()) {
            const bool roomInside = target.height() > 3 * size.height();
            const int above = target.top() - 2 * size.height() - kGap; // Leaves the label free.
            y = roomInside ? target.bottom() - size.height() - kGap : std::max(0, above);
        }
        const int x =
            std::clamp(target.right() - size.width() + 1, 0, std::max(0, width() - size.width()));
        buttons_->setGeometry({{x, y}, size});
        buttons_->show();
        buttons_->raise();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
        painter.drawImage(rect(), owner_.image(), toQt(area_));
        painter.fillRect(rect(), kShade);
        const Rect selection = owner_.model().selection();
        const Rect visible = selection.intersected(area_);
        if (!visible.empty()) {
            const QRect target = toWidget(visible);
            painter.drawImage(target, owner_.image(), toQt(visible));
            painter.setPen(QPen(kAccent, 2));
            painter.drawRect(target.adjusted(0, 0, -1, -1));
            if (owner_.model().mode() == RegionModel::Mode::Region) {
                drawHandles(painter, toWidget(selection));
            }
            drawLabel(painter, target, selection);
        } else if (selection.empty()) {
            drawHint(painter);
        }
    }

    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::RightButton) {
            owner_.cancel();
            return;
        }
        owner_.model().press(toImage(event->position()), tolerance());
        if (owner_.model().mode() == RegionModel::Mode::Pick) {
            owner_.confirm();
            return;
        }
        owner_.setDragging(true);
        owner_.refresh();
    }
    void mouseMoveEvent(QMouseEvent* event) override {
        const Point p = toImage(event->position());
        owner_.model().move(p);
        updateCursor(owner_.model().handleAt(p, tolerance()));
        owner_.refresh();
    }
    void mouseReleaseEvent(QMouseEvent*) override {
        owner_.model().release();
        owner_.setDragging(false);
        owner_.refresh();
    }
    void mouseDoubleClickEvent(QMouseEvent*) override { owner_.confirm(); }

    void keyPressEvent(QKeyEvent* event) override {
        const int step = event->modifiers().testFlag(Qt::ControlModifier) ? kFastStep : 1;
        const bool resize = event->modifiers().testFlag(Qt::ShiftModifier);
        switch (event->key()) {
        case Qt::Key_Escape:
            owner_.cancel();
            return;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            owner_.confirm();
            return;
        case Qt::Key_Left:
            owner_.model().nudge(-step, 0, resize);
            break;
        case Qt::Key_Right:
            owner_.model().nudge(step, 0, resize);
            break;
        case Qt::Key_Up:
            owner_.model().nudge(0, -step, resize);
            break;
        case Qt::Key_Down:
            owner_.model().nudge(0, step, resize);
            break;
        default:
            QWidget::keyPressEvent(event);
            return;
        }
        owner_.refresh();
    }
    /// A window manager can still close the window; treat that as a cancellation.
    void closeEvent(QCloseEvent*) override { owner_.cancel(); }

private:
    /// They never take the focus, so the keys keep working.
    void createButtons() {
        buttons_ = new QFrame(this);
        buttons_->setObjectName(QStringLiteral("selectorButtons"));
        buttons_->setAutoFillBackground(true);
        buttons_->setFrameShape(QFrame::StyledPanel);
        buttons_->setCursor(Qt::ArrowCursor);
        buttons_->setAttribute(Qt::WA_NoMousePropagation);
        buttons_->hide();
        auto* layout = new QHBoxLayout(buttons_);
        constexpr int kPadding = 6;
        layout->setContentsMargins(kPadding, kPadding, kPadding, kPadding);
        const auto add = [&](QStyle::StandardPixmap pixmap, const QString& text, const char* name) {
            auto* button = new QPushButton(style()->standardIcon(pixmap), text, buttons_);
            button->setObjectName(QLatin1String(name));
            button->setFocusPolicy(Qt::NoFocus);
            layout->addWidget(button);
            return button;
        };
        connect(add(QStyle::SP_DialogApplyButton,
                    QCoreApplication::translate("lcs::gui::RegionSelector", "Capture (Enter)"),
                    "selectorConfirm"),
                &QPushButton::clicked, &owner_, &RegionSelector::confirm);
        connect(add(QStyle::SP_DialogCancelButton,
                    QCoreApplication::translate("lcs::gui::RegionSelector", "Cancel (Esc)"),
                    "selectorCancel"),
                &QPushButton::clicked, &owner_, &RegionSelector::cancel);
    }

    [[nodiscard]] double scale() const {
        return static_cast<double>(area_.width) / std::max(1, width());
    }
    [[nodiscard]] int tolerance() const { return static_cast<int>(kHandleTolerance * scale()); }
    [[nodiscard]] Point toImage(QPointF p) const {
        return {area_.x + static_cast<int>(p.x() * scale()),
                area_.y + static_cast<int>(p.y() * area_.height / std::max(1, height()))};
    }
    [[nodiscard]] QRect toWidget(const Rect& r) const {
        const double s = 1.0 / scale();
        return QRectF((r.x - area_.x) * s, (r.y - area_.y) * s, r.width * s, r.height * s)
            .toAlignedRect();
    }

    void updateCursor(RegionModel::Handle handle) {
        using H = RegionModel::Handle;
        switch (handle) {
        case H::Left:
        case H::Right:
            setCursor(Qt::SizeHorCursor);
            break;
        case H::Top:
        case H::Bottom:
            setCursor(Qt::SizeVerCursor);
            break;
        case H::TopLeft:
        case H::BottomRight:
            setCursor(Qt::SizeFDiagCursor);
            break;
        case H::TopRight:
        case H::BottomLeft:
            setCursor(Qt::SizeBDiagCursor);
            break;
        case H::Move:
            setCursor(Qt::SizeAllCursor);
            break;
        default:
            setCursor(Qt::CrossCursor);
            break;
        }
    }

    static void drawHandles(QPainter& painter, const QRect& r) {
        constexpr int kSize = 7;
        painter.setBrush(Qt::white);
        for (const QPoint& c :
             {r.topLeft(), r.topRight(), r.bottomLeft(), r.bottomRight(),
              QPoint(r.center().x(), r.top()), QPoint(r.center().x(), r.bottom()),
              QPoint(r.left(), r.center().y()), QPoint(r.right(), r.center().y())}) {
            painter.drawRect(c.x() - kSize / 2, c.y() - kSize / 2, kSize, kSize);
        }
        painter.setBrush(Qt::NoBrush);
    }

    void drawLabel(QPainter& painter, const QRect& target, const Rect& selection) const {
        const QString text = QStringLiteral("%1 × %2   (%3, %4)")
                                 .arg(selection.width)
                                 .arg(selection.height)
                                 .arg(selection.x)
                                 .arg(selection.y);
        QRect box = painter.fontMetrics().boundingRect(text).adjusted(-8, -4, 8, 4);
        box.moveTopLeft({target.left(), target.top() - box.height() - 6});
        if (box.top() < 0) {
            box.moveTop(target.top() + 6);
        }
        box.moveLeft(std::clamp(box.left(), 0, std::max(0, width() - box.width())));
        painter.fillRect(box, kAccent);
        painter.setPen(Qt::white);
        painter.drawText(box, Qt::AlignCenter, text);
    }

    void drawHint(QPainter& painter) const {
        const QString text =
            owner_.model().mode() == RegionModel::Mode::Pick
                ? QCoreApplication::translate("lcs::gui::RegionSelector",
                                              "Click a window to select it. Esc cancels.")
                : QCoreApplication::translate("lcs::gui::RegionSelector",
                                              "Drag to select a region. Then choose Capture or "
                                              "press Enter. Esc cancels, arrow keys "
                                              "adjust.");
        QFont font = painter.font();
        font.setPointSize(font.pointSize() + 3);
        painter.setFont(font);
        // Its own background keeps the text readable on any desktop.
        constexpr int kPadding = 16;
        const int flags = Qt::AlignCenter | Qt::TextWordWrap;
        const QRect box =
            painter.boundingRect(rect().adjusted(width() / 8, 0, -width() / 8, 0), flags, text);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0, 0, 0, 200));
        painter.drawRoundedRect(box.adjusted(-kPadding, -kPadding / 2, kPadding, kPadding / 2), 8,
                                8);
        painter.setPen(Qt::white);
        painter.drawText(box, flags, text);
    }

    RegionSelector& owner_;
    QFrame* buttons_ = nullptr;
    Rect area_; ///< Part of the desktop image shown by this overlay.
};

RegionSelector::RegionSelector(QImage desktop, Rect bounds, std::vector<MonitorInfo> monitors,
                               RegionModel::Mode mode, std::vector<Rect> candidates,
                               QObject* parent)
    : QObject(parent), desktop_(std::move(desktop)), bounds_(bounds),
      monitors_(std::move(monitors)),
      model_({0, 0, desktop_.width(), desktop_.height()}, mode, std::move(candidates)) {}

RegionSelector::~RegionSelector() = default;

void RegionSelector::show() {
    const Rect whole{0, 0, desktop_.width(), desktop_.height()};
    const auto screens = QGuiApplication::screens();
    for (qsizetype i = 0; i < screens.size(); ++i) {
        QScreen* screen = screens[i];
        // Qt and the backend name outputs identically (RandR or wl_output names).
        const auto match =
            std::find_if(monitors_.begin(), monitors_.end(), [screen](const auto& m) {
                return screen->name() == QString::fromStdString(m.name);
            });
        Rect area = whole;
        if (match != monitors_.end()) {
            area = mapRect(match->geometry, bounds_, whole);
        } else if (screens.size() > 1) {
            const QRect g = screen->geometry();
            const QRect v = screen->virtualGeometry();
            area = mapRect({g.x(), g.y(), g.width(), g.height()},
                           {v.x(), v.y(), v.width(), v.height()}, whole);
        }
        auto overlay = std::make_unique<SelectorOverlay>(*this, area);
        overlay->setScreen(screen);
        overlay->setGeometry(screen->geometry());
        overlay->showFullScreen();
        overlay->raise();
        overlays_.push_back(std::move(overlay));
    }
    if (!overlays_.empty()) {
        overlays_.front()->activateWindow();
        overlays_.front()->setFocus();
    }
}

void RegionSelector::refresh() {
    for (const auto& overlay : overlays_) {
        overlay->refresh();
    }
}

void RegionSelector::finish() {
    done_ = true;
    for (const auto& overlay : overlays_) {
        overlay->hide();
    }
}

void RegionSelector::confirm() {
    if (done_ || !model_.canConfirm()) {
        return;
    }
    finish();
    const auto picked = model_.picked();
    emit selected(model_.selection(), picked ? static_cast<int>(*picked) : -1);
}

void RegionSelector::cancel() {
    if (!done_) {
        finish();
        emit cancelled();
    }
}

} // namespace lcs::gui
