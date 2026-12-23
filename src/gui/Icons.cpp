// SPDX-License-Identifier: MIT
#include "gui/Icons.h"

#include "core/ProjectInfo.h"

#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <functional>

namespace lcs::gui {
namespace {

constexpr int kCanvas = 48;
const QColor kRed(0xd9, 0x30, 0x25);
const QColor kAmber(0xf9, 0xab, 0x00);

/// Draws on a 48×48 grid at 1x and 2x density, for the normal, disabled, and selected states.
QIcon draw(const std::function<void(QPainter&, const QColor&)>& paint) {
    QIcon icon;
    const QPalette palette = QGuiApplication::palette();
    const std::pair<QIcon::Mode, QColor> modes[] = {
        {QIcon::Normal, palette.color(QPalette::Active, QPalette::ButtonText)},
        {QIcon::Disabled, palette.color(QPalette::Disabled, QPalette::ButtonText)},
        {QIcon::Selected, palette.color(QPalette::Active, QPalette::HighlightedText)}};
    for (const auto& [mode, color] : modes) {
        for (const int density : {1, 2}) {
            QPixmap pixmap(kCanvas * density, kCanvas * density);
            pixmap.setDevicePixelRatio(density);
            pixmap.fill(Qt::transparent);
            QPainter painter(&pixmap);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(QPen(color, 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            paint(painter, color);
            icon.addPixmap(pixmap, mode);
        }
    }
    return icon;
}

} // namespace

QIcon applicationIcon() {
    return QIcon::fromTheme(QLatin1String(project::kApplicationId),
                            QIcon(QStringLiteral(":/icons/app-256.png")));
}

QIcon icon(Glyph glyph) {
    return draw([glyph](QPainter& p, const QColor& color) {
        switch (glyph) {
        case Glyph::Camera:
            p.drawRoundedRect(5, 14, 38, 26, 4, 4);
            p.drawPolyline(QPolygon({{16, 14}, {19, 8}, {29, 8}, {32, 14}}));
            p.drawEllipse(QPoint(24, 27), 8, 8);
            break;
        case Glyph::Video:
            p.drawRoundedRect(5, 12, 26, 24, 4, 4);
            p.drawPolygon(QPolygon({{31, 21}, {43, 14}, {43, 34}, {31, 27}}));
            break;
        case Glyph::Sources:
            p.drawRoundedRect(5, 8, 38, 26, 3, 3);
            p.drawLine(16, 42, 32, 42);
            p.drawLine(24, 34, 24, 42);
            break;
        case Glyph::Settings:
            for (int i = 0; i < 3; ++i) {
                const int y = 12 + i * 12;
                p.drawLine(6, y, 42, y);
                p.setBrush(color);
                p.drawEllipse(QPoint(i == 1 ? 32 : 16, y), 4, 4);
                p.setBrush(Qt::NoBrush);
            }
            break;
        case Glyph::History:
            p.drawEllipse(QPoint(24, 24), 18, 18);
            p.drawPolyline(QPolygon({{24, 13}, {24, 24}, {32, 29}}));
            break;
        case Glyph::Diagnostics:
            p.drawPolyline(QPolygon({{4, 26}, {14, 26}, {19, 12}, {27, 38}, {32, 26}, {44, 26}}));
            break;
        case Glyph::About:
            p.drawEllipse(QPoint(24, 24), 18, 18);
            p.drawLine(24, 22, 24, 33);
            p.drawPoint(24, 15);
            break;
        case Glyph::Record:
            p.setPen(Qt::NoPen);
            p.setBrush(kRed);
            p.drawEllipse(QPoint(24, 24), 15, 15);
            break;
        case Glyph::Pause:
            p.setBrush(color);
            p.drawRect(13, 11, 6, 26);
            p.drawRect(29, 11, 6, 26);
            break;
        case Glyph::Stop:
            p.setBrush(color);
            p.drawRect(12, 12, 24, 24);
            break;
        case Glyph::Gallery:
            p.drawRoundedRect(5, 8, 38, 32, 3, 3);
            p.drawEllipse(QPoint(15, 18), 3, 3);
            p.drawPolyline(QPolygon({{6, 36}, {18, 26}, {24, 31}, {33, 20}, {42, 30}}));
            break;
        case Glyph::Copy:
            p.drawRoundedRect(17, 17, 24, 24, 3, 3);
            p.drawPolyline(QPolygon({{11, 31}, {7, 31}, {7, 7}, {31, 7}, {31, 11}}));
            break;
        case Glyph::Play:
            p.setBrush(color);
            p.drawPolygon(QPolygon({{15, 10}, {37, 24}, {15, 38}}));
            break;
        case Glyph::Sound:
        case Glyph::Muted:
            p.drawPolygon(QPolygon({{6, 19}, {13, 19}, {23, 10}, {23, 38}, {13, 29}, {6, 29}}));
            if (glyph == Glyph::Muted) {
                p.drawLine(31, 19, 41, 29);
                p.drawLine(41, 19, 31, 29);
            } else {
                p.drawArc(20, 16, 14, 16, -60 * 16, 120 * 16);
                p.drawArc(16, 9, 26, 30, -60 * 16, 120 * 16);
            }
            break;
        }
    });
}

QIcon targetIcon(TargetKind kind) {
    return draw([kind](QPainter& p, const QColor& color) {
        switch (kind) {
        case TargetKind::Desktop:
            p.drawRoundedRect(3, 12, 20, 16, 2, 2);
            p.drawRoundedRect(25, 12, 20, 16, 2, 2);
            p.drawLine(9, 36, 17, 36);
            p.drawLine(31, 36, 39, 36);
            break;
        case TargetKind::Monitor:
            p.drawRoundedRect(7, 9, 34, 23, 3, 3);
            p.drawLine(16, 40, 32, 40);
            p.drawLine(24, 32, 24, 40);
            break;
        case TargetKind::Region: {
            QPen dashed = p.pen();
            dashed.setDashPattern({2, 2});
            p.setPen(dashed);
            p.drawRect(8, 10, 32, 28);
            break;
        }
        case TargetKind::Window:
        case TargetKind::ActiveWindow:
            p.drawRoundedRect(6, 9, 36, 30, 3, 3);
            if (kind == TargetKind::ActiveWindow) {
                p.fillRect(QRect(7, 10, 34, 8), color);
            } else {
                p.drawLine(6, 18, 42, 18);
            }
            break;
        }
    });
}

QIcon trayIcon(RecordingState state) {
    const QIcon base = applicationIcon();
    if (state == RecordingState::Idle) {
        return base;
    }
    QPixmap pixmap = base.pixmap(kCanvas, kCanvas);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(Qt::white, 2));
    painter.setBrush(state == RecordingState::Paused ? kAmber : kRed);
    painter.drawEllipse(QPoint(34, 34), 12, 12);
    painter.end();
    return QIcon(pixmap);
}

} // namespace lcs::gui
