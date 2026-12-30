#pragma once

#include <QImage>
#include <QObject>
#include <QSet>
#include <QSize>
#include <QTimer>

#include "ui/MapOverlay.h"

#include <functional>

namespace pl::net {
class TileCache;
}

namespace pl {

// A street map of a plan's place for its exported checklist: the circle
// searched, a pin at its middle and OpenStreetMap's credit, drawn into an
// image `size` big. The tiles it needs are asked of the cache, and the image
// is made once they're all in -- or, after `timeoutMs` (or finishNow()), with
// those that are. One use: start() once.
class PlanMapImage : public QObject
{
    Q_OBJECT

public:
    PlanMapImage(net::TileCache &tiles, double latitude, double longitude, double radiusKm, QSize size,
                 QObject *parent = nullptr);

    // `done(image, complete)`: complete when every tile was in.
    void start(std::function<void(const QImage &, bool complete)> done, int timeoutMs = 20000);
    // Now, with the tiles there are.
    void finishNow();
    // A trip's hotspots, drawn too (before start()).
    void setOverlays(const QList<MapOverlay> &overlays) { m_overlays = overlays; }

    int zoom() const { return m_zoom; }
    int tilesWanted() const { return int(m_wanted.size()); }
    QList<QPoint> tiles() const { return m_all; }   // (x, y), at zoom()

private:
    void askForTiles();
    void finish(bool complete);
    QImage paint() const;

    net::TileCache &m_tiles;
    double m_latitude;
    double m_longitude;
    double m_radiusKm;
    QSize m_size;
    int m_zoom = 10;
    QPointF m_origin;           // the image's top-left, in world pixels
    QSet<QPoint> m_wanted;      // tiles (x, y) still to come
    QList<QPoint> m_all;
    QTimer m_timeout;
    QTimer m_again;             // asks again for those still missing
    std::function<void(const QImage &, bool)> m_done;
    QList<MapOverlay> m_overlays;
};

} // namespace pl
