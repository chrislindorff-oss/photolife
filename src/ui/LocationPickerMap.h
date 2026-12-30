#pragma once

#include <QDateTime>
#include <QList>
#include <QPointF>
#include <QString>
#include <QWidget>

#include "ui/MapOverlay.h"

#include <optional>

class QLabel;
class QToolButton;

namespace pl::net {
class TileCache;
}

namespace pl {

class MapLayerSwitch;

// The map in Set Location on Map: a street map or aerial photos to drag and
// zoom, with a pin the user places by clicking (or drags to move), and dots
// for photos that already have a location -- those being set, and others
// nearby in time as clues. Double-clicking a dot puts the pin there.
class LocationPickerMap : public QWidget
{
    Q_OBJECT

public:
    struct Dot
    {
        double latitude = 0;
        double longitude = 0;
        QString label;          // its tooltip
        bool selected = false;  // one of the photos being set (else a clue)
        bool ring = false;      // where a photo's time falls on the GPS track
    };
    // A point of a GPS track drawn on the map; `time` (as the camera's clock
    // would have read it) is shown when the pointer is on it.
    struct TrackVertex
    {
        double latitude = 0;
        double longitude = 0;
        QDateTime time;
    };

    LocationPickerMap(net::TileCache &streetTiles, net::TileCache &satelliteTiles,
                      QWidget *parent = nullptr);

    void setDots(const QList<Dot> &dots);
    const QList<Dot> &dots() const { return m_dots; }
    // A GPS track, drawn as a line under the dots: one list per segment.
    void setTrack(const QList<QList<TrackVertex>> &segments);
    // Centres and zooms so the box (decimal degrees) is all in view.
    void fitTo(double south, double west, double north, double east);
    // A circle around a point, `radiusKm` across the ground (the Trip
    // Planner's search area); a radius of 0 clears it.
    void setCircle(double latitude, double longitude, double radiusKm);
    bool hasCircle() const { return m_circleKm > 0; }
    // A trip's hotspots, drawn over the circle (numbered).
    void setOverlays(const QList<MapOverlay> &overlays);
    const QList<MapOverlay> &overlays() const { return m_overlays; }
    void setPin(double latitude, double longitude);
    void clearPin();
    bool hasPin() const { return m_pin.has_value(); }
    double pinLatitude() const { return m_pin ? m_pin->y() : 0; }
    double pinLongitude() const { return m_pin ? m_pin->x() : 0; }
    void centreOn(double latitude, double longitude, int zoom = -1);
    double centreLatitude() const { return m_centerLat; }
    double centreLongitude() const { return m_centerLon; }
    int zoom() const { return m_zoom; }
    bool satellite() const { return m_satellite; }
    void setSatellite(bool satellite);   // doesn't emit satelliteChanged()

    static constexpr int kMinZoom = 2;
    static constexpr int kMaxZoom = 19;

signals:
    // The user placed or moved the pin.
    void pinMoved(double latitude, double longitude);
    // The user switched between the street map and aerial photos.
    void satelliteChanged(bool satellite);

protected:
    bool event(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    QPointF origin() const;   // the view's top-left, in world pixels
    QPointF toScreen(double lon, double lat) const;
    QPointF toLonLat(QPointF screen) const;   // x = longitude, y = latitude
    const Dot *dotAt(QPoint pos) const;
    const TrackVertex *trackVertexAt(QPoint pos) const;
    void zoomAround(int zoom, QPointF screen);
    void placeOverlays();

    net::TileCache &tiles() const { return m_satellite ? m_satelliteTiles : m_streetTiles; }

    net::TileCache &m_streetTiles;
    net::TileCache &m_satelliteTiles;
    bool m_satellite = false;
    QList<Dot> m_dots;
    QList<QList<TrackVertex>> m_track;
    std::optional<QPointF> m_pin;   // x = longitude, y = latitude
    double m_circleLat = 0;
    double m_circleLon = 0;
    double m_circleKm = 0;
    QList<MapOverlay> m_overlays;
    double m_centerLon = 134.0;     // Australia, until told otherwise
    double m_centerLat = -26.0;
    int m_zoom = 4;

    enum Drag { None, Pending, Panning, MovingPin };
    Drag m_drag = None;
    QPoint m_pressPos;
    QPoint m_lastPos;
    QPointF m_grabOffset;   // from the pointer to the pin's point, while dragging it

    QToolButton *m_zoomIn = nullptr;
    QToolButton *m_zoomOut = nullptr;
    QLabel *m_attribution = nullptr;
    MapLayerSwitch *m_layers = nullptr;
};

} // namespace pl
