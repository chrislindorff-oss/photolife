#pragma once

#include "geo/GpxTrack.h"
#include "organise/CardImporter.h"
#include "organise/OrganiseSession.h"
#include "organise/OrganiseStages.h"
#include "ui/ImageViewer.h"
#include "ui/KeysDialog.h"

#include <QHash>
#include <QPointer>
#include <QSet>
#include <QWidget>

#include <functional>
#include <memory>

class QLabel;
class QListView;
class QMenu;
class QProgressBar;
class QPushButton;
class QStackedWidget;
class QTimer;
class QToolButton;
class QVBoxLayout;

namespace pl {

class Application;
class CardImportJob;
class KeyChips;
class OrganiseInspector;
class OrganiseStepper;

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
    // Settings changed in File > Settings: show what they say now.
    void reloadSettings();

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
    // Organise's keys, for the Keys window.
    QList<KeySection> keySections() const;

signals:
    // ? or Keys…: MainWindow shows the Keys window (Organise's keys and the
    // app's). Without a listener, Organise shows its own.
    void keysRequested();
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
    // The stages: how far each has got (the strip), and the chosen one's
    // tools under it. Called wherever the photos or the folder change.
    // `plan`: session.plan(), when it's been worked out already.
    organise::StageReport updateStages(const organise::OrganisePlan *plan = nullptr);
    void showStage(organise::Stage stage);
    organise::StageFacts stageFacts() const;
    bool folderInLibrary() const;
    // The stage pages' lines: Locate offers to place the photos that have no
    // location but fall on the folder's track (a track is looked for in the
    // tracks folder, Settings, when the folder has none of its own); Library
    // says whether an imported folder is waiting to be catalogued.
    void updateLocatePage(const QList<int> &onTrack);
    void updateLibraryPage(const organise::StageFacts &facts);
    void updateOrganisePage(const organise::OrganisePlan &plan);
    void fillFolderMenu(QMenu *menu);
    void setCounts(const QString &text);
    void findTrackInTracksFolder();
    // Keys…: every shortcut, beside the photos.
    void showKeys();
    // The inspector: the photo in focus, and its buttons (each does what its key does).
    void updateInspector();
    void runInspectorAction(int action);
    // With no folder open, a welcome card in place of the photos: import,
    // open, or one of the recent folders.
    void updateBodyPage();
    void updateWelcome();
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
    // `renameRejects`: rejects get "REJECT - " names (where they are, when
    // renaming in place; in Rejects otherwise).
    void executePlan(const organise::OrganisePlan &plan, bool rename, bool inPlace = false,
                     bool renameRejects = false);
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
    QToolButton *m_folderButton = nullptr;   // the folder's name; its menu opens another
    QString m_folderText;                 // in full; the button shows it elided
    QString m_countsText;                 // ...and the counts, likewise
    void elideFolderLabel();
    QLabel *m_counts = nullptr;
    QProgressBar *m_scanProgress = nullptr;
    OrganiseStepper *m_stepper = nullptr;
    QStackedWidget *m_stagePages = nullptr;  // the chosen stage's tools
    KeyChips *m_keyChips = nullptr;
    QPointer<KeysDialog> m_keys;   // only when no one listens to keysRequested
    QVBoxLayout *m_photoColumn = nullptr;    // the photos, their position and the preview
    OrganiseInspector *m_inspector = nullptr;
    QWidget *m_stageRow = nullptr;          // the chosen stage's tools, chips and Keys…
    QStackedWidget *m_bodyStack = nullptr;  // the photos, or the welcome card
    QWidget *m_recentBox = nullptr;         // the welcome card's recent folders
    bool m_reopenTried = false;             // the last folder, reopened when first shown
    bool m_stageAuto = false;               // the stage showing was chosen on opening, not by you
    QPushButton *m_compareButton = nullptr;
    QPushButton *m_nextUnsureButton = nullptr;
    QLabel *m_locateNote = nullptr;
    QPushButton *m_geotagTrackButton = nullptr;
    QLabel *m_organiseNote = nullptr;
    QLabel *m_libraryNote = nullptr;
    QPushButton *m_addToLibraryButton = nullptr;
    bool m_organisedHere = false;         // an organise here can be undone
    QToolButton *m_filmstripButton = nullptr;
    QToolButton *m_gridButton = nullptr;
    QToolButton *m_placesButton = nullptr;
    QToolButton *m_gpxButton = nullptr;
    CardImportJob *m_cardJob = nullptr;
    std::function<void()> m_beforeFileChange;
    QList<organise::Burst> m_bursts;
    QHash<QString, double> m_sharpness;   // preview path -> sharpness, this session
    bool m_scoring = false;
    QPointer<class CompareViewer> m_compare;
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
