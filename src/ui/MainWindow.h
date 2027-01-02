#pragma once

#include "catalogue/UntreedMatchStore.h"
#include "coverage/CoverageCalculator.h"
#include "coverage/LifeList.h"
#include "geo/GeotagWriter.h"
#include "organise/CardImporter.h"
#include "scan/CatalogueMaintenance.h"
#include "geo/SavedPlaces.h"
#include "libsync/PhotoSyncService.h"
#include "settings/Settings.h"
#include "sync/SyncService.h"
#include "ui/ActionGate.h"
#include "ui/ImageViewer.h"
#include "ui/ServerBar.h"

#include <QPointer>

#include <QHash>
#include <QList>
#include <QMainWindow>
#include <QModelIndex>
#include <QPoint>
#include <QSet>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>

class QAbstractButton;
class QCheckBox;
class QLabel;
class QLineEdit;
class QListView;
class QListWidget;
class QMenu;
class QPushButton;
class QSortFilterProxyModel;
class QStackedWidget;
class QTabWidget;
class QToolButton;
class QTreeView;
class QTreeWidget;
class QTreeWidgetItem;
class QTimer;
class QComboBox;
class QAction;
class QActionGroup;
class QAbstractItemModel;
class QProgressDialog;

namespace pl {

class StatusTaskWidget;

class LifeListPage;
class StatisticsPage;
class StatsPage;
class PlacePicker;
class PlanView;
class TargetsPage;

class NavRail;
class SettingsDialog;
class CataloguesPage;
class LearnedNamesPage;
class KeysDialog;
class CaptureGridPage;
class TaxonListPage;
class EmptyCard;
class TabHeader;
class TreePanelHeader;
class TreeFilterBar;
class CoverageFooter;
class ServerWindow;

class Application;
class PostgresConnectionMonitor;

namespace model {
class CaptureListModel;
class LifeListModel;
class ReferencePhotoModel;
class TaxonomyTreeModel;
}
namespace scan {
struct ScanProgress;
struct ScanSummary;
}
namespace taxonomy {
class ProjectBuilder;
class TreeChangeFinder;
class TreeGapFiller;
struct TreeChange;
class OriginFetcher;
class AlaStatusSync;
class ApcOriginSync;
class InfraspecificFiller;
class ReferencePhotoFetcher;
class CommonNameFetcher;
struct Observation;
struct Taxon;
}
namespace match {
class MatchEngine;
struct StaleDecision;
}
namespace checklist {
class ChecklistImporter;
}
namespace treefile {
class TreeImporter;
}
namespace collection {
struct ExportSummary;
}
namespace geo {
class LocalityFetcher;
}
namespace inat {
class RunSuggester;
class InatImportService;
struct ImportItem;
struct SavedFile;
}

class CoveragePanel;
class HelpWindow;
class GettingStartedPanel;
struct GuideState;
class InatToolsView;
class OrganiseView;
class TaxonColumnView;
class MapView;
class ReferencePhotoDialog;
class ReviewPane;
class TodoFilterBar;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(Application &app, QWidget *parent = nullptr);
    ~MainWindow() override;

    // Nature Photo of the Day: today's photo (a new one each day). At
    // start-up, only when that's turned on, and quietly nothing when there's
    // no photo to show.
    void showPhotoOfTheDay(bool atStartup);
    // All Library Photos, with this photo selected.
    void showCaptureInLibrary(int captureId);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void buildMenus();
    void buildFileMenu(QMenu *fileMenu);
    void buildLibraryMenu(QMenu *libraryMenu);
    void buildReferenceTreeMenu(QMenu *treeMenu);
    void buildViewMenu();
    void buildMatchingMenu(QMenu *matchingMenu);
    void buildInatMenu(QMenu *inatMenu);
    void buildHelpMenu(QMenu *helpMenu);
    void buildToolBar();
    void buildCentralWidget();
    void restoreLayout();
    void showAbout();
    void showHelp();
    void showHelpAt(const QString &anchor);
    // Help > Keyboard Shortcuts (?): the view's keys, the menus', the viewer's.
    void showKeyboardShortcuts();
    void refreshKeyboardShortcuts();

    // --- the Getting Started guide ---
    void buildGuideDock();
    void showGuide();
    GuideState guideState();
    void scheduleGuideRefresh();
    void onGuideAction(int step, int which);
    QDockWidget *m_guideDock = nullptr;
    // The Reference Trees panel: shown or hidden per view (Settings::treePanelShown).
    QDockWidget *m_treeDock = nullptr;
    bool m_applyingTreePanel = false;
    QString currentViewKey() const;
    void applyTreePanelForView();
    void updateToolBarForView();
    // A Reference Tree tab's short name, with `count` after it when there is
    // one, and its full name and what it holds as the tooltip.
    void labelTreeTab(QWidget *page, const QString &shortName, const QString &tooltip, int count = 0);
    GettingStartedPanel *m_guide = nullptr;
    QPushButton *m_emptyGuideButton = nullptr;   // on the empty-library screen
    QTimer *m_guideRefresh = nullptr;
    void showStorageUsage();
    void showCatalogueSettings();

    // Review → Needs Identifying → Suggest Names: iNaturalist's suggestion
    // for each run of shots becomes the photos' guess.
    void suggestNames(const QList<qint64> &captureIds);
    // At start-up: say secrets moved to the keychain, or (once) that there's
    // no keychain; ask for a server password this computer doesn't have.
    void checkSecretsAtStart();
    // A server profile with no password here (a copied configuration): ask.
    void askForMissingServerPassword();
    // Secrets moved into the keychain this start-up, or (once) that it
    // couldn't be reached.
    void showSecretsNotice();
    // The status bar's "N new photos not matched yet — Match Now": photos the
    // folder watcher brought in (never matched), matched on a click.
    QList<qint64> neverMatchedCaptures() const;
    void updateUnmatchedHint();
    void matchNewPhotos();
    // The map's area (Shift-drag, or a saved place): the map and Photos of
    // Tree Selection narrow to it. nullopt clears it.
    void setMapArea(std::optional<geo::GeoBox> area, const QString &name);
    void fillPlacesMenu(QMenu *menu);
    void saveMapAreaAsPlace();
    QList<geo::SavedPlace> savedPlaces() const;
    void addWatchedFolder();
    // Adds `dir` to the library (a new library folder, unless it's in one
    // already) and scans it; `afterScan` runs once that scan is done.
    void addFolderToLibrary(const QString &dir, std::function<void()> afterScan);
    // ...then matches its photos that have never been matched (a new
    // folder's: Add Folder to Library, Organise, Upload Observations),
    // and runs `done` (may be empty).
    void addFolderAndMatch(const QString &dir, std::function<void()> done);
    void manageLibraryFolders();
    void startScan();
    // Like startScan(), but never dropped: if a scan is already running (e.g.
    // one the folder watcher started mid-download), another full scan is
    // queued to run as soon as it finishes, so files written after that scan
    // began are still picked up. `afterScan` runs once that scan completes.
    void requestScan(std::function<void()> afterScan = {});
    void runQueuedScan();
    void setScanUiRunning(bool running);
    // Greys out the actions that can't work now (no tree chosen, a scan
    // running, no photos), with the reason in their tooltip. Run whenever
    // what they need changes.
    void updateActionAvailability();
    // An action run from code when it can't work: a muted notice, not a pop-up.
    void notReady(const QString &text);
    void onScanProgress(const scan::ScanProgress &progress);
    void onScanFinished(const scan::ScanSummary &summary);
    void updateEmptyState();

    void buildReferenceTreeDock();
    QWidget *buildBrowsePage();
    QWidget *buildMapPage();
    QWidget *buildBestShotsPage();
    QWidget *buildMissingPage();
    QWidget *buildLifeListPage();
    QWidget *buildUntreedPage();
    QWidget *buildReferencePhotosPage();
    void updateReferencePhotoStatus();
    void maybeFetchReferencePhotos();
    void fetchReferencePhotos();
    // A reference photo at its largest from iNaturalist, in the viewer.
    void viewLargeReferencePhoto(const QModelIndex &index);
    ImageViewer *m_refViewer = nullptr;
    void exportReferenceTreePhotos();
    void exportReferenceContactSheet();
    // After an update-mode export: lists files in the collection that this
    // run didn't produce (see ExportOptions::reportUnexpectedFiles).
    // Starts the pipeline below for the photos the iNaturalist view's
    // Download My Observations page asked for.
    void downloadSelectedInatPhotos(const QList<inat::ImportItem> &items);
    // False: it's outside a server catalogue's shared folder, and the user
    // would rather not.
    bool agreedOutsideServerFolder(const QString &folder);
    // Downloaded photos whose file name gave them no species get the one
    // iNaturalist has. Returns how many did straight away (the rest, once
    // their taxon has been fetched).
    int nameDownloadedPhotos();
    void onInatImportFinished(bool ok, const QString &error, QList<inat::SavedFile> saved);
    // The locked-down download pipeline (download -> add to library -> match
    // just those photos), shown in one modal progress window. Cancel stops
    // the current step and skips the rest; photos already downloaded are
    // still added to the library so nothing on disk is left untracked.
    void cancelInatPipeline();
    void finishInatPipeline(const QString &message);
    void updateReviewTabText();
    void updateBestShotsTabText();
    void switchToTreeTab(QWidget *page);
    // Basic or Advanced features: Basic hides the items marked with
    // advanced() and the advanced tabs and buttons. `announce`: say so in the
    // status bar (a switch, not start-up).
    void setFeatureMode(bool advancedFeatures, bool announce);
    QAction *advanced(QAction *action);
    void setBestShotForSelection(QListView *grid, bool nominate);
    // R: rejects the selected photos, or keeps them again when all are rejects.
    void rejectSelection(QListView *grid);
    // Rejects `ids` -- asking first (RejectPhotosDialog) unless File >
    // Settings says not to -- or, with `keep`, brings them back. False when
    // cancelled or nothing changed.
    bool rejectPhotos(const QList<int> &ids, bool keep, QWidget *dialogParent = nullptr);
    // The same without asking: a notice says what happened, with Undo.
    bool applyReject(const QList<int> &ids, bool keep, bool rename);
    void reloadProjectList();
    // Fetches iNaturalist place ancestry and outlines for tree regions that
    // lack them.
    void fetchMissingPlaceDetails();
    // Threatened status (ALA) and plant origins (APC) for Australian trees:
    // when due (monthly), when `force`d from the menu, or -- `rematchOnly`,
    // after a tree gains taxa -- re-matched against what's already fetched.
    void syncAustralianSources(bool force, bool rematchOnly);
    bool hasAustralianTree() const;
    // Reference Tree menu: re-downloads both, in a progress window.
    void updateAustralianSourcesNow();
    void updateSourceSyncProgress();
    void sourceSyncPartFinished();
    void newReferenceTree();
    void refreshReferenceTree();
    void addTaxonToReferenceTree();
    // Fetches `inatId` (with its ancestors) from iNaturalist and links it into
    // `projectId`'s tree -- shared by Add Taxon and the "Not in Any Tree" tab.
    void addTaxonToTree(int projectId, qint64 inatId, const QString &name);
    // Several, one after another, then the tree and lists refreshed once.
    void addTaxaToTree(int projectId, const QList<QPair<qint64, QString>> &taxa);
    void deleteReferenceTree();
    void renameReferenceTree();
    // Right-click on the tree selector: Rename, plus the tree's own commands.
    void fillTreeSelectorMenu(QMenu *menu);   // the current tree's Rename…, Refresh, Export…, Delete
    void fetchInfraspecificTaxa();
    void startInfraspecificFetch(qint64 scopeInatId, const QString &scopeName);
    void showTreeContextMenu(const QPoint &pos);
    // The tree's right-click menu for a taxon, from the tree or the Columns view.
    void showTaxonContextMenu(const QModelIndex &index, const QPoint &globalPos);
    // Tree or Columns in the Reference Trees panel; `resizePanel` widens the
    // panel for columns (and puts it back), as when the user switches.
    void setTreeColumnsMode(bool columns, bool resizePanel);
    void pruneTaxonFromTree(qint64 inatId, const QString &name);
    void importChecklist();
    void exportReferenceTree();
    void importReferenceTree();
    void importLightroom();

    // Probes a Postgres catalogue on a background thread (Database::
    // probeReachable(), the same mechanism the startup connect dialog
    // already uses) before a long Postgres-writing action starts, so a
    // suspended Neon compute wakes up before the GUI thread makes its first
    // *synchronous* write -- otherwise that single blocking call can run
    // long enough for the OS to decide PhotoLife has hung. A no-op (returns
    // true immediately) when the active backend is SQLite.
    bool ensureCatalogueReachable();

    // --- shared catalogue (sync mode) ---
    // True when this machine may change the catalogue. Otherwise explains
    // that the shared catalogue is read-only here, offers to Start Editing,
    // and returns false -- call it first in anything that writes.
    bool ensureCanEdit();
    void setupSync();
    void runSync(sync::SyncService::Op op, bool userInitiated);
    void onSyncFinished(const sync::SyncService::Outcome &outcome);
    void syncNow();
    void startEditing(bool breakLock = false);
    void finishEditing();
    void offerBreakLock();
    void applyEditability();
    // Recomputes m_serverView's derived parts and shows it everywhere: the
    // top-right bar, the Server Status window, the menu, the window title.
    void updateSyncStatus();
    void buildServerMenu(QMenu *serverMenu);
    void showServerStatus();
    void showReviewChanges();
    void showActivityLog();
    void showServerWindow(int tab);
    void discardChanges();
    void restoreBackup();
    void testConnection();
    void switchToLocalCatalogue();
    // Opens another catalogue profile (restarting PhotoLife), offering to
    // Finish Editing first when leaving a server catalogue mid-edit.
    void switchToCatalogue(const QString &id);
    void editServerSettings();
    // The rail's left edge: a button per view (buildNavRail()), and at its
    // foot the catalogue tile -- which catalogue, its state, a menu to switch.
    void buildNavRail();
    void buildCatalogueTile();
    void updateCatalogueTile();
    // Counts the unsent changes again, a moment after edits (local only).
    void scheduleChangesCount();
    // "Send these changes?" -- true to go ahead.
    bool confirmSend(bool finishing);
    void logActivity(const sync::SyncService::Outcome &outcome);

    // --- photos kept online by PhotoLife (libsync::PhotoSyncService) ---
    void setupPhotoSync();
    void runPhotoSync(libsync::PhotoSyncService::Mode mode, bool userInitiated);
    void onPhotoSyncFinished(const libsync::PhotoSyncService::Outcome &outcome);
    void updatePhotoStatus();
    void choosePhotosOnComputer();
    void applyServerSettings(const Settings::CatalogueProfile &before);
    // Downloads these photos (absolute paths) now, then calls `then`.
    void fetchPhotos(const QStringList &paths, std::function<void()> then);
    // The captures' rendition files that are online only.
    QStringList onlineOnlyRenditions(const QList<int> &captureIds) const;
    QStringList onlineOnlyRenditionsOfTree(int projectId) const;
    // First use of a shared catalogue: download it, or publish this one.
    void setUpSharedCatalogue();
    // Restarts PhotoLife (settings saved first), e.g. to open a downloaded
    // catalogue.
    void relaunch();
    // A progress window (with Cancel) for a scan the user started -- not for
    // the folder watcher's quiet background rescans.
    void beginScanProgress(const QString &title);
    // Catalogues an organised (or Add to Library Now) folder that's in the
    // library, and matches its photos.
    void catalogueOrganisedFolder(const QString &folder);
    // Before files in the library are renamed or moved: a background scan
    // running is stopped (and waited for, so it can't catalogue a file
    // mid-move), and another runs afterwards to take in the change.
    void stopScanForFileChange();
    void showImportReady(const organise::CardImporter::Result &result, bool opened);

    // Shared modal progress display for the long Postgres-writing actions
    // (reference tree build/refresh, add taxon, fetch subspecies/varieties,
    // fetch reference photos, import checklist), replacing status-bar-only
    // feedback with a persistent, clearly-updating window. Shows a Cancel
    // button wired to `onCancel` when given; omit it for a task with no
    // meaningful way to cancel mid-flight (e.g. one single network call).
    void beginTaskProgress(const QString &title, std::function<void()> onCancel = {});
    // total <= 0 shows a busy (indeterminate) bar -- for phases with no
    // known item count (e.g. resolving a taxon/place, or a single fetch).
    void updateTaskProgress(const QString &phase, int done, int total);
    // After Cancel: keeps the window up (without its Cancel button) until the
    // task has actually stopped and endTaskProgress() is called.
    void showTaskCancelling(const QString &label);
    void endTaskProgress();

    // Recomputes the active tree's coverage (panel, tree badges, map
    // locality, photo tabs). Queued: every request made while handling one
    // action runs as a single refresh on the next event-loop turn -- each
    // refresh is several catalogue queries, which a remote (Postgres)
    // catalogue pays for in round trips.
    void refreshCoverage();
    void refreshCoverageNow();
    void onTreeSelectionChanged();
    void selectTaxonInTree(qint64 inatId);
    // From the Stats view: to the tree, if the species is in the open one.
    void showSpeciesFromStats(qint64 inatId);
    void onTreeSearchChanged(const QString &text);
    void onTreeSearchNext();
    QList<qint64> collectExpandedTaxa(const QModelIndex &parent = {}) const;
    void mutateTreePreservingState(const std::function<void()> &mutate);
    void applyThreatenedFilter(bool anyThreatened, const QString &status);
    // Tree filter to the tree's introduced species (from the coverage
    // panel's introduced summary); replaces any threatened filter.
    void applyIntroducedFilter(bool on);
    void rebuildRankFilterMenu();
    // The tree's Ranks: show all but `hidden` (the chip's boxes follow).
    void applyHiddenRanks(const QSet<QString> &hidden);
    // The default ones (Settings > Reference Trees).
    QSet<QString> defaultHiddenRanks() const;
    void updateRanksChip();
    // File > Settings, at `page` (an int SettingsDialog::Page; -1: as it was).
    void showSettings(int page = -1);
    void updateMissingList();
    void showMissingListContextMenu(const QPoint &pos);
    // Photographic Life List (its own page): re-read from the catalogue
    // after anything that can change it.
    void reloadLifeList();
    // "Not in Any Tree" tab: reloadUntreedTaxa() re-runs the catalogue query
    // (after anything that can change matches or tree membership);
    // updateUntreedList() just repopulates the list from the cached result
    // (search / rank filter changes).
    void reloadUntreedTaxa();
    void updateUntreedList();
    void updateUntreedGridScope();
    void showUntreedListContextMenu(const QPoint &pos);
    void addAllUntreedToTree();
    void addUntreedTaxonToTree(QTreeWidgetItem *item, int projectId);
    void viewReferencePhoto(qint64 inatId);
    void openViewer(QAbstractItemModel *model, const QModelIndex &index);
    // The viewer, made (and wired up) the first time, showing `items`.
    void showInViewer(const QVector<ImageViewer::Item> &items, int start);
    QListView *makeCaptureGrid(QAbstractItemModel *model);
    void removeSelectedCaptures(QListView *grid);
    // Library photos' species, coordinates and link from the user's own
    // iNaturalist observations: each photo paired with its own, checked by eye.
    struct InatMatchTarget
    {
        int captureId = 0;
        QString path;      // its preview file
        bool isRaw = false;
        bool hasGps = false;
        QDate date;               // taken
        qint64 taxonInatId = 0;   // its confirmed (or confident) species, 0 if none
    };
    void matchWithInatObservation(QListView *grid);
    // From Review Unmatched: photos whose names are learnt for the species chosen.
    void matchReviewPhotosWithInat(const QList<qint64> &captureIds, const QStringList &previewPaths,
                                   const QStringList &nameTexts);
    void matchTargetsWithInat(const QList<InatMatchTarget> &targets, bool learnAlias, const QString &photoName);
    // Gives the photos a location: into their files where they're here (a
    // JPEG's EXIF, a RAW's .xmp sidecar, and with `intoRaw` the RAW itself --
    // geo::GeotagWriter) and the catalogue. `title` heads any warning.
    // The catalogue's photos for these captures, for applyCoordinates().
    QList<InatMatchTarget> geotagTargets(const QList<int> &captureIds) const;
    // Copy Location / Paste Location: "latitude, longitude" on the
    // clipboard, so a location copied from a map pastes too. Pasting leaves
    // photos that have a location alone unless the user says otherwise.
    void copyLocation(int captureId);
    bool pasteLocation(const QList<int> &captureIds);
    // Where a RAW's location goes, as last chosen in Set Location on Map.
    geo::GeotagWriter::RawMode savedRawMode() const;
    // `each`: a position per capture (x = latitude, y = longitude) instead of
    // lat/lon for all; captures missing from it are left.
    int applyCoordinates(const QList<InatMatchTarget> &targets, double lat, double lon, bool replace,
                         geo::GeotagWriter::RawMode rawMode, const QString &title, const QHash<int, QPointF> *each = nullptr);
    // Create Geotag from GPX… for library photos.
    void geotagFromGpx(const QList<int> &captureIds);
    void setLocationOnMap(QListView *grid);
    // Set Location on Map for these captures: true when it set one.
    bool setLocationOnMap(const QList<int> &captureIds);
    void applyInatSpecies(const QList<InatMatchTarget> &targets, const taxonomy::Observation &observation,
                          int located, const QString &learnName, const QString &renameTo);
    // Runs `then` once the taxon is in the taxonomy: straight away when it
    // is, else after fetching it (and its missing ancestors) from
    // iNaturalist. `title` heads any warning.
    void withTaxonKnown(qint64 taxonInatId, const QString &name, const QString &title,
                        const std::function<void()> &then);
    // The same for several taxa (id, name), one after another.
    void withTaxaKnown(QList<std::pair<qint64, QString>> taxa, const QString &title,
                       const std::function<void()> &then);
    // The views that show matches, after some changed.
    void reloadAfterMatching();
    // A suggestion from Identify with iNaturalist, picked for a library photo:
    // its match, as the user's own decision.
    void confirmIdentified(qint64 captureId, const taxonomy::Taxon &taxon);
    // A refresh's TreeChangeFinder results: shown, and what the user chose done.
    void reviewTreeChanges(int projectId, const QList<taxonomy::TreeChange> &changes);
    // Renames the photos' files for `name`; says what was done, for the status bar.
    QString renameCapturesFromInat(const QList<InatMatchTarget> &targets, const QString &name,
                                   int *renamedCount = nullptr);
    // Rename Files on Drive: the photos selected in `grid` (and their folder).
    void renameOnDrive(QListView *grid);
    // Puts back the names the last Rename Files on Drive gave.
    void undoLastRename();
    // Library > Missing Photos: the photos whose files are gone -- every one,
    // or just `only` (capture ids, from the panel). Look for them in a folder
    // and re-link the ones found; remove the rest.
    // `start`: the dialog first, or (from the panel) straight to looking, or
    // to removing.
    enum class MissingStart { Dialog, Look, Remove };
    void missingPhotos(const QList<int> &only = {}, MissingStart start = MissingStart::Dialog);
    void lookForMissingPhotos(const QList<scan::CatalogueMaintenance::MissingCapture> &missing);
    void removeMissingPhotos(const QList<int> &ids);
    void showMissingPhotos(const QList<scan::CatalogueMaintenance::MissingCapture> &missing, bool afterSearch,
                           const QString &searchedFolder);
    void searchForMissingPhotos(const QList<scan::CatalogueMaintenance::MissingCapture> &missing,
                                const QString &folder);
    void reloadAfterLibraryChange();
    void fixRawGeolocation();
    void fetchPhotoLocalities();
    int currentProjectId() const;
    // Match Library; `everything`: Re-match Everything (every photo).
    void startMatch(bool everything = false);
    // Rescans the library, then calls `startMatching` -- unless the scan was
    // stopped or failed. See the .cpp for why matching always scans first.
    void scanThenMatch(std::function<void()> startMatching);
    // Review's Refresh: rescan, match its photos again by their names now,
    // check their files, and say what changed.
    void refreshReview();
    QList<qint64> renamedSinceMatched() const;
    // The progress window for Match Library / Match Library Against a group:
    // the pre-match scan, then matching. Cancel stops whichever is running.
    void beginMatchProgress(const QString &title);
    void endMatchProgress();
    // Match Library Against This Group: re-checks unresolved photos (see
    // MatchEngine::matchGroup) against the tree's taxa at/below `inatId`.
    void startGroupMatch(qint64 inatId, const QString &name);
    // After a match run: asks what to do about photos identified by the user
    // whose file names now point to a different taxon (see StaleMatchDialog).
    void resolveStaleDecisions(const QList<match::StaleDecision> &stale);
    // Reassigns the photos selected in `grid` (or, with nothing selected and
    // after confirming, every photo `model` shows) to a taxon the user picks.
    void reassignPhotos(QListView *grid, model::CaptureListModel *model);
    void applyCaptionFields(int fields);
    // A photo's taxon: the common name first, or the scientific one (View > Display...).
    void setCommonNameFirst(bool on);

    Application &m_app;

    model::CaptureListModel *m_model = nullptr;
    QLineEdit *m_librarySearch = nullptr;   // the toolbar's Search the library
    QListView *m_grid = nullptr;
    // The four photo grids, each with its strip and photo panel.
    QList<CaptureGridPage *> m_gridPages;
    CaptureGridPage *m_libraryGridPage = nullptr;
    CaptureGridPage *wrapGrid(QListView *grid, QAbstractItemModel *model, const QString &viewKey,
                              QWidget *gridArea = nullptr);
    // A panel button or a grid's key (CapturePanel::Action), on the grid's selection.
    void gridAction(QListView *grid, QAbstractItemModel *model, int action);
    void uploadSelection(QListView *grid);
    // The Reference Tree tabs' species lists: the list beside the taxon
    // panel (`withPanel`), and its keys; panel shown or hidden as one with
    // the photo grids'.
    QList<TaxonListPage *> m_taxonPages;
    TaxonListPage *wrapTaxonList(QWidget *content, TabHeader *header, bool withPanel);
    void taxonAction(int action, qint64 inatId);
    void untreedAction(int action, qint64 inatId);
    void setAllPanelsShown(bool shown);
    // Missing's card: no tree, nothing missing, or the filter hides it all.
    void updateMissingCard(int missingSpecies, int missingBelow, bool showBelow, int shown);
    void updateUntreedCard();
    QAction *m_chooseTreeAction = nullptr;        // the empty cards' Choose a Reference Tree…
    QAction *m_clearTakenWhereAction = nullptr;   // ...and Clear Taken and Where
    QLabel *m_emptyHint = nullptr;    // the Library's empty card: why
    QLabel *m_emptyTitle = nullptr;
    QPushButton *m_emptyAddButton = nullptr;
    QPushButton *m_emptyRescanButton = nullptr;
    QPushButton *m_emptyStopButton = nullptr;
    QPushButton *m_emptyClearButton = nullptr;
    QLabel *m_statusLabel = nullptr;
    // Background tasks in the status bar: never a window, so never the focus.
    StatusTaskWidget *m_scanTask = nullptr;
    StatusTaskWidget *m_importTask = nullptr;
    QPushButton *m_importReady = nullptr;   // an import done: Review in Organise
    QStringList m_importFailures;           // ...and what it couldn't copy
    QTabWidget *m_tabs = nullptr;
    QStackedWidget *m_photoStack = nullptr;
    QWidget *m_libraryPage = nullptr;   // the To do chips over m_photoStack
    TodoFilterBar *m_libraryTodo = nullptr;
    TodoFilterBar *m_treeTodo = nullptr;   // over Photos of Tree Selection
    QString m_mapAreaName;
    QPushButton *m_unmatchedHint = nullptr;                 // the saved place the map's area is, if any
    class NoticeBar *m_noticeBar = nullptr;
    QStackedWidget *m_centralStack = nullptr;
    QMenu *m_viewMenu = nullptr;
    QActionGroup *m_viewModeGroup = nullptr;
    QAction *m_viewTreeAction = nullptr;
    QAction *m_viewLibraryAction = nullptr;
    QAction *m_viewReviewAction = nullptr;
    QAction *m_viewStatsAction = nullptr;  // Stats, over the whole library
    QAction *m_viewPlanAction = nullptr;   // Trip Planner (Targets)
    QAction *m_viewInatAction = nullptr;
    QAction *m_viewOrganiseAction = nullptr;
    QAction *m_darkModeAction = nullptr;
    QAction *m_advancedFeaturesAction = nullptr;   // View > Advanced Features
    QList<QAction *> m_advancedActions;            // hidden in Basic
    QAction *m_switchCatalogueAction = nullptr;    // advanced, but shown while on a server
    QAction *m_manageCataloguesAction = nullptr;   // likewise
    QWidget *m_untreedPage = nullptr;              // the Not in Any Tree tab, in Review
    QTabWidget *m_reviewTabs = nullptr;            // Review: Unmatched, Not in a Tree
    QAction *m_viewNotInTreeAction = nullptr;      // View > Photos Not in a Tree
    bool m_advancedFeatures = true;
    PostgresConnectionMonitor *m_pgMonitor = nullptr;
    std::optional<bool> m_pgConnected;   // a Postgres catalogue: connected or not (set once known)
    QString m_pgTarget;                  // ...user@host:port/db

    model::CaptureListModel *m_taxonModel = nullptr;
    QListView *m_taxonGrid = nullptr;
    QLabel *m_taxonRepImage = nullptr;
    QLabel *m_taxonInfo = nullptr;
    MapView *m_mapView = nullptr;

    model::CaptureListModel *m_bestShotModel = nullptr;
    QListView *m_bestShotGrid = nullptr;
    QLabel *m_bestShotHeader = nullptr;
    QTreeWidget *m_missingList = nullptr;
    QLineEdit *m_missingSearch = nullptr;
    QAbstractButton *m_missingInfra = nullptr;   // show subspecies, varieties and forms
    // ...and the same taxa as a grid of their reference photos.
    QAbstractButton *m_missingAsGrid = nullptr;
    TabHeader *m_missingHeader = nullptr;
    QStackedWidget *m_missingBody = nullptr;   // the list or grid, or the card
    EmptyCard *m_missingCard = nullptr;
    QPushButton *m_missingClearFilter = nullptr;
    QPushButton *m_missingShowBelow = nullptr;
    QPushButton *m_missingChooseTree = nullptr;
    QPushButton *m_missingNewTree = nullptr;
    QStackedWidget *m_missingStack = nullptr;
    QListView *m_missingGrid = nullptr;
    QLabel *m_missingGridNote = nullptr;
    model::ReferencePhotoModel *m_missingPhotoModel = nullptr;
    QWidget *m_missingPage = nullptr;

    LifeListPage *m_lifeListPage = nullptr;
    TaxonListPage *m_lifeListTab = nullptr;   // the Life List beside the panel: the tab
    StatisticsPage *m_statisticsPage = nullptr;   // the tree's own (Tree Stats)
    StatsPage *m_statsPage = nullptr;
    TargetsPage *m_targetsPage = nullptr;
    PlanView *m_planView = nullptr;   // the Trip Planner view
    TaxonListPage *m_targetsTab = nullptr;

    QList<catalogue::UntreedTaxon> m_untreedTaxa;   // last reloadUntreedTaxa() result
    QTreeWidget *m_untreedList = nullptr;
    QLineEdit *m_untreedSearch = nullptr;
    // Index = UntreedMode (see MainWindow.cpp): not in any tree / not in the
    // selected tree / identified only to genus or higher.
    QComboBox *m_untreedMode = nullptr;
    QLabel *m_untreedHeader = nullptr;   // what the mode lists (a muted line)
    TabHeader *m_untreedTabHeader = nullptr;
    QStackedWidget *m_untreedBody = nullptr;   // the list and photos, or the card
    EmptyCard *m_untreedCard = nullptr;
    QPushButton *m_untreedClearFilter = nullptr;
    QPushButton *m_untreedChooseTree = nullptr;
    QPushButton *m_untreedNewTree = nullptr;
    QPushButton *m_untreedAddButton = nullptr;
    QPushButton *m_untreedAddAllButton = nullptr;
    QHash<qint64, QList<QPair<int, QString>>> m_untreedFits;   // taxon -> the trees it fits in
    model::CaptureListModel *m_untreedModel = nullptr;
    QListView *m_untreedGrid = nullptr;
    ReferencePhotoDialog *m_referencePhotoDialog = nullptr;

    model::ReferencePhotoModel *m_refPhotoModel = nullptr;
    QListView *m_refPhotoGrid = nullptr;
    QSortFilterProxyModel *m_refPhotoFilter = nullptr;
    TabHeader *m_refPhotoHeader = nullptr;
    QToolButton *m_refPhotoExportButton = nullptr;
    EmptyCard *m_refPhotoCard = nullptr;
    QPushButton *m_refPhotoChooseTree = nullptr;
    QPushButton *m_refPhotoNewTree = nullptr;
    QPushButton *m_refPhotoClearFilter = nullptr;
    QStackedWidget *m_refPhotoBody = nullptr;
    QWidget *m_refPhotoPage = nullptr;
    taxonomy::ReferencePhotoFetcher *m_refPhotoFetcher = nullptr;
    taxonomy::CommonNameFetcher *m_commonNameFetcher = nullptr;
    QAction *m_updateCommonNamesAction = nullptr;
    bool m_commonNamesInteractive = false;   // started from the menu: progress window, then a match
    // Fetches every English common name of the trees' taxa; `interactive`
    // shows progress and re-matches the library after.
    void updateCommonNames(bool interactive);
    QAction *m_fetchRefPhotosAction = nullptr;
    QAction *m_exportTreePhotosAction = nullptr;
    bool m_exportCancelling = false;   // ignore late progress so "Cancelling…" stays up
    bool m_exportThumbnails = false;   // the running export writes thumbnails, not originals
    ReviewPane *m_reviewPane = nullptr;
    ImageViewer *m_viewer = nullptr;
    HelpWindow *m_helpWindow = nullptr;
    coverage::ProjectCoverage m_coverage;
    qint64 m_selectedTaxon = 0;
    TaxonListPage *m_mapTab = nullptr;   // the map, its header and the tree selection's panel
    EmptyCard *m_treePanelCard = nullptr;   // the Reference Trees panel with no tree chosen
    QPushButton *m_treePanelChooseTree = nullptr;
    QPushButton *m_treePanelNewTree = nullptr;
    QStackedWidget *m_treePanelBody = nullptr;   // the tree, or the card
    qint64 m_lastSelectedTaxon = 0;   // last taxon the user chose; survives a filter toggle
    bool m_restoringTreeState = false;
    bool m_coverageRefreshQueued = false;

    QMenu *m_serverMenu = nullptr;
    ServerBar *m_serverBar = nullptr;
    ServerView m_serverView;
    QPointer<ServerWindow> m_serverWindow;           // Server > Status / Changes / Activity
    QPointer<SettingsDialog> m_settingsDialog;       // File > Settings, while open
    QPointer<CataloguesPage> m_cataloguesPage;       // its Catalogues page
    QPointer<LearnedNamesPage> m_learnedNamesPage;   // its Learned Names page
    QPointer<KeysDialog> m_keysDialog;               // Help > Keyboard Shortcuts, while open
    QTimer *m_changesTimer = nullptr;
    std::optional<sync::SyncService::Op> m_runningOp;
    std::optional<sync::SyncService::Op> m_queuedOp;   // asked for while counting changes
    QAction *m_syncNowAction = nullptr;
    QAction *m_syncPhotosAction = nullptr;
    QLabel *m_photoStatusLabel = nullptr;
    bool m_photoSyncUserInitiated = false;
    // A catalogue send waiting for its photos to be uploaded first, and
    // whether that's done (so runSync() goes ahead with it).
    std::optional<sync::SyncService::Op> m_opAfterPhotoUpload;
    bool m_opAfterPhotoUploadUser = false;
    bool m_photosUploadedForOp = false;
    QAction *m_photosHereAction = nullptr;
    QAction *m_removeDeletedAction = nullptr;
    bool m_removalReview = false;         // a Check for Remove Deleted Photos Online
    // Offers to take the photos deleted here out of the photo storage too;
    // with `review`, also those kept online before. True if a removal started
    // (its finish carries on with whatever was waiting).
    bool offerOnlineRemoval(const libsync::LibraryPlan &plan, bool review);
    void reviewDeletedPhotos();
    QAction *m_stopPhotosAction = nullptr;
    void stopPhotoSync();
    bool m_photoTaskProgress = false;     // a photo sync owns the task-progress window
    std::function<void()> m_afterFetch;   // what waits on fetchPhotos()
    bool m_selectionFollowUp = false;     // a Check after the tree selection changed
    bool m_downloadAfterFreeUp = false;
    QAction *m_serverStatusAction = nullptr;
    QAction *m_reviewChangesAction = nullptr;
    QAction *m_discardAction = nullptr;
    QAction *m_testConnectionAction = nullptr;
    QAction *m_restoreBackupAction = nullptr;
    QAction *m_startEditingAction = nullptr;
    QAction *m_finishEditingAction = nullptr;
    QAction *m_breakLockAction = nullptr;
    QTimer *m_syncCheckTimer = nullptr;
    std::optional<sync::ServerState> m_serverState;
    qint64 m_localSyncVersion = 0;
    int m_pendingChanges = -1;
    bool m_syncUserInitiated = false;
    bool m_closeAfterSync = false;   // closing waits on a Finish Editing
    bool m_closeConfirmed = false;   // ...which has now finished
    bool m_syncSetupRunning = false; // setUpSharedCatalogue() handles its own results
    QString m_switchAfterSync;       // a catalogue to open once Finish Editing is done
    NavRail *m_navRail = nullptr;
    QToolBar *m_mainToolBar = nullptr;   // the tool bar along the top
    QAction *m_searchAction = nullptr;   // ...its library search box, always at its right end
    QList<QAction *> m_toolLibraryItems; // ...shown where library photos are worked on
    QAction *m_toolStopItem = nullptr;   // ...Stop Scan: there, and anywhere while scanning
    QList<QAction *> m_toolFilterItems;  // ...the Show filter, where it filters
    bool m_startViewChosen = false;      // the last view is open: changes of view are saved from now
    QAction *m_scanAction = nullptr;
    QAction *m_cancelAction = nullptr;
    QAction *m_addFolderAction = nullptr;
    inat::RunSuggester *m_suggester = nullptr;
    QAction *m_manageFoldersAction = nullptr;

    model::TaxonomyTreeModel *m_treeModel = nullptr;
    QTreeView *m_treeView = nullptr;
    QComboBox *m_projectCombo = nullptr;   // the trees, out of sight: m_treePanelHeader shows them
    TreePanelHeader *m_treePanelHeader = nullptr;
    QLineEdit *m_treeSearch = nullptr;
    QList<qint64> m_treeSearchHits;   // current search matches, best first
    int m_treeSearchPos = 0;          // which hit is focused (Enter cycles)
    QAction *m_photographedOnly = nullptr;   // a chip in m_treeFilterBar
    QAction *m_showSeen = nullptr;      // the tree's Seen column (a chip)
    QLabel *m_seenTally = nullptr;        // ...and what it adds up to
    void updateSeenTally();
    QComboBox *m_coverageFilterCombo = nullptr;   // all / fully covered / not fully covered (out of sight)
    TreeFilterBar *m_treeFilterBar = nullptr;   // the filters as chips, or a Filters pop-up
    QMenu *m_coverageMenu = nullptr;
    QMenu *m_takenMenu = nullptr;
    int m_coverageChip = -1;
    int m_takenChip = -1;
    int m_whereChip = -1;
    int m_ranksChip = -1;
    // "Showing only: introduced species — Show all", while a filter narrows the tree.
    QLabel *m_treeFilterBanner = nullptr;
    void updateTreeFilterBanner();
    void updateTreePanelCard();
    void clearTreeFilters();
    // Taken and Where: only the photos taken then and there count -- in the
    // tree's counts, its photo grids, the Life List and Statistics.
    QComboBox *m_takenCombo = nullptr;
    QWidget *m_whereButton = nullptr;   // what Where's places open beside (its chip, or Filters)
    PlacePicker *m_placePicker = nullptr;
    coverage::PhotoFilter m_photoFilter;
    void setPhotoFilter(const coverage::PhotoFilter &filter);
    void fillTakenCombo();           // years with photos, trips: refilled as they change
    void onTakenActivated(int index);
    void chooseDates();              // Taken > Choose dates…
    void showPlacePicker();          // Where
    void choosePeriod(const QDate &from, const QDate &to, const QString &label);
    void choosePlace(const QString &place, const QString &name);
    void showPhotosWithNoPlace();
    QAction *m_expandAllButton = nullptr;   // keeps the whole tree open while on (tree menu)
    // The Columns view of the tree, and the switch between them.
    TaxonColumnView *m_columnView = nullptr;
    QStackedWidget *m_treeStack = nullptr;
    QToolButton *m_treeModeButton = nullptr;
    QToolButton *m_columnsModeButton = nullptr;
    bool m_syncingColumns = false;     // copying the current taxon between the two views
    int m_treeWidthBeforeColumns = 0;  // the panel's width, to go back to
    QMenu *m_rankFilterMenu = nullptr;
    QHash<QString, QCheckBox *> m_rankCheckboxes;   // rank -> its "show this rank" checkbox
    QStringList m_rankFilterOrder;                  // ranks currently backing the menu
    QSet<QString> m_hiddenRanks;
    taxonomy::ProjectBuilder *m_builder = nullptr;
    // After a complete refresh: what's gone from the tree on iNaturalist.
    taxonomy::TreeChangeFinder *m_treeChanges = nullptr;
    // Levels iNaturalist added since a tree was built, fetched when it's shown.
    taxonomy::TreeGapFiller *m_treeGaps = nullptr;
    QSet<int> m_treeGapsChecked;   // trees looked at this session
    void fillTreeGaps(int projectId);
    bool m_builderIsNewTree = false;   // distinguishes New from Refresh in m_builder::finished
    taxonomy::InfraspecificFiller *m_infraFiller = nullptr;
    taxonomy::OriginFetcher *m_originFetcher = nullptr;
    taxonomy::AlaStatusSync *m_alaSync = nullptr;
    taxonomy::ApcOriginSync *m_apcSync = nullptr;
    // The progress window for a user-requested update (updateAustralianSourcesNow).
    struct SourceSyncProgress
    {
        bool active = false;   // the window is up
        bool alaDone = false;
        bool apcDone = false;
        int alaIndex = 0;
        int alaCount = 0;
        double apcFraction = 0.0;
        QString alaLine;
        QString apcLine;
    };
    SourceSyncProgress m_sourceSync;
    checklist::ChecklistImporter *m_checklistImporter = nullptr;
    treefile::TreeImporter *m_treeImporter = nullptr;
    geo::LocalityFetcher *m_localityFetcher = nullptr;
    QAction *m_fetchLocalitiesAction = nullptr;

    InatToolsView *m_inatView = nullptr;
    OrganiseView *m_organiseView = nullptr;
    void buildOrganiseMenu(QMenu *menu);
    inat::InatImportService *m_inatImportService = nullptr;
    bool m_inatPipelineActive = false;
    bool m_inatPipelineCancelled = false;
    QList<inat::ImportItem> m_inatPendingItems;   // the running download's selection
    QList<inat::SavedFile> m_inatSaved;   // what the last one saved
    QSet<qint64> m_inatRetryPhotos;      // those that didn't arrive last time...
    QString m_inatRetryFolder;           // ...and the folder they were for
    QString m_inatPendingDestFolder;   // set while an import's post-scan steps are still pending
    bool m_rescanQueued = false;       // see requestScan()
    bool m_lastScanCompleted = false;  // the last scan finished without error or Stop
    bool m_matchAfterScanPending = false;   // scanThenMatch() is waiting on its scan
    bool m_matchProgressActive = false;     // beginMatchProgress()'s window is up
    bool m_matchCancelled = false;          // ...and its Cancel was pressed
    QList<std::function<void()>> m_afterQueuedScan;

    CoveragePanel *m_coveragePanel = nullptr;
    CoverageFooter *m_coverageFooter = nullptr;   // holds m_coveragePanel, under the tree
    QAction *m_newTreeAction = nullptr;
    QAction *m_refreshTreeAction = nullptr;
    QAction *m_addTaxonAction = nullptr;
    QAction *m_deleteTreeAction = nullptr;
    QAction *m_fetchInfraAction = nullptr;
    QAction *m_importChecklistAction = nullptr;
    QAction *m_importTreeAction = nullptr;
    QAction *m_importLightroomAction = nullptr;
    QAction *m_exportTreeAction = nullptr;
    QAction *m_contactSheetAction = nullptr;
    QAction *m_fixRawAction = nullptr;
    QAction *m_removeMissingAction = nullptr;
    ActionGate m_gate;
    // Set while addTaxonToReferenceTree()'s fetchTaxon() call is in flight --
    // that call is async and non-modal (unlike the TaxonConfirmDialog that
    // precedes it), so this closes the window where Delete/Refresh/Prune
    // could otherwise run against the same project before the write lands.
    bool m_addingTaxon = false;
    // Owned by beginTaskProgress()/endTaskProgress() -- recreated per task
    // rather than reused, since each task's Cancel button needs to be wired
    // to a different service's cancel().
    QProgressDialog *m_taskProgress = nullptr;
    bool m_scanProgressActive = false;   // a scan is showing in m_scanTask
    QString m_scanTitle;                 // what it's doing: "Rescanning the Library"

    QAction *m_matchAction = nullptr;
    QAction *m_rematchAllAction = nullptr;
    QString m_groupMatchName;   // set while a group match runs; empty for a full Match Library
    bool m_matchingDownload = false;   // set while matching just an iNaturalist download's photos
    QComboBox *m_filterCombo = nullptr;

    // The last Rename Files on Drive, this session, so it can be undone:
    // each photo's name before it, and the folder's.
    struct LastRename
    {
        QList<QPair<qint64, QString>> stems;
        int folderId = 0;
        QString folderName;
        bool isEmpty() const { return stems.isEmpty() && folderId == 0; }
    };
    LastRename m_lastRename;
};

} // namespace pl
