#pragma once

#include "taxonomy/TaxonomyTypes.h"
#include "ui/KeysDialog.h"

#include <QDate>
#include <QDialog>
#include <QImage>
#include <QRectF>
#include <QVector>

#include <QHash>

#include <memory>
#include <optional>

class QLabel;
class QPushButton;
class QRubberBand;
class QScrollArea;
class QToolButton;
class QFrame;
class QTimer;

namespace pl {

class IdentifyPanel;
class ImageCanvas;
class PhotoPanel;
class Settings;
class ViewerFilmstrip;
class ViewerNavigator;

namespace scan {
struct ExifData;
}
namespace thumb {
class ThumbnailCache;
}

// Full-image viewer with prev/next navigation over a fixed set of images.
// Fits each image to the window; arrow keys / Page keys navigate, Esc closes.
// Zoom: A (or a double-click) toggles fit / actual pixels (1:1, one image
// pixel per screen pixel) at the spot under the pointer; the wheel zooms
// around the pointer, + / - step, 0 or F fits. Zoomed in, drag with the hand
// to pan. F11 toggles full screen. Stepping to another photo keeps the zoom and spot, for comparing a
// burst's sharpness. Where the owner allows it (Organise), R rejects the
// photo -- or takes it back -- and a rejected one moves on to the next, and
// N asks the owner to name it (nameRequested()).
// Given an IdentifyPanel (setIdentifyPanel()), I asks iNaturalist what the
// photo shows -- or, after a Shift+drag round something small, just that
// part -- and the suggestions show at the right; one picked comes back
// through taxonChosen() for the owner to act on.
//
// The frame: the photo on a dark canvas between two slim bars -- the title,
// "3 of 12", marks and the zoom above; the actions below -- with the photo's
// details in a panel at the right (P; Identify's suggestions open there
// too), a strip of thumbnails along the bottom (T), and a small navigator in
// a corner while zoomed in. An action shows only where it applies: its flag
// is set on the item, or its signal is connected.
class ImageViewer : public QDialog
{
    Q_OBJECT

public:
    struct Item
    {
        QString path;
        QString title;     // short, single line — for the window title bar
        QString caption;   // may be multi-line — shown in the caption label
        qint64 captureId = 0;
        bool canBestShot = false;   // has an identified species, so it can be starred
        bool bestShot = false;      // currently starred as a best shot
        bool hasGps = false;
        double latitude = 0.0;      // valid only when hasGps is true
        double longitude = 0.0;
        bool canReject = false;     // R marks it as a reject (Organise)
        bool rejected = false;
        bool canName = false;       // N names it (Organise)
        bool canIdentify = false;   // I identifies it (with an IdentifyPanel set)
        QDate taken;                // when it was taken, if known -- for identifying
        // For the panel (all optional).
        QString hash;               // content hash, for the filmstrip's thumbnail
        QString species;            // its name, if it has one
        QString commonName;
        bool onInat = false;        // on iNaturalist already
        QString folder;             // shown as its folder; else the file's own
        bool showFile = true;       // false: a downloaded copy (a reference photo), not your file
        QString credit;             // whose photo it is, and its licence
    };

    explicit ImageViewer(QWidget *parent = nullptr);

    // The viewer's keys, for the Keys window (kept beside keyPressEvent).
    static QList<KeyHint> keys();

    // Where every viewer keeps its window, strip and panel settings, and
    // where it gets thumbnails from (set once, at start-up). Without
    // settings nothing is remembered; without thumbnails there's no strip.
    static void setShared(Settings *settings, thumb::ThumbnailCache *thumbnails);
    static Settings *sharedSettings();
    void setThumbnails(thumb::ThumbnailCache *thumbnails);

    // The details panel at the right (P), shown in the photo grids too.
    void setPanelShown(bool shown);
    bool panelShown() const { return m_panelShown; }
    bool filmstripShown() const;
    int currentIndex() const { return m_index; }
    // For tests: the zoom ("Fit", "100%"), and whether the navigator is up.
    QString zoomText() const;
    bool navigatorShown() const;
    PhotoPanel *panel() const { return m_panel; }

    void setItems(const QVector<Item> &items, int startIndex);
    Item item(int index) const { return m_items.value(index); }

    // Updates the cached best-shot state of every item with this capture id and,
    // if one is showing, its button. Called back by the owner after it has
    // written the change in response to bestShotToggleRequested().
    void markBestShot(qint64 captureId, bool on);
    // Replaces one item's details (its caption, reject mark) after the owner
    // has acted on rejectToggleRequested(); the photo itself isn't reloaded.
    void updateItem(int index, const Item &item);
    // The panel I fills; the viewer lays it out at its right, hidden until used.
    void setIdentifyPanel(IdentifyPanel *panel);
    // The part of the photo selected with Shift+drag, in 0..1 of the picture.
    std::optional<QRectF> selection() const { return m_selection; }

signals:
    void bestShotToggleRequested(qint64 captureId, bool nominate);
    void rejectToggleRequested(int index, bool reject);
    // N (or the Name button) on the photo at `index`.
    void nameRequested(int index);
    // A suggestion was picked for the photo at `index`.
    void taxonChosen(int index, const pl::taxonomy::Taxon &taxon);
    // P, or the panel button: the owner may want its own panels to follow.
    void panelShownChanged(bool shown);
    // Set Location... (or L) on a photo with no location. Offered only when
    // connected.
    void setLocationRequested(int index);
    // Show in Library on a catalogued photo. Offered only when connected.
    void showInLibraryRequested(qint64 captureId);

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void step(int delta);
    void showCurrent();
    void rescale();
    // Zooms to `scale` (device pixels per image pixel; <= 0: fit) keeping the
    // image point under `anchor` (viewport coordinates) where it is.
    void zoomTo(double scale, QPoint anchor);
    void zoomBy(double factor, QPoint anchor);
    double fitScale() const;
    QPoint viewportCenter() const;
    void updateCounter();
    void updateBestShotButton();
    void updateMapButton();
    void updateActions();
    void updateMarks();
    void updatePanel();
    void updateSide();
    void updateNavigator();
    void placeOverlays();
    void showEdges();
    void setFilmstripShown(bool shown);
    void updateFilmstripVisibility();
    void closeIdentify();
    void openMap();
    void requestLocation();
    void copyImage();
    bool offersLocation() const;
    bool offersLibrary() const;
    void loadExif(const QString &path);
    // The photo background and message colour, from the theme.
    void applyTone();
    void updateRejectButton();
    void updateNameButton();
    void updateIdentifyButton();
    void toggleReject();
    void identify();
    void clearSelection();
    // A viewport rectangle as a part of the picture (0..1), clipped to it.
    QRectF toPicture(const QRect &viewportRect) const;

    QScrollArea *m_scroll;
    ImageCanvas *m_image;
    QLabel *m_title;
    QLabel *m_counter;
    QLabel *m_bestMark;
    QLabel *m_rejectMark;
    QLabel *m_inatMark;
    QToolButton *m_zoom;
    QToolButton *m_panelButton;
    QToolButton *m_filmstripButton;
    QToolButton *m_bestShot;
    QToolButton *m_viewOnMap;
    QToolButton *m_setLocation;
    QToolButton *m_reject;
    QToolButton *m_name;
    QToolButton *m_identifyButton;
    QToolButton *m_openFolder;
    QToolButton *m_showInLibrary;
    QToolButton *m_copy;
    QToolButton *m_prevEdge;
    QToolButton *m_nextEdge;
    QTimer *m_edgeTimer;
    QWidget *m_side;
    PhotoPanel *m_panel;
    QWidget *m_identifyHeader;
    QLabel *m_identifyTitle;
    ViewerFilmstrip *m_filmstrip;
    ViewerNavigator *m_navigator;
    thumb::ThumbnailCache *m_thumbnails = nullptr;
    bool m_panelShown = true;
    bool m_restored = false;
    QRect m_windowed;   // the window before full screen (toggleViewerFullScreen)
    QHash<QString, std::shared_ptr<scan::ExifData>> m_exif;   // by path

    QVector<Item> m_items;
    int m_index = 0;
    QImage m_current;
    bool m_fit = true;
    double m_scale = 1.0;        // device pixels per image pixel, when not fitting
    QPointF m_spot{0.5, 0.5};    // the viewed spot, as a fraction of the image (kept across photos)
    bool m_panning = false;
    QPoint m_panFrom;

    IdentifyPanel *m_identify = nullptr;
    QRubberBand *m_band = nullptr;
    bool m_selecting = false;
    QPoint m_selectFrom;
    std::optional<QRectF> m_selection;
};

} // namespace pl
