#pragma once

#include "geo/GpxTrack.h"
#include "organise/CardImporter.h"
#include "organise/OrganiseSession.h"
#include "ui/ImageViewer.h"

#include <QHash>
#include <QPointer>
#include <QSet>
#include <QWidget>

#include <functional>
#include <memory>

class QLabel;
class QListView;
class QProgressBar;
class QPushButton;
class QTimer;
class QToolButton;

namespace pl {

class Application;
class CardImportJob;

namespace ui_organise {
class OrganiseModel;
class OrganiseDelegate;
}

// Sorting a day's download folder into taxon folders: the photos as a
// filmstrip (or a grid), in the order they were taken. Select a photo to
// preview it; name it, reject it, or view it full size with shortcuts or the
// context menu. Every photo up to the next named one goes with that name.
// "Organise into Folders" then moves each run into a subfolder of the download
// folder named for it (rejects into "Rejects"), keeping the file names -- and
// can be undone. Progress is kept in the folder, so a session can be resumed.
class OrganiseView : public QWidget
{
    Q_OBJECT

public:
    explicit OrganiseView(Application &app, QWidget *parent = nullptr);
    ~OrganiseView() override;

    void chooseFolder();
    void openFolder(const QString &folder);
    void commit();
    void undoLast();
    QString folder() const { return m_session.folder(); }
    // Import from Card's copying, in the background (MainWindow shows it).
    CardImportJob *cardImportJob() const { return m_cardJob; }
    // Called before Organise moves files (MainWindow: a background scan is
    // stopped first, so it doesn't catalogue them mid-move).
    void setBeforeFileChange(std::function<void()> fn) { m_beforeFileChange = std::move(fn); }
    // Basic features (false): no Identify or Identify Runs (they need an
    // iNaturalist token).
    void setAdvanced(bool advanced);

signals:
    void statusMessage(const QString &text, int timeoutMs);
    // Files were moved in `folder` (organised or undone).
    void organised(const QString &folder);
    // Add to Library Now: an imported folder, catalogued without organising.
    void addToLibraryRequested(const QString &folder);
    // An import from a card finished; `opened`: its first day folder is open
    // here (else it's waiting to be reviewed).
    void cardImportFinished(const pl::organise::CardImporter::Result &result, bool opened);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void setFilmstrip(bool on);
    // Places: each photo's town, looked up for the photos in view only.
    void setShowPlaces(bool on);
    QList<int> visibleRows() const;
    void lookUpNextPlace();
    void updateCellSize();
    void updateCounts();
    // Names the photo at `row` (and its run); `identify` starts with
    // iNaturalist's suggestions; `over` (the full-size viewer) puts the popup
    // over that window instead of beside the photo's cell. True when named.
    bool nameAt(int row, bool identify = false, QWidget *over = nullptr);
    // The viewer's captions, after a name that may have changed the run's.
    void refreshViewer(int row);
    // Identify Runs: names the unnamed runs from iNaturalist's suggestions.
    void identifyRuns();
    void toggleRejected(int row = -1);
    void toggleNamingEnd(int row);
    void toggleBest();   // the selected photos
    void setLocationOnMap();   // the selected photos
    // The folder's GPS track: GPX Track… chooses the file and the camera
    // clock's correction; Create Geotag from GPX gives the selected photos
    // the track's position at the time each was taken.
    void chooseGpxTrack();
    void loadGpxTrack();       // the session's choice, read; quiet when it can't be
    void updateGpxButton();
    void geotagFromGpx();      // the selected photos
    void geotagRows(QList<int> rows, const QString &title);
    // Import from Card…: chooses the card; the copying goes on in the background.
    void importFromCard();
    void cardImportDone(const organise::CardImporter::Result &result);
    // "Not in the library until organised", for an imported folder in the library.
    void updateAwaitingBanner();
    // Geotag on arrival: a banner offering to place the photos that have no
    // location but fall on the folder's track. Looks for a track in the
    // tracks folder (Settings) when the folder has none of its own.
    void updateArrivalBanner();
    void findTrackInTracksFolder();
    QList<int> rowsOnTrackWithoutLocation() const;
    void removeLocation();     // the selected photos' locations, taken out of their files
    // Compare: 2-4 photos side by side (the selection, or the burst of the
    // one selected).
    void compare();
    void compareRows(const QList<int> &rows);
    QList<int> compareCandidates() const;
    // Bursts: worked out again as photos load; the sharpest of each found
    // in the background.
    void updateBursts();
    void scoreSharpness();
    void rejectRestOfBurst(int row);
    // Not sure of a run's name (U), the next one (Shift+U), and a run's notes (T).
    void toggleUnsure(int row);
    void goToNextUnsure();
    void editNotes(int row);
    // How many of the photos read so far the track covers, with `offsetSeconds`.
    int photosOnTrack(const geo::GpxTrack &track, int offsetSeconds) const;
    void showFullSize(int row);
    ImageViewer::Item viewerItem(int row) const;
    void contextMenuAt(const QPoint &pos);
    void changed(int row);   // after a name/reject: repaint the run, save
    // Organising: the places the renamed photos still need, then the moves.
    QSet<QString> placesToFind(const QList<int> &rows) const;
    void findPlacesThen(const QList<int> &rows, std::function<void()> then);
    // `inPlace`: rename the named photos where they are, moving nothing.
    void executePlan(const organise::OrganisePlan &plan, bool rename, bool inPlace = false);
    void updatePreview();
    // "Photo 12 of 340" above the preview (above the grid in grid mode).
    void updatePosition();
    // A big folder comes a page at a time: the next page is read when the
    // view nears the end of those loaded; all of them before organising.
    void maybeLoadMore();
    void loadMore(bool all = false);

    Application &m_app;
    organise::OrganiseSession m_session;
    ui_organise::OrganiseModel *m_model = nullptr;
    ui_organise::OrganiseDelegate *m_delegate = nullptr;
    QListView *m_list = nullptr;
    QLabel *m_folderLabel = nullptr;
    QString m_folderText;                 // in full; the label shows it elided
    void elideFolderLabel();
    QLabel *m_counts = nullptr;
    QLabel *m_hint = nullptr;
    QProgressBar *m_scanProgress = nullptr;
    QToolButton *m_filmstripButton = nullptr;
    QToolButton *m_gridButton = nullptr;
    QToolButton *m_placesButton = nullptr;
    QToolButton *m_gpxButton = nullptr;
    QLabel *m_arrivalBanner = nullptr;
    QLabel *m_awaitingBanner = nullptr;
    CardImportJob *m_cardJob = nullptr;
    std::function<void()> m_beforeFileChange;
    QList<organise::Burst> m_bursts;
    QHash<QString, double> m_sharpness;   // preview path -> sharpness, this session
    bool m_scoring = false;
    QPointer<class CompareViewer> m_compare;
    QSet<QString> m_arrivalDismissed;     // folders whose banner was turned down this session
    geo::GpxTrack m_track;                // the folder's GPS track, when one is chosen
    QTimer *m_placeScan = nullptr;        // debounces lookups after scrolling
    bool m_placeInFlight = false;
    QPushButton *m_commitButton = nullptr;
    QPushButton *m_identifyRunsButton = nullptr;
    bool m_advanced = true;
    QPushButton *m_undoButton = nullptr;
    ImageViewer *m_viewer = nullptr;
    QLabel *m_preview = nullptr;          // the selected photo, large (filmstrip mode)
    QLabel *m_previewCaption = nullptr;
    QLabel *m_position = nullptr;         // how far through the folder the selected photo is
    QString m_previewKey;                 // its thumbnail key, while loading
    bool m_filmstrip = true;
    bool m_loading = false;
    bool m_loadingMore = false;
    bool m_commitWhenLoaded = false;      // Organise into Folders waits for the rest
    int m_loadGeneration = 0;             // each open bumps it: pages for an earlier one are dropped
};

} // namespace pl
