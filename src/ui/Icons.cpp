#include "ui/Icons.h"

#include "ui/ThemeManager.h"

#include <QFont>
#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

namespace pl::icons {

namespace {

// Each glyph is drawn on a 24 x 24 grid, scaled to the size asked for.
void drawGlyph(QPainter &p, Id id)
{
    switch (id) {
    case Id::Tree: {
        // A small tree of life: a root, a fork, three leaves.
        p.drawLine(QPointF(12, 17.5), QPointF(12, 13));
        p.drawLine(QPointF(12, 13), QPointF(6.6, 8.4));
        p.drawLine(QPointF(12, 13), QPointF(17.4, 8.4));
        p.drawLine(QPointF(12, 13), QPointF(12, 7));
        p.drawEllipse(QPointF(12, 19.6), 2.1, 2.1);
        p.drawEllipse(QPointF(5.4, 7.0), 2.1, 2.1);
        p.drawEllipse(QPointF(18.6, 7.0), 2.1, 2.1);
        p.drawEllipse(QPointF(12, 4.9), 2.1, 2.1);
        break;
    }
    case Id::Library:
        // A grid of photos.
        for (const QPointF &at : {QPointF(3.5, 3.5), QPointF(13, 3.5), QPointF(3.5, 13), QPointF(13, 13)})
            p.drawRoundedRect(QRectF(at, QSizeF(7.5, 7.5)), 1.6, 1.6);
        break;
    case Id::Review: {
        // A magnifier over a question.
        p.drawEllipse(QPointF(10.5, 10.5), 6.5, 6.5);
        p.drawLine(QPointF(15.3, 15.3), QPointF(20.5, 20.5));
        QPainterPath q;
        q.moveTo(8.4, 8.9);
        q.cubicTo(8.4, 6.6, 12.6, 6.4, 12.6, 8.9);
        q.cubicTo(12.6, 10.4, 10.5, 10.6, 10.5, 12.2);
        p.drawPath(q);
        p.save();
        p.setBrush(p.pen().color());
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(10.5, 14.4), 0.95, 0.95);
        p.restore();
        break;
    }
    case Id::Inat: {
        // A leaf and its midrib.
        QPainterPath leaf;
        leaf.moveTo(4.5, 19.5);
        leaf.cubicTo(4.5, 9.5, 10.5, 4.0, 20.0, 4.0);
        leaf.cubicTo(20.0, 13.5, 14.5, 19.5, 4.5, 19.5);
        p.drawPath(leaf);
        p.drawLine(QPointF(4.5, 19.5), QPointF(14.5, 9.5));
        break;
    }
    case Id::Organise: {
        // A memory card, an arrow out of it.
        QPainterPath card;
        card.moveTo(6, 3);
        card.lineTo(15, 3);
        card.lineTo(19, 7);
        card.lineTo(19, 21);
        card.lineTo(6, 21);
        card.closeSubpath();
        p.drawPath(card);
        p.drawLine(QPointF(9.5, 3), QPointF(9.5, 6.5));
        p.drawLine(QPointF(12.5, 3), QPointF(12.5, 6.5));
        p.drawLine(QPointF(12.5, 10), QPointF(12.5, 17.5));
        p.drawLine(QPointF(9.4, 14.4), QPointF(12.5, 17.5));
        p.drawLine(QPointF(15.6, 14.4), QPointF(12.5, 17.5));
        break;
    }
    case Id::Plan: {
        // A folded map, a flag on it.
        const QPolygonF map({QPointF(3, 6), QPointF(9, 4), QPointF(15, 6), QPointF(21, 4), QPointF(21, 18),
                             QPointF(15, 20), QPointF(9, 18), QPointF(3, 20)});
        p.drawPolygon(map);
        p.drawLine(QPointF(9, 4), QPointF(9, 18));
        p.drawLine(QPointF(15, 6), QPointF(15, 20));
        p.drawLine(QPointF(12, 16), QPointF(12, 8.5));
        p.drawPolyline(QPolygonF({QPointF(12, 8.5), QPointF(17.5, 10), QPointF(12, 11.5)}));
        break;
    }
    case Id::Stats: {
        // Three columns on a line.
        p.drawLine(QPointF(3, 20.5), QPointF(21, 20.5));
        p.drawRoundedRect(QRectF(4.5, 12.5, 4, 8), 1, 1);
        p.drawRoundedRect(QRectF(10, 4, 4, 16.5), 1, 1);
        p.drawRoundedRect(QRectF(15.5, 8.5, 4, 12), 1, 1);
        break;
    }
    case Id::Guide: {
        // A signpost.
        p.drawLine(QPointF(12, 3), QPointF(12, 21));
        p.drawLine(QPointF(8.5, 21), QPointF(15.5, 21));
        const QPolygonF right({QPointF(12, 5), QPointF(18, 5), QPointF(20.5, 7.5), QPointF(18, 10), QPointF(12, 10)});
        const QPolygonF left({QPointF(12, 12), QPointF(6, 12), QPointF(3.5, 14.5), QPointF(6, 17), QPointF(12, 17)});
        p.drawPolygon(right);
        p.drawPolygon(left);
        break;
    }
    case Id::Catalogue:
    case Id::Server: {
        // A database; a server's has a network node beside it.
        const bool server = id == Id::Server;
        const double l = server ? 3.0 : 5.0, w = server ? 12.5 : 14.0;
        p.drawEllipse(QRectF(l, 3, w, 5));
        p.drawLine(QPointF(l, 5.5), QPointF(l, 18.5));
        p.drawLine(QPointF(l + w, 5.5), QPointF(l + w, 18.5));
        p.drawArc(QRectF(l, 9, w, 5), 180 * 16, 180 * 16);
        p.drawArc(QRectF(l, 16, w, 5), 180 * 16, 180 * 16);
        if (server) {
            p.drawLine(QPointF(l + w, 15.5), QPointF(18.2, 15.5));
            p.drawEllipse(QPointF(20.0, 15.5), 1.9, 1.9);
            p.drawLine(QPointF(20.0, 17.4), QPointF(20.0, 21));
        }
        break;
    }
    case Id::Star: {
        QPolygonF star;
        for (int i = 0; i < 10; ++i) {
            const double r = i % 2 == 0 ? 9.2 : 3.9;
            const double a = -M_PI / 2 + i * M_PI / 5;
            star << QPointF(12 + r * std::cos(a), 12.8 + r * std::sin(a));
        }
        p.drawPolygon(star);
        break;
    }
    case Id::Pin:
    case Id::PinAdd: {
        QPainterPath pin;
        pin.moveTo(12, 21.5);
        pin.cubicTo(7.5, 16, 5, 12.5, 5, 9.5);
        pin.cubicTo(5, 5.4, 8.2, 2.5, 12, 2.5);
        pin.cubicTo(15.8, 2.5, 19, 5.4, 19, 9.5);
        pin.cubicTo(19, 12.5, 16.5, 16, 12, 21.5);
        p.drawPath(pin);
        if (id == Id::Pin) {
            p.drawEllipse(QPointF(12, 9.5), 2.6, 2.6);
        } else {
            p.drawLine(QPointF(12, 6.4), QPointF(12, 12.6));
            p.drawLine(QPointF(8.9, 9.5), QPointF(15.1, 9.5));
        }
        break;
    }
    case Id::Reject:
        p.drawEllipse(QPointF(12, 12), 8.5, 8.5);
        p.drawLine(QPointF(8.6, 8.6), QPointF(15.4, 15.4));
        p.drawLine(QPointF(15.4, 8.6), QPointF(8.6, 15.4));
        break;
    case Id::Name: {
        // A pencil.
        QPainterPath pencil;
        pencil.moveTo(4, 20);
        pencil.lineTo(5.2, 15.4);
        pencil.lineTo(15.8, 4.8);
        pencil.lineTo(19.2, 8.2);
        pencil.lineTo(8.6, 18.8);
        pencil.closeSubpath();
        p.drawPath(pencil);
        p.drawLine(QPointF(13.6, 7.0), QPointF(17.0, 10.4));
        break;
    }
    case Id::Identify: {
        // A viewfinder round a spot.
        const double e = 3.5, s = 5.0, f = 20.5;
        p.drawLine(QPointF(e, e + s), QPointF(e, e));
        p.drawLine(QPointF(e, e), QPointF(e + s, e));
        p.drawLine(QPointF(f - s, e), QPointF(f, e));
        p.drawLine(QPointF(f, e), QPointF(f, e + s));
        p.drawLine(QPointF(f, f - s), QPointF(f, f));
        p.drawLine(QPointF(f, f), QPointF(f - s, f));
        p.drawLine(QPointF(e + s, f), QPointF(e, f));
        p.drawLine(QPointF(e, f), QPointF(e, f - s));
        p.drawEllipse(QPointF(12, 12), 3.6, 3.6);
        break;
    }
    case Id::Folder: {
        QPainterPath folder;
        folder.moveTo(3, 6);
        folder.lineTo(9.5, 6);
        folder.lineTo(11.5, 8.5);
        folder.lineTo(21, 8.5);
        folder.lineTo(21, 19);
        folder.lineTo(3, 19);
        folder.closeSubpath();
        p.drawPath(folder);
        break;
    }
    case Id::Copy:
        p.drawRoundedRect(QRectF(8.5, 8.5, 12, 12), 1.8, 1.8);
        p.drawLine(QPointF(15.5, 5.5), QPointF(15.5, 4.5));
        p.drawLine(QPointF(15.5, 4.5), QPointF(3.5, 4.5));
        p.drawLine(QPointF(3.5, 4.5), QPointF(3.5, 15.5));
        p.drawLine(QPointF(3.5, 15.5), QPointF(5.5, 15.5));
        break;
    case Id::Panel:
        p.drawRoundedRect(QRectF(3, 4.5, 18, 15), 1.8, 1.8);
        p.drawLine(QPointF(14.5, 4.5), QPointF(14.5, 19.5));
        p.drawLine(QPointF(16.8, 8.5), QPointF(18.8, 8.5));
        p.drawLine(QPointF(16.8, 11.5), QPointF(18.8, 11.5));
        break;
    case Id::Filmstrip:
        p.drawRoundedRect(QRectF(2.5, 6, 19, 12), 1.5, 1.5);
        p.drawLine(QPointF(8.8, 6), QPointF(8.8, 18));
        p.drawLine(QPointF(15.2, 6), QPointF(15.2, 18));
        for (double x : {4.6, 11.0, 17.4}) {
            p.drawPoint(QPointF(x + 1, 8.2));
            p.drawPoint(QPointF(x + 1, 15.8));
        }
        break;
    case Id::FullScreen:
        p.drawLine(QPointF(4, 9), QPointF(4, 4));
        p.drawLine(QPointF(4, 4), QPointF(9, 4));
        p.drawLine(QPointF(15, 4), QPointF(20, 4));
        p.drawLine(QPointF(20, 4), QPointF(20, 9));
        p.drawLine(QPointF(20, 15), QPointF(20, 20));
        p.drawLine(QPointF(20, 20), QPointF(15, 20));
        p.drawLine(QPointF(9, 20), QPointF(4, 20));
        p.drawLine(QPointF(4, 20), QPointF(4, 15));
        break;
    case Id::Close:
        p.drawLine(QPointF(6, 6), QPointF(18, 18));
        p.drawLine(QPointF(18, 6), QPointF(6, 18));
        break;
    case Id::Previous:
        p.drawLine(QPointF(15, 4.5), QPointF(7.5, 12));
        p.drawLine(QPointF(7.5, 12), QPointF(15, 19.5));
        break;
    case Id::Next:
        p.drawLine(QPointF(9, 4.5), QPointF(16.5, 12));
        p.drawLine(QPointF(16.5, 12), QPointF(9, 19.5));
        break;
    }
}

class GlyphEngine : public QIconEngine
{
public:
    GlyphEngine(Id id, Ink ink) : m_id(id), m_inkStyle(ink) {}

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override
    {
        const ThemeColors &c = ThemeManager::instance().colors();
        const bool viewer = m_inkStyle == Ink::Viewer;
        // On the viewer's bars the labels beside them are full strength, so
        // the icons are too; elsewhere they're muted until active.
        QColor ink = viewer ? c.viewerChromeText : c.textMuted;
        if (state == QIcon::On)
            ink = c.accent;
        else if (mode == QIcon::Active || mode == QIcon::Selected)
            ink = viewer ? c.viewerText : c.textPrimary;
        // A best shot's star is gold, and filled.
        const bool goldStar = m_id == Id::Star && state == QIcon::On;
        if (goldStar)
            ink = QColor(0xE8, 0xB5, 0x2C);
        if (mode == QIcon::Disabled)
            ink.setAlphaF(0.45f);

        const double side = std::min(rect.width(), rect.height());
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->translate(rect.x() + (rect.width() - side) / 2.0, rect.y() + (rect.height() - side) / 2.0);
        painter->scale(side / 24.0, side / 24.0);
        // Thin but never under about a device pixel.
        QPen pen(ink, std::max(1.75, 24.0 / side));
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);
        painter->setPen(pen);
        painter->setBrush(goldStar ? QBrush(ink) : QBrush(Qt::NoBrush));
        drawGlyph(*painter, m_id);
        painter->restore();
    }

    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        QPixmap pm(size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        paint(&p, QRect(QPoint(0, 0), size), mode, state);
        return pm;
    }

    QIconEngine *clone() const override { return new GlyphEngine(m_id, m_inkStyle); }
    QString key() const override { return QStringLiteral("photolife-glyph"); }

private:
    Id m_id;
    Ink m_inkStyle;
};

} // namespace

QIcon icon(Id id, Ink ink)
{
    return QIcon(new GlyphEngine(id, ink));
}

} // namespace pl::icons
