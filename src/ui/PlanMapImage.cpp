#include "ui/PlanMapImage.h"

#include "geo/WebMercator.h"
#include "net/TileCache.h"
#include "plan/TripPlan.h"
#include "ui/MapTiles.h"

#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>

#include <cmath>

namespace pl {

PlanMapImage::PlanMapImage(net::TileCache &tiles, double latitude, double longitude, double radiusKm, QSize size,
                           QObject *parent)
    : QObject(parent), m_tiles(tiles), m_latitude(latitude), m_longitude(longitude), m_radiusKm(radiusKm),
      m_size(size)
{
    // The closest zoom with the circle in 85% of the image.
    const geo::GeoBox box = plan::boxAround(latitude, longitude, radiusKm);
    for (m_zoom = 17; m_zoom > 2; --m_zoom) {
        const QPointF a = geo::lonLatToWorldPixel(box.swLng, box.neLat, m_zoom);
        const QPointF b = geo::lonLatToWorldPixel(box.neLng, box.swLat, m_zoom);
        if (std::abs(b.x() - a.x()) <= size.width() * 0.85 && std::abs(b.y() - a.y()) <= size.height() * 0.85)
            break;
    }
    const QPointF middle = geo::lonLatToWorldPixel(longitude, latitude, m_zoom);
    m_origin = middle - QPointF(size.width() / 2.0, size.height() / 2.0);
    const int perSide = 1 << m_zoom;
    for (int ty = std::max(0, int(std::floor(m_origin.y() / geo::kTileSize)));
         ty <= std::min(perSide - 1, int(std::floor((m_origin.y() + size.height()) / geo::kTileSize))); ++ty)
        for (int tx = std::max(0, int(std::floor(m_origin.x() / geo::kTileSize)));
             tx <= std::min(perSide - 1, int(std::floor((m_origin.x() + size.width()) / geo::kTileSize))); ++tx)
            m_all << QPoint(tx, ty);
    m_wanted = QSet<QPoint>(m_all.cbegin(), m_all.cend());

    m_timeout.setSingleShot(true);
    connect(&m_timeout, &QTimer::timeout, this, [this] { finish(false); });
    // The map on screen may drop queued downloads it no longer shows
    // (TileCache::endFrame()): those still missing are asked for again.
    m_again.setInterval(1500);
    connect(&m_again, &QTimer::timeout, this, &PlanMapImage::askForTiles);
    connect(&m_tiles, &net::TileCache::ready, this, [this](int z, int x, int y) {
        if (!m_done || z != m_zoom || !m_wanted.contains(QPoint(x, y)))
            return;
        if (!m_tiles.tile(z, x, y).isNull())
            m_wanted.remove(QPoint(x, y));
        if (m_wanted.isEmpty())
            finish(true);
    });
}

void PlanMapImage::start(std::function<void(const QImage &, bool)> done, int timeoutMs)
{
    m_done = std::move(done);
    askForTiles();
    if (!m_done)
        return;   // all in already
    m_timeout.start(std::max(0, timeoutMs));
    m_again.start();
}

void PlanMapImage::finishNow()
{
    finish(m_wanted.isEmpty());
}

void PlanMapImage::askForTiles()
{
    const QSet<QPoint> wanted = m_wanted;
    for (const QPoint &t : wanted)
        if (!m_tiles.tile(m_zoom, t.x(), t.y()).isNull())
            m_wanted.remove(t);
    if (m_wanted.isEmpty())
        finish(true);
}

void PlanMapImage::finish(bool complete)
{
    auto done = std::exchange(m_done, nullptr);
    m_timeout.stop();
    m_again.stop();
    if (done)
        done(paint(), complete);
}

QImage PlanMapImage::paint() const
{
    QImage image(m_size, QImage::Format_RGB32);
    image.fill(QColor(0xdd, 0xdd, 0xd5));
    QPainter p(&image);
    for (const QPoint &t : m_all) {
        const QPixmap pm = m_tiles.tile(m_zoom, t.x(), t.y());
        if (!pm.isNull())
            p.drawPixmap(QPointF(t.x() * geo::kTileSize - m_origin.x(), t.y() * geo::kTileSize - m_origin.y()), pm);
    }
    p.setRenderHint(QPainter::Antialiasing);
    const auto at = [this](double lon, double lat) { return geo::lonLatToWorldPixel(lon, lat, m_zoom) - m_origin; };
    // The circle searched.
    const QColor green(0x2f, 0x6b, 0x4f);
    QPolygonF ring;
    const double dLat = qRadiansToDegrees(m_radiusKm / 6371.0);
    const double cosLat = std::max(0.01, std::cos(qDegreesToRadians(m_latitude)));
    for (int i = 0; i <= 72; ++i) {
        const double a = qDegreesToRadians(i * 5.0);
        ring << at(m_longitude + dLat / cosLat * std::sin(a), m_latitude + dLat * std::cos(a));
    }
    QColor fill = green;
    fill.setAlpha(35);
    p.setBrush(fill);
    p.setPen(QPen(green, 3));
    p.drawPolygon(ring);
    for (const MapOverlay &o : m_overlays)
        drawMapOverlay(p, o, [&at](double lon, double lat) { return at(lon, lat); });
    // The pin.
    const QPointF tip = at(m_longitude, m_latitude);
    QPainterPath pin;
    pin.moveTo(tip);
    pin.cubicTo(tip + QPointF(-6, -9), tip + QPointF(-11, -15), tip + QPointF(-11, -21));
    pin.cubicTo(tip + QPointF(-11, -28), tip + QPointF(-6, -33), tip + QPointF(0, -33));
    pin.cubicTo(tip + QPointF(6, -33), tip + QPointF(11, -28), tip + QPointF(11, -21));
    pin.cubicTo(tip + QPointF(11, -15), tip + QPointF(6, -9), tip);
    p.setPen(QPen(Qt::white, 2));
    p.setBrush(QColor(0xd3, 0x2f, 0x2f));
    p.drawPath(pin);
    p.setBrush(Qt::white);
    p.setPen(Qt::NoPen);
    p.drawEllipse(tip + QPointF(0, -21), 4, 4);
    // OpenStreetMap's credit, as its licence asks.
    QFont font = p.font();
    font.setPixelSize(13);
    p.setFont(font);
    const QString credit = QStringLiteral("\u00a9 OpenStreetMap contributors");
    const QFontMetrics fm(font);
    const QRect box(m_size.width() - fm.horizontalAdvance(credit) - 12, m_size.height() - fm.height() - 6,
                    fm.horizontalAdvance(credit) + 12, fm.height() + 6);
    p.fillRect(box, QColor(255, 255, 255, 210));
    p.setPen(QColor(0x33, 0x33, 0x33));
    p.drawText(box, Qt::AlignCenter, credit);
    return image;
}

} // namespace pl
