#include "ui/MapOverlay.h"

#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace pl {

void drawMapOverlay(QPainter &p, const MapOverlay &o, const std::function<QPointF(double, double)> &toScreen)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    if (o.dot) {
        p.setPen(QPen(Qt::white, 1.5));
        p.setBrush(QColor(0x12, 0x80, 0x7a, o.strong ? 255 : 190));
        const double r = o.strong ? 7 : 5;
        p.drawEllipse(toScreen(o.longitude, o.latitude), r, r);
        p.restore();
        return;
    }
    const QColor amber(0xd9, 0x82, 0x2b);
    QColor fill = amber;
    fill.setAlpha(o.strong ? 70 : 30);
    p.setBrush(fill);
    p.setPen(QPen(amber, o.strong ? 3 : 2));
    if (!o.rings.isEmpty()) {
        QPainterPath path;
        path.setFillRule(Qt::OddEvenFill);
        for (const QList<QPointF> &ring : o.rings) {
            QPolygonF poly;
            for (const QPointF &pt : ring)
                poly << toScreen(pt.x(), pt.y());
            path.addPolygon(poly);
            path.closeSubpath();
        }
        p.drawPath(path);
    } else if (o.radiusKm > 0) {
        QPolygonF ring;
        const double dLat = qRadiansToDegrees(o.radiusKm / 6371.0);
        const double cosLat = std::max(0.01, std::cos(qDegreesToRadians(o.latitude)));
        for (int i = 0; i <= 72; ++i) {
            const double a = qDegreesToRadians(i * 5.0);
            ring << toScreen(o.longitude + dLat / cosLat * std::sin(a), o.latitude + dLat * std::cos(a));
        }
        p.drawPolygon(ring);
    }
    if (!o.label.isEmpty()) {
        QFont font = p.font();
        font.setBold(true);
        font.setPixelSize(12);
        p.setFont(font);
        const QFontMetrics fm(font);
        const double size = std::max(18, fm.horizontalAdvance(o.label) + 8);
        const QPointF at = toScreen(o.longitude, o.latitude);
        const QRectF badge(at.x() - size / 2, at.y() - size / 2, size, size);
        p.setPen(QPen(Qt::white, 2));
        p.setBrush(amber.darker(o.strong ? 130 : 100));
        p.drawEllipse(badge);
        p.setPen(Qt::white);
        p.drawText(badge, Qt::AlignCenter, o.label);
    }
    p.restore();
}

} // namespace pl
