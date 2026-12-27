#include "ui/Icons.h"

#include "ui/ThemeManager.h"

#include <QFont>
#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>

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
    }
}

class GlyphEngine : public QIconEngine
{
public:
    explicit GlyphEngine(Id id) : m_id(id) {}

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override
    {
        const ThemeColors &c = ThemeManager::instance().colors();
        QColor ink = c.textMuted;
        if (state == QIcon::On)
            ink = c.accent;
        else if (mode == QIcon::Active || mode == QIcon::Selected)
            ink = c.textPrimary;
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
        painter->setBrush(Qt::NoBrush);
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

    QIconEngine *clone() const override { return new GlyphEngine(m_id); }
    QString key() const override { return QStringLiteral("photolife-glyph"); }

private:
    Id m_id;
};

} // namespace

QIcon icon(Id id)
{
    return QIcon(new GlyphEngine(id));
}

} // namespace pl::icons
