#include "ui/RegionMap.h"

#include "geo/WebMercator.h"
#include "net/TileCache.h"
#include "ui/MapTiles.h"
#include "ui/Theme.h"
#include "ui/ThemeManager.h"

#include <QLabel>
#include <QPainter>
#include <QResizeEvent>

#include <algorithm>
#include <cmath>
#include <limits>

namespace pl {
namespace {

constexpr int kMinZoom = 1;
constexpr int kMaxZoom = 12;   // a small park still shows its surroundings
constexpr int kMargin = 14;

// The extent of a region, in degrees: its outline's, else its box.
std::optional<geo::GeoBox> extentOf(const RegionMap::Region &r)
{
    if (r.shape && !r.shape->rings.isEmpty()) {
        geo::GeoBox b{std::numeric_limits<double>::max(), std::numeric_limits<double>::max(),
                      std::numeric_limits<double>::lowest(), std::numeric_limits<double>::lowest()};
        bool any = false;
        for (const QList<QPointF> &ring : r.shape->rings)
            for (const QPointF &p : ring) {
                b.swLng = std::min(b.swLng, p.x());
                b.neLng = std::max(b.neLng, p.x());
                b.swLat = std::min(b.swLat, p.y());
                b.neLat = std::max(b.neLat, p.y());
                any = true;
            }
        if (any)
            return b;
    }
    return r.box;
}

} // namespace

RegionMap::RegionMap(net::TileCache *tiles, QWidget *parent) : QWidget(parent), m_tiles(tiles)
{
    setObjectName(QStringLiteral("regionMap"));
    setMinimumHeight(160);
    if (m_tiles)
        connect(m_tiles, &net::TileCache::ready, this, [this](int, int, int) { update(); });

    // The map's credit, which OpenStreetMap asks for.
    m_attribution = new QLabel(this);
    m_attribution->setObjectName(QStringLiteral("regionMapCredit"));
    m_attribution->setTextFormat(Qt::RichText);
    m_attribution->setText(mapAttribution(false));
    m_attribution->setOpenExternalLinks(true);
    m_attribution->setVisible(m_tiles != nullptr);
    followTheme(m_attribution, [label = m_attribution] {
        const QColor panel = currentThemeColors().panel;
        label->setStyleSheet(QStringLiteral("background-color: rgba(%1,%2,%3,200); padding: 1px 4px; font-size: 8pt;")
                                 .arg(panel.red())
                                 .arg(panel.green())
                                 .arg(panel.blue()));
    });
}

QSize RegionMap::sizeHint() const
{
    return {300, 220};
}

void RegionMap::setRegions(const QList<Region> &regions)
{
    m_regions = regions;
    fit();
    update();
}

void RegionMap::setPreview(const std::optional<Region> &preview)
{
    m_preview = preview;
    fit();
    update();
}

void RegionMap::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    m_attribution->adjustSize();
    m_attribution->move(width() - m_attribution->width() - 2, height() - m_attribution->height() - 2);
    fit();
}

// Zooms to the largest level showing every region (and the preview) whole,
// centred.
void RegionMap::fit()
{
    std::optional<geo::GeoBox> all;
    QList<Region> shown = m_regions;
    if (m_preview)
        shown << *m_preview;
    for (const Region &r : std::as_const(shown)) {
        const auto e = extentOf(r);
        if (!e)
            continue;
        if (!all) {
            all = e;
            continue;
        }
        all->swLat = std::min(all->swLat, e->swLat);
        all->swLng = std::min(all->swLng, e->swLng);
        all->neLat = std::max(all->neLat, e->neLat);
        all->neLng = std::max(all->neLng, e->neLng);
    }
    if (!all) {
        // Nothing placed yet: the world.
        m_zoom = kMinZoom;
        const QPointF centre = geo::lonLatToWorldPixel(0, 20, m_zoom);
        m_origin = centre - QPointF(width() / 2.0, height() / 2.0);
        return;
    }
    const double availW = std::max(1, width() - 2 * kMargin);
    const double availH = std::max(1, height() - 2 * kMargin);
    int zoom = kMaxZoom;
    for (; zoom > kMinZoom; --zoom) {
        const QPointF a = geo::lonLatToWorldPixel(all->swLng, all->neLat, zoom);
        const QPointF b = geo::lonLatToWorldPixel(all->neLng, all->swLat, zoom);
        if (std::abs(b.x() - a.x()) <= availW && std::abs(b.y() - a.y()) <= availH)
            break;
    }
    m_zoom = zoom;
    const QPointF a = geo::lonLatToWorldPixel(all->swLng, all->neLat, zoom);
    const QPointF b = geo::lonLatToWorldPixel(all->neLng, all->swLat, zoom);
    m_origin = (a + b) / 2.0 - QPointF(width() / 2.0, height() / 2.0);
}

QPainterPath RegionMap::pathFor(const Region &region) const
{
    QPainterPath path;
    path.setFillRule(Qt::OddEvenFill);   // holes stay holes
    if (region.shape && !region.shape->rings.isEmpty()) {
        for (const QList<QPointF> &ring : region.shape->rings) {
            QPolygonF poly;
            poly.reserve(ring.size());
            for (const QPointF &p : ring)
                poly << geo::lonLatToWorldPixel(p.x(), p.y(), m_zoom);
            path.addPolygon(poly);
            path.closeSubpath();
        }
    } else if (region.box) {
        const QPointF a = geo::lonLatToWorldPixel(region.box->swLng, region.box->neLat, m_zoom);
        const QPointF b = geo::lonLatToWorldPixel(region.box->neLng, region.box->swLat, m_zoom);
        path.addRect(QRectF(a, b).normalized());
    }
    return path;
}

void RegionMap::paintEvent(QPaintEvent *)
{
    const ThemeColors &theme = currentThemeColors();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF frame = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath clip;
    clip.addRoundedRect(frame, theme.radius, theme.radius);
    painter.save();
    painter.setClipPath(clip);
    painter.fillRect(rect(), theme.surface);
    if (m_tiles)
        drawMapTiles(painter, *m_tiles, m_origin, m_zoom, size());

    painter.translate(-m_origin);
    QColor fill = theme.accent;
    fill.setAlpha(46);
    for (const Region &r : std::as_const(m_regions)) {
        painter.setPen(QPen(theme.accent, 2.0));
        painter.setBrush(fill);
        painter.drawPath(pathFor(r));
    }
    if (m_preview) {
        QPen dashed(theme.accent, 1.6, Qt::DashLine);
        painter.setPen(dashed);
        QColor light = theme.accent;
        light.setAlpha(18);
        painter.setBrush(light);
        painter.drawPath(pathFor(*m_preview));
    }
    painter.restore();

    painter.setPen(QPen(theme.borderSubtle, 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(frame, theme.radius, theme.radius);
}

} // namespace pl
