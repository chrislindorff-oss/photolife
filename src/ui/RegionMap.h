#pragma once

#include "geo/GeoBox.h"
#include "geo/GeoShape.h"

#include <QList>
#include <QPainterPath>
#include <QPointF>
#include <QWidget>

#include <optional>

class QLabel;

namespace pl::net {
class TileCache;
}

namespace pl {

// A small map that shows where regions are: their outlines on the street
// map, zoomed to fit them all -- New Reference Tree's map beside the regions
// picked, and the one under the cursor in the suggestions, dashed. A region
// whose outline isn't known yet is drawn as its bounding box.
class RegionMap : public QWidget
{
    Q_OBJECT

public:
    struct Region
    {
        qint64 id = 0;
        std::optional<geo::GeoShape> shape;
        std::optional<geo::GeoBox> box;
    };

    // `tiles` may be null (no map under the outlines: tests).
    explicit RegionMap(net::TileCache *tiles, QWidget *parent = nullptr);

    void setRegions(const QList<Region> &regions);
    // The suggestion under the cursor, dashed; nullopt for none.
    void setPreview(const std::optional<Region> &preview);

    QList<Region> regions() const { return m_regions; }
    std::optional<Region> preview() const { return m_preview; }
    bool isEmpty() const { return m_regions.isEmpty() && !m_preview; }
    int zoom() const { return m_zoom; }

    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void fit();
    QPainterPath pathFor(const Region &region) const;   // world pixels at m_zoom

    net::TileCache *m_tiles = nullptr;
    QList<Region> m_regions;
    std::optional<Region> m_preview;
    int m_zoom = 1;
    QPointF m_origin;   // world pixel of the top-left corner
    QLabel *m_attribution = nullptr;
};

} // namespace pl
