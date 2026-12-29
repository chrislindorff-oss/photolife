#pragma once

#include "geo/GeoBox.h"
#include "geo/GeoShape.h"
#include "geo/PinClusterer.h"
#include "ui/KeysDialog.h"

#include <QList>
#include <QModelIndex>
#include <QPainterPath>
#include <QPointF>
#include <QPolygonF>
#include <QWidget>

#include <functional>
#include <optional>

class QFrame;
class QMenu;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QPainter;
class QPushButton;
class QToolButton;

namespace pl::model {
class CaptureListModel;
}
namespace pl::net {
class TileCache;
}

namespace pl {

class MapLayerSwitch;
class TabHeader;

// A slippy map (drag-to-pan, wheel-to-zoom) over a street map or aerial photos, showing
// one clustered pin per geotagged-photo location currently in `model`. This
// is purely another view of the rows CaptureListModel already exposes — no
// separate query, no separate scope — so it rebuilds its pins whenever the
// model resets (i.e. whenever whatever scopes it, such as the tree
// selection, changes).
class MapView : public QWidget
{
    Q_OBJECT

public:
    MapView(model::CaptureListModel &model, net::TileCache &streetTiles, net::TileCache &satelliteTiles,
            QWidget *parent = nullptr);

    // The active reference tree's locality: its extent and, once fetched,
    // its outline -- nullopt for either the tree's Place doesn't have. The
    // outline is drawn (see setShowLocality()) and, when known, is what
    // the Tree locality chip tests pins against; the
    // box stands in without it. Enables/disables that button accordingly,
    // un-toggling it if it was on and the locality just disappeared.
    void setActiveLocality(std::optional<geo::GeoBox> box, std::optional<geo::GeoShape> shape);
    // A tree with several regions: an outline each (a pin is in the locality
    // when it's in any of them), `box` around them all.
    void setActiveLocality(std::optional<geo::GeoBox> box, const QList<geo::GeoShape> &shapes);

    // Whether the locality's outline is drawn (View > Show Tree Locality on Map).
    void setShowLocality(bool show);

    // A GPS track drawn over the map (GPS Track… on the map): its segments as
    // lines, x = longitude, y = latitude. Empty: none.
    void setTrack(const QList<QPolygonF> &segments, const QString &name);
    bool hasTrack() const { return !m_track.isEmpty(); }
    // Centres and zooms so the box (decimal degrees) is in view.
    // `maxZoom`: how close it may come (a short walk wants closer than pins do).
    void fitTo(double minLon, double minLat, double maxLon, double maxLat, int maxZoom = 17);

    // The area chosen by Shift-dragging (or a saved place): drawn as a box.
    // setArea() doesn't emit areaChosen()/areaCleared().
    std::optional<geo::GeoBox> area() const { return m_area; }
    void setArea(std::optional<geo::GeoBox> area);
    // Fills the Places button's menu each time it opens (saved places, Save
    // Area as Place…); the window owns the saved places.
    void setPlacesMenu(std::function<void(QMenu *)> fill) { m_fillPlaces = std::move(fill); }

    // The tab's header (the count, Tree locality, Fit to Photos, GPS
    // Track…, Places): the window lays it out above the map.
    TabHeader *header() const { return m_header; }
    // Zooms to show every pin (Fit to Photos, F).
    void fitToPhotos();
    static KeySection keySection();

    // Aerial photos rather than the street map.
    bool satellite() const { return m_satellite; }
    void setSatellite(bool satellite);   // doesn't emit satelliteChanged()

signals:
    // The user picked one specific photo, identified by its row in `model`.
    void captureActivated(const QModelIndex &index);
    // The user switched between the street map and aerial photos.
    void satelliteChanged(bool satellite);
    // Shift-drag drew an area (decimal degrees); Esc cleared it.
    void areaChosen(double swLat, double swLng, double neLat, double neLng);
    void areaCleared();

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    void rebuildPins();
    void recluster();
    void fitToPins();
    void chooseTrack();
    void paintTrack(QPainter &painter);
    void layoutOverlays();
    QPointF centerWorldPixel() const;
    QPointF lonLatToScreen(double lon, double lat) const;
    QPointF screenToLonLat(QPointF screen) const;
    const geo::Cluster *clusterAt(QPoint pos) const;
    void activateCluster(const geo::Cluster &cluster, QPoint screenPos);

    // A multi-photo pin's panel: first the pin's taxa (with photo counts),
    // then -- after a taxon is picked -- that taxon's photos. "All taxa"
    // steps back; the close button, Esc, or a click on the map dismisses it.
    void showPanelTaxa();
    void showPanelPhotos(qint64 taxonKey);
    void onPanelItemActivated(QListWidgetItem *item);
    void placePanel();
    void setPanelTitle(const QString &text);
    void closePanel();
    bool inLocality(double lon, double lat) const;
    void paintLocality(QPainter &painter, QPointF origin);

    net::TileCache &tiles() const { return m_satellite ? m_satelliteTiles : m_streetTiles; }

    model::CaptureListModel &m_model;
    net::TileCache &m_streetTiles;
    net::TileCache &m_satelliteTiles;
    bool m_satellite = false;

    QList<geo::Pin> m_pins;
    QList<geo::Cluster> m_clusters;
    std::optional<geo::GeoBox> m_locality;
    QList<geo::GeoShape> m_localityShapes;   // one per region
    bool m_showLocality = true;
    QList<QPainterPath> m_localityPaths;   // the outlines in world pixels at m_localityPathZoom
    int m_localityPathZoom = -1;       // -1: not built for the current shape

    double m_centerLon = 0.0;
    double m_centerLat = 20.0;
    int m_zoom = 2;

    bool m_dragging = false;
    QPoint m_dragLastPos;
    bool m_selecting = false;          // Shift-dragging out an area
    QPoint m_selectFrom;
    QPoint m_selectTo;
    std::optional<geo::GeoBox> m_area;
    TabHeader *m_header = nullptr;
    QToolButton *m_placesButton = nullptr;
    std::function<void(QMenu *)> m_fillPlaces;

    QToolButton *m_fitButton = nullptr;
    QToolButton *m_localityButton = nullptr;
    QToolButton *m_trackButton = nullptr;
    QList<QPolygonF> m_track;     // x = longitude, y = latitude
    QString m_trackName;
    QLabel *m_attribution;
    MapLayerSwitch *m_layers;
    QLabel *m_emptyOverlay;

    QFrame *m_panel;
    QToolButton *m_panelBack;
    QLabel *m_panelTitle;
    QString m_panelTitleText;          // in full; the label shows it elided
    QListWidget *m_panelList;
    QList<int> m_panelRows;            // the clicked pin's model rows
    std::optional<qint64> m_panelTaxon;   // the taxon being shown; nullopt: the taxa list
    QPoint m_panelAnchor;              // where the pin was clicked

    static constexpr int kMinZoom = 2;
    static constexpr int kMaxZoom = 18;
    static constexpr int kMaxFitZoom = 15;   // don't zoom in past this just to "fit" a single site
    static constexpr double kClusterPixelRadius = 40.0;
    static constexpr double kClusterHitRadius = 16.0;
};

} // namespace pl
