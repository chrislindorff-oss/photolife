#include "ui/MainWindow.h"

#include "app/AppHome.h"
#include "ui/ConfirmDialog.h"
#include "ui/DateRangeDialog.h"
#include "ui/LearnedNamesPage.h"
#include "ui/MissingPhotosDialog.h"

#include "app/Application.h"
#include "app/StorageStats.h"
#include "catalogue/BestShotStore.h"
#include "catalogue/RejectStore.h"
#include "catalogue/PhotoOfTheDay.h"
#include "catalogue/UntreedMatchStore.h"
#include "db/Database.h"
#include "db/PostgresConnectionMonitor.h"
#include "model/CaptureListModel.h"
#include "model/LifeListModel.h"
#include "collection/ContactSheetWriter.h"
#include "model/ReferencePhotoModel.h"
#include "model/TaxonomyTreeModel.h"
#include "pl/Version.h"
#include "checklist/ChecklistImporter.h"
#include "checklist/ChecklistParser.h"
#include "collection/ExportService.h"
#include "coverage/CoverageCalculator.h"
#include "geo/LocalityFetcher.h"
#include "inat/ExifWriter.h"
#include "inat/InatImportService.h"
#include "inat/InatPhotoDownloader.h"
#include "lightroom/LightroomImporter.h"
#include "match/MatchReviewer.h"
#include "match/MatchService.h"
#include "net/INatClient.h"
#include "net/INatParse.h"
#include "net/PhotoCache.h"
#include "net/TileCache.h"
#include "net/UpdateChecker.h"
#include "raw/RawPreview.h"
#include "scan/CaptureRenamer.h"
#include "scan/LibraryRenamer.h"
#include "scan/FileScanner.h"
#include "scan/CatalogueMaintenance.h"
#include "scan/MissingPhotoFinder.h"
#include "catalogue/CameraInfoStore.h"
#include "catalogue/DuplicateFinder.h"
#include "scan/Exif.h"
#include "scan/LibraryWatcher.h"
#include "scan/ScanService.h"
#include "settings/Settings.h"
#include "sync/SyncActivityLog.h"
#include "taxonomy/InfraspecificFiller.h"
#include "taxonomy/OriginFetcher.h"
#include "taxonomy/AlaStatusSync.h"
#include "taxonomy/ApcOriginSync.h"
#include "taxonomy/ProjectBuilder.h"
#include "taxonomy/TreeChangeFinder.h"
#include "taxonomy/TreeGapFiller.h"
#include "taxonomy/CommonNameFetcher.h"
#include "taxonomy/ReferencePhotoFetcher.h"
#include "taxonomy/TaxonomyStore.h"
#include "thumb/ThumbnailCache.h"
#include "treefile/TreeFile.h"
#include "treefile/TreeImporter.h"
#include "util/PathSanitize.h"
#include "ui/CatalogueConnectDialog.h"
#include "ui/FeatureMode.h"
#include "ui/CardImportJob.h"
#include "ui/StatusTaskWidget.h"
#include "ui/CatalogueSettingsDialog.h"
#include "ui/SettingsDialog.h"
#include "ui/InatSettingsPage.h"
#include "ui/CaptureDelegate.h"
#include "ui/DuplicatesDialog.h"
#include "ui/PhotoOfTheDayDialog.h"
#include <QPointer>
#include "ui/CoveragePanel.h"
#include "ui/ExportDialog.h"
#include "ui/ExportResultDialog.h"
#include "ui/NoticeBar.h"
#include "ui/GettingStartedPanel.h"
#include "ui/HelpWindow.h"
#include "ui/IdentifyPanel.h"
#include "ui/ImageViewer.h"
#include "ui/RevealFile.h"
#include "ui/LifeListPage.h"
#include "geo/GeotagWriter.h"
#include "geo/LatLon.h"
#include "ui/GeotagDialog.h"
#include "ui/GpxGeotagDialog.h"
#include "ui/InatObservationMatchDialog.h"
#include "ui/InatComparePage.h"
#include "ui/InatDownloadDialog.h"
#include "ui/InatDownloadPage.h"
#include "ui/InatCheckIdsPage.h"
#include "ui/InatToolsView.h"
#include "ui/InatUploadPage.h"
#include "ui/KeysDialog.h"
#include "ui/CaptureGridPage.h"
#include "ui/TaxonListPage.h"
#include "ui/TaxonPanel.h"
#include "ui/EmptyCard.h"
#include "ui/TabHeader.h"
#include "ui/CoverageFooter.h"
#include "ui/TaxonTreeDelegate.h"
#include "ui/TreeFilterBar.h"
#include "ui/TreePanelHeader.h"
#include "ui/OrganiseView.h"
#include "ui/RejectPhotosDialog.h"
#include "util/TaxonNames.h"
#include "ui/TaxonColumnView.h"
#include "ui/LibraryFoldersDialog.h"
#include "ui/CataloguesPage.h"
#include "ui/MapView.h"
#include "ui/NewProjectDialog.h"
#include "ui/ContactSheetDialog.h"
#include "ui/ReferencePhotoDelegate.h"
#include "ui/ReferencePhotoDialog.h"
#include "ui/RenameFilesDialog.h"
#include "ui/ReviewPane.h"
#include "ui/TodoFilterBar.h"
#include "ui/InatPresencePage.h"
#include "scan/UnsortedFolders.h"
#include "inat/InatPresence.h"
#include "ui/StackSizing.h"
#include "ui/FlowLayout.h"
#include "settings/SecretStore.h"
#include "db/CatalogueBackup.h"
#include "geo/SavedPlaces.h"
#include "inat/RunSuggester.h"
#include "ui/InatTokenGetter.h"
#include "ui/ServerWindow.h"
#include "ui/StatisticsPage.h"
#include "ui/StatsPage.h"
#include "ui/PlacePicker.h"
#include "ui/TripsDialog.h"
#include "coverage/PhotoStats.h"
#include "ui/StoragePanel.h"
#include "ui/MonthBars.h"
#include "ui/PlanView.h"
#include "ui/TargetsPage.h"
#include "ui/StaleMatchDialog.h"
#include "ui/TaxonConfirmDialog.h"
#include "ui/TaxonPickerDialog.h"
#include "ui/TreeChangesDialog.h"
#include "ui/AboutDialog.h"
#include "ui/AppearancePage.h"
#include "ui/EbirdKeyBox.h"
#include "ui/Icons.h"
#include "ui/NavRail.h"
#include "ui/Theme.h"
#include "ui/ThemeManager.h"

#include <QTimeZone>
#include <QBuffer>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDateEdit>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QScreen>
#include <QGroupBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QRegularExpression>
#include <QScrollArea>
#include <QItemSelectionModel>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QShortcut>
#include <QLocale>
#include <QListView>
#include <QListWidget>
#include <QTreeWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QSet>
#include <QSignalBlocker>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QDir>
#include <QEventLoop>
#include <QFutureWatcher>
#include <QProcess>
#include <QProgressDialog>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStandardPaths>
#include <QTabBar>
#include <QTabWidget>
#include <QElapsedTimer>
#include <QButtonGroup>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QScrollBar>
#include <QSortFilterProxyModel>
#include <QTreeView>
#include <QSplitter>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>
#include <QWidgetAction>
#include <QRadioButton>
#include <QtConcurrent>

#include <cmath>
#include <functional>
#include <numeric>
#include <utility>

#include "db/Database.h"

namespace pl {

namespace {

// m_projectCombo item data: the project's own name, without the display-only
// " (customized)" suffix.
constexpr int kProjectNameRole = Qt::UserRole + 1;

// The modal progress window beginTaskProgress() shows. Unlike a plain
// QProgressDialog, it can't be dismissed while its task runs: Escape would
// otherwise just hide it (QDialog::reject) -- unlocking the rest of the app
// with the task still going -- so Escape and the title-bar close button act
// as Cancel instead (when the task can be cancelled) and the window stays up
// until endTaskProgress() takes it down.
class TaskProgressDialog : public QProgressDialog
{
public:
    TaskProgressDialog(const QString &label, bool cancellable, QWidget *parent)
        : QProgressDialog(label, cancellable ? QObject::tr("Cancel") : QString(), 0, 0, parent),
          m_cancellable(cancellable)
    {
        setWindowFlag(Qt::WindowCloseButtonHint, false);
        // Wrapped, so a step's note (see withWaitNote()) doesn't stretch it.
        auto *text = new QLabel(label, this);
        text->setWordWrap(true);
        setLabel(text);
        setMinimumWidth(440);
    }

    void reject() override
    {
        if (m_cancellable)
            emit canceled();
    }

    // Cancel has been asked for; there's nothing more to cancel.
    void markCancelling()
    {
        m_cancellable = false;
        setCancelButtonText(QString());   // a null text removes the button
    }

protected:
    void closeEvent(QCloseEvent *event) override
    {
        event->ignore();
        if (m_cancellable)
            emit canceled();
    }

private:
    bool m_cancellable;
};

} // namespace

MainWindow::MainWindow(Application &app, QWidget *parent)
    : QMainWindow(parent), m_app(app)
{
    setWindowTitle(QString::fromLatin1(kDisplayName));
    // Every full-size viewer keeps its window and strip settings here, and
    // takes its thumbnails from the library's cache.
    ImageViewer::setShared(&m_app.settings(), &m_app.thumbnails());
    names::setCommonFirst(m_app.settings().commonNameFirst());   // a photo's taxon: which name first

    m_model = new model::CaptureListModel(m_app.database(), m_app.thumbnails(), this);
    m_treeModel = new model::TaxonomyTreeModel(m_app.database(), this);
    m_hiddenRanks = defaultHiddenRanks();   // Settings > Reference Trees
    m_treeModel->setHiddenRanks(m_hiddenRanks);
    m_builder = new taxonomy::ProjectBuilder(m_app.inat(), m_app.taxonomyStore(), this);
    m_treeChanges = new taxonomy::TreeChangeFinder(m_app.inat(), m_app.taxonomyStore(), this);
    m_treeGaps = new taxonomy::TreeGapFiller(m_app.inat(), m_app.taxonomyStore(), this);
    connect(m_treeGaps, &taxonomy::TreeGapFiller::finished, this,
            [this](int projectId, int added, const QString &error) {
                if (!error.isEmpty()) {
                    // Offline, say: try again next time the tree is shown.
                    m_treeGapsChecked.remove(projectId);
                    qInfo() << "Couldn't fill the tree's missing levels:" << error;
                }
                if (added <= 0 || projectId != currentProjectId())
                    return;
                mutateTreePreservingState([this] { m_treeModel->setProject(currentProjectId()); });
                refreshCoverage();
                statusBar()->showMessage(
                    tr("Added %n level(s) iNaturalist has added since the tree was built (complexes, sections…).",
                       nullptr, added),
                    8000);
            });
    connect(m_treeChanges, &taxonomy::TreeChangeFinder::finished, this,
            [this](int projectId, const QList<taxonomy::TreeChange> &changes, const QString &error) {
                if (!error.isEmpty()) {
                    statusBar()->showMessage(
                        tr("Reference tree refreshed, but checking it against iNaturalist failed: %1").arg(error),
                        10000);
                    return;
                }
                if (changes.isEmpty()) {
                    statusBar()->showMessage(tr("Reference tree refreshed — nothing in it has gone from "
                                                "iNaturalist."),
                                             8000);
                    return;
                }
                reviewTreeChanges(projectId, changes);
            });
    m_infraFiller = new taxonomy::InfraspecificFiller(m_app.inat(), m_app.taxonomyStore(), this);
    m_refPhotoFetcher =
        new taxonomy::ReferencePhotoFetcher(m_app.inat(), m_app.taxonomyStore(), this);
    m_commonNameFetcher = new taxonomy::CommonNameFetcher(
        m_app.inatBackground(), m_app.taxonomyStore(),
        taxonomy::CommonNameFetcher::recordPathFor(m_app.settings().databasePath()), this);
    m_checklistImporter =
        new checklist::ChecklistImporter(m_app.inat(), m_app.taxonomyStore(), this);
    m_treeImporter = new treefile::TreeImporter(m_app.inat(), m_app.taxonomyStore(), this);
    m_originFetcher =
        new taxonomy::OriginFetcher(m_app.inatBackground(), m_app.taxonomyStore(), this);
    connect(m_originFetcher, &taxonomy::OriginFetcher::projectFinished, this,
            [this](int projectId, bool ok, int written) {
                if (ok && written > 0 && projectId == currentProjectId())
                    refreshCoverage();
            });
    // Both keep their downloads under one folder shared by every catalogue.
    const QString sourcesDir =
        QDir(AppHome::dataDir()).filePath(QStringLiteral("sources"));
    m_alaSync = new taxonomy::AlaStatusSync(m_app.http(), m_app.taxonomyStore(), sourcesDir, this);
    connect(m_alaSync, &taxonomy::AlaStatusSync::progress, this,
            [this](int index, int count, const QString &listName) {
                m_sourceSync.alaIndex = index;
                m_sourceSync.alaCount = count;
                m_sourceSync.alaLine = tr("Atlas of Living Australia — list %1 of %2: %3")
                                           .arg(index + 1)
                                           .arg(count)
                                           .arg(listName);
                updateSourceSyncProgress();
            });
    connect(m_alaSync, &taxonomy::AlaStatusSync::finished, this,
            [this](bool ok, const QString &error, int lists, int matched) {
                if (ok) {
                    m_app.settings().setSourceSyncedAt(QStringLiteral("ala"),
                                                       QDateTime::currentDateTime());
                    refreshCoverage();
                } else if (error != QLatin1String("cancelled")) {
                    qWarning().noquote() << "ALA conservation lists:" << error;
                }
                m_sourceSync.alaDone = true;
                m_sourceSync.alaLine =
                    ok ? tr("Atlas of Living Australia — done: %1 lists, %2 taxa in your trees "
                            "listed.")
                             .arg(lists)
                             .arg(matched)
                    : error == QLatin1String("cancelled")
                        ? tr("Atlas of Living Australia — cancelled.")
                        : tr("Atlas of Living Australia — failed: %1").arg(error);
                sourceSyncPartFinished();
            });
    m_apcSync = new taxonomy::ApcOriginSync(
        m_app.taxonomyStore(), sourcesDir,
        QStringLiteral("%1/%2").arg(QString::fromLatin1(kAppName), QString::fromLatin1(kAppVersion))
            .toUtf8(),
        this);
    connect(m_apcSync, &taxonomy::ApcOriginSync::downloadProgress, this,
            [this](qint64 received, qint64 total) {
                const double mb = 1024.0 * 1024.0;
                m_sourceSync.apcLine =
                    total > 0 ? tr("Australian Plant Census — downloading %1 of %2 MB")
                                    .arg(received / mb, 0, 'f', 0)
                                    .arg(total / mb, 0, 'f', 0)
                              : tr("Australian Plant Census — downloading, %1 MB so far")
                                    .arg(received / mb, 0, 'f', 0);
                // The download is most of the wait; reading and saving follow.
                m_sourceSync.apcFraction = total > 0 ? 0.85 * double(received) / total : 0.0;
                updateSourceSyncProgress();
            });
    connect(m_apcSync, &taxonomy::ApcOriginSync::progress, this,
            [this](const QString &phase, int percent) {
                m_sourceSync.apcLine = tr("Australian Plant Census — %1").arg(phase);
                m_sourceSync.apcFraction = std::max(m_sourceSync.apcFraction, percent / 100.0);
                updateSourceSyncProgress();
            });
    connect(m_apcSync, &taxonomy::ApcOriginSync::finished, this,
            [this](bool ok, const QString &error, int matched) {
                if (ok) {
                    m_app.settings().setSourceSyncedAt(QStringLiteral("apc"),
                                                       QDateTime::currentDateTime());
                    refreshCoverage();
                } else if (error != QLatin1String("cancelled")) {
                    qWarning().noquote() << "Australian Plant Census:" << error;
                }
                m_sourceSync.apcDone = true;
                m_sourceSync.apcLine =
                    ok ? tr("Australian Plant Census — done: %1 plant taxa in your trees "
                            "matched.")
                             .arg(matched)
                    : error == QLatin1String("cancelled")
                        ? tr("Australian Plant Census — cancelled.")
                        : tr("Australian Plant Census — failed: %1").arg(error);
                sourceSyncPartFinished();
            });
    m_localityFetcher =
        new geo::LocalityFetcher(m_app.geocoder(), m_app.database().connectionName(), this);
    m_inatImportService =
        new inat::InatImportService(m_app.inatPhotoDownloader(), QString(), this);
    m_inatImportService->setExifWriter(&inat::writeExif);
    connect(m_inatImportService, &inat::InatImportService::progress, this,
            [this](int done, int total) {
                statusBar()->showMessage(tr("Downloading photos — %1 / %2").arg(done).arg(total));
                if (m_inatPipelineActive && !m_inatPipelineCancelled)
                    updateTaskProgress(done < total
                                           ? tr("Downloading photo %1 of %2…").arg(done + 1).arg(total)
                                           : tr("Downloaded %1 photo(s).").arg(total),
                                       done, total);
            });
    connect(m_inatImportService, &inat::InatImportService::finished, this,
            &MainWindow::onInatImportFinished);

    QTimer::singleShot(0, this, &MainWindow::showSecretsNotice);
    // Basic or Advanced: decided once, the first time (a catalogue that
    // couldn't be opened decides nothing).
    if (!m_app.settings().hasAdvancedFeaturesChoice() && m_app.database().isOpen())
        m_app.settings().setAdvancedFeatures(
            defaultAdvancedFeatures(m_app.database().connectionName(), m_app.settings()));
    m_advancedFeatures = m_app.settings().advancedFeatures();
    buildMenus();
    buildCentralWidget();
    applyCaptionFields(m_app.settings().captureCaptionFields());
    buildReferenceTreeDock();
    buildGuideDock();
    restoreLayout();
    QTimer::singleShot(0, this, &MainWindow::checkSecretsAtStart);

    connect(m_builder, &taxonomy::ProjectBuilder::progress, this,
            [this](const QString &phase, int done, int total) {
                statusBar()->showMessage(total > 0
                                             ? tr("%1 — %2 / %3").arg(phase).arg(done).arg(total)
                                             : phase);
                updateTaskProgress(phase, done, total);
            });
    connect(m_builder, &taxonomy::ProjectBuilder::confirmMoreSpecies, this,
            [this](int fetched, int total) {
                Confirm c;
                c.title = tr("Large Reference Tree");
                c.text = tr("This reference tree has reached %L1 species%2. Fetch the next %L3?")
                             .arg(fetched)
                             .arg(total > fetched ? tr(" of about %L1").arg(total) : QString())
                             .arg(5000);
                c.detail = tr("Downloading more means many more requests to iNaturalist. Stop Here keeps the "
                              "tree built so far; Refresh Reference Tree can extend it later.");
                c.accept = tr("Fetch %L1 More").arg(5000);
                c.cancel = tr("Stop Here");
                if (ConfirmDialog::ask(this, c))
                    m_builder->continueFetching();
                else
                    m_builder->stopFetching();
            });
    auto &matcher = m_app.matchService();
    connect(&matcher, &match::MatchService::started, this,
            [this] {
                m_gate.setBusy(m_matchAction, true);
                statusBar()->showMessage(
                    m_matchingDownload           ? tr("Matching the downloaded iNaturalist photos…")
                    : m_groupMatchName.isEmpty() ? tr("Matching…")
                                                 : tr("Matching against \"%1\"…").arg(m_groupMatchName));
            });
    connect(&matcher, &match::MatchService::progress, this, [this](int done, int total) {
        statusBar()->showMessage(tr("Matching %1 / %2").arg(done).arg(total));
        if (m_matchingDownload && m_inatPipelineActive && !m_inatPipelineCancelled)
            updateTaskProgress(tr("Matching the downloaded photos — %1 of %2…").arg(done).arg(total),
                               done, total);
        if (m_matchProgressActive && !m_matchCancelled)
            updateTaskProgress(
                m_groupMatchName.isEmpty()
                    ? tr("Matching photo %1 of %2…").arg(done).arg(total)
                    : tr("Matching against \"%1\" — photo %2 of %3…")
                          .arg(m_groupMatchName)
                          .arg(done)
                          .arg(total),
                done, total);
    });
    connect(&matcher, &match::MatchService::finished, this,
            [this](match::MatchEngine::Stats s) {
                endMatchProgress();   // before any Renamed Photos question
                m_gate.setBusy(m_matchAction, false);
                QTimer::singleShot(0, this, &MainWindow::updateUnmatchedHint);
                m_model->reload();
                m_taxonModel->reload();
                m_bestShotModel->reload();
                if (m_untreedModel)
                    m_untreedModel->reload();
                updateEmptyState();
                refreshCoverage();
                m_reviewPane->reload();
                updateReviewTabText();
                updateBestShotsTabText();
                // Asked once this handler (and any download pipeline's
                // progress window) has finished.
                if (!s.staleDecisions.isEmpty()) {
                    QTimer::singleShot(0, this, [this, stale = s.staleDecisions] {
                        resolveStaleDecisions(stale);
                    });
                }
                const QString group = std::exchange(m_groupMatchName, QString());
                const bool download = std::exchange(m_matchingDownload, false);
                if (download) {
                    const int named = s.ok() && !s.cancelled ? nameDownloadedPhotos() : 0;
                    finishInatPipeline(
                        !s.ok()       ? tr("Matching the downloaded photos failed: %1").arg(s.error)
                        : s.cancelled ? tr("Matching cancelled — the downloaded photos are in the "
                                           "library; run Match Library to finish matching them.")
                                      : tr("Added and matched %1 photo(s) from iNaturalist — %2 "
                                           "automatic, %3 to review.")
                                            .arg(s.captures)
                                            .arg(s.autoApplied)
                                            .arg(std::max(0, int(s.pending) - named))
                                            + (named == 0   ? QString()
                                               : named == 1 ? tr(" 1 took its species from iNaturalist.")
                                                            : tr(" %1 took their species from iNaturalist.").arg(named)));
                    return;
                }
                if (!s.ok()) {
                    statusBar()->showMessage(tr("Match failed: %1").arg(s.error), 10000);
                    return;
                }
                if (!group.isEmpty()) {
                    statusBar()->showMessage(
                        tr("Matched against \"%1\" — checked %2 unresolved photo(s): "
                           "%3 automatic, %4 to review, %5 not in this group")
                            .arg(group)
                            .arg(s.captures)
                            .arg(s.autoApplied)
                            .arg(s.pending)
                            .arg(s.outsideGroup),
                        10000);
                    return;
                }
                statusBar()->showMessage(
                    tr("Matched — %1 automatic, %2 to review, %3 unmatched")
                        .arg(s.autoApplied).arg(s.pending - s.unmatched).arg(s.unmatched)
                        + (s.everything ? tr(" (every photo checked)")
                                        : tr(" (%n photo(s) that needed it checked)", nullptr, s.captures)),
                    10000);
            });

    connect(m_builder, &taxonomy::ProjectBuilder::finished, this,
            [this](bool ok, const QString &error, int projectId) {
                const bool wasNewTree = m_builderIsNewTree;
                m_builderIsNewTree = false;
                m_newTreeAction->setEnabled(true);
                m_gate.setBusy(m_refreshTreeAction, false);
                endTaskProgress();
                if (!ok) {
                    statusBar()->showMessage(tr("Reference tree build failed: %1").arg(error),
                                             10000);
                    return;
                }
                statusBar()->showMessage(tr("Reference tree ready."), 6000);
                // A refresh that read iNaturalist's whole list can say what's gone.
                if (!wasNewTree) {
                    if (m_builder->listWasComplete()) {
                        statusBar()->showMessage(tr("Checking the tree against iNaturalist…"));
                        m_treeChanges->find(projectId, m_builder->listedTaxa());
                    } else {
                        statusBar()->showMessage(tr("Reference tree refreshed. (What's gone from it on "
                                                    "iNaturalist is checked only after a complete refresh.)"),
                                                 10000);
                    }
                }
                fetchMissingPlaceDetails();
                m_originFetcher->enqueue({projectId});
                syncAustralianSources(false, true);   // match the new taxa
                reloadProjectList();
                const int idx = m_projectCombo->findData(projectId);
                if (idx >= 0)
                    m_projectCombo->setCurrentIndex(idx);
                refreshCoverage();
                m_treeGapsChecked.remove(projectId);   // look again after the refresh
                fillTreeGaps(projectId);
                if (wasNewTree)
                    fetchInfraspecificTaxa();
                updateCommonNames(false);   // the new taxa's other names, quietly
            });

    connect(m_infraFiller, &taxonomy::InfraspecificFiller::progress, this,
            [this](int done, int total) {
                statusBar()->showMessage(
                    tr("Checking species for subspecies/varieties — %1 / %2").arg(done).arg(total));
                updateTaskProgress(tr("Checking species for subspecies/varieties…"), done, total);
            });
    connect(m_infraFiller, &taxonomy::InfraspecificFiller::finished, this,
            [this](bool ok, const QString &error, int added) {
                m_gate.setBusy(m_fetchInfraAction, false);
                endTaskProgress();
                if (!ok) {
                    statusBar()->showMessage(
                        tr("Fetching subspecies/varieties failed: %1").arg(error), 10000);
                    return;
                }
                statusBar()->showMessage(
                    added > 0 ? tr("Added %1 subspecies/varieties.").arg(added)
                             : tr("No new subspecies or varieties found."),
                    6000);
                if (added > 0) {
                    mutateTreePreservingState(
                        [this] { m_treeModel->setProject(currentProjectId()); });
                    refreshCoverage();
                }
            });

    connect(m_commonNameFetcher, &taxonomy::CommonNameFetcher::progress, this,
            [this](int done, int total) {
                if (m_commonNamesInteractive)
                    updateTaskProgress(tr("Fetching the common names of your photos' taxa — "
                                          "%L1 of %L2…")
                                           .arg(done)
                                           .arg(total),
                                       done, total);
                else if (done > 0 && done % 600 == 0)   // every couple of minutes
                    statusBar()->showMessage(
                        tr("Fetching common names in the background — %L1 of %L2 taxa")
                            .arg(done)
                            .arg(total),
                        15000);
            });
    connect(m_commonNameFetcher, &taxonomy::CommonNameFetcher::finished, this,
            [this](bool ok, const QString &error, int added) {
                const bool interactive = std::exchange(m_commonNamesInteractive, false);
                if (m_updateCommonNamesAction)
                    m_updateCommonNamesAction->setEnabled(true);
                if (interactive)
                    endTaskProgress();
                if (!ok) {
                    if (interactive && error != QLatin1String("cancelled")) {
                        Notice n;
                        n.tone = QStringLiteral("error");
                        n.text = tr("Couldn't fetch the common names: %1. Those already fetched are kept; "
                                    "Retry carries on.").arg(error);
                        n.actions = {{tr("Retry"), [this] { updateCommonNames(true); }}};
                        m_app.notices().post(n);
                    } else {
                        statusBar()->showMessage(tr("Fetching common names stopped: %1").arg(error),
                                                 8000);
                    }
                    return;
                }
                if (interactive) {
                    // Photos waiting on those names can match now; the rest of
                    // the trees' taxa follow quietly.
                    statusBar()->showMessage(tr("Added %Ln common name(s).", nullptr, added), 8000);
                    if (added > 0)
                        startMatch();
                    QTimer::singleShot(0, this, [this] { updateCommonNames(false); });
                    return;
                }
                if (added > 0)
                    statusBar()->showMessage(
                        tr("Fetched the common names of every reference tree taxon (%Ln added) — "
                           "Match Library to use them.",
                           nullptr, added),
                        15000);
            });

    connect(m_refPhotoFetcher, &taxonomy::ReferencePhotoFetcher::progress, this,
            [this](int done, int total) {
                statusBar()->showMessage(
                    tr("Fetching reference photos — %1 / %2").arg(done).arg(total));
                updateTaskProgress(tr("Fetching reference photos…"), done, total);
            });
    connect(m_refPhotoFetcher, &taxonomy::ReferencePhotoFetcher::finished, this,
            [this](bool ok, const QString &error, int updated) {
                if (m_fetchRefPhotosAction)
                    m_gate.setBusy(m_fetchRefPhotosAction, false);
                endTaskProgress();
                if (!ok) {
                    statusBar()->showMessage(
                        tr("Fetching reference photos failed: %1").arg(error), 10000);
                    return;
                }
                statusBar()->showMessage(
                    updated > 0 ? tr("Added %n reference photo(s).", nullptr, updated)
                                : tr("No new reference photos found."),
                    6000);
                if (m_refPhotoModel)
                    m_refPhotoModel->reload();
            });

    connect(&m_app.exportService(), &collection::ExportService::progress, this,
            [this](int phase, int done, int total) {
                if (m_exportCancelling)
                    return;
                QString label;
                switch (collection::ExportEngine::Phase(phase)) {
                case collection::ExportEngine::Phase::PreparingFolders:
                    label = tr("Creating folder %1 of %2…").arg(done).arg(total);
                    break;
                case collection::ExportEngine::Phase::CopyingPhotos:
                    label = (m_exportThumbnails ? tr("Making thumbnail %1 of %2…")
                                                : tr("Copying photo %1 of %2…"))
                                .arg(done)
                                .arg(total);
                    break;
                case collection::ExportEngine::Phase::CheckingCollection:
                    label = tr("Checking the collection for other files (%1 so far)…").arg(done);
                    break;
                }
                statusBar()->showMessage(label);
                updateTaskProgress(label, done, total);
            });
    connect(&m_app.exportService(), &collection::ExportService::finished, this,
            [this](collection::ExportSummary s) {
                m_gate.setBusy(m_exportTreePhotosAction, false);
                m_exportCancelling = false;
                endTaskProgress();
                if (s.cancelled) {
                    statusBar()->showMessage(
                        tr("Export cancelled after copying %n photo(s).", nullptr,
                           s.photosCopied),
                        6000);
                    return;
                }
                if (s.ok())
                    statusBar()->showMessage(tr("Export finished: %1.").arg(ExportResultDialog::counts(s)), 10000);
                if (ExportResultDialog::worthShowing(s)) {
                    ExportResultDialog dialog(s, this);
                    dialog.exec();
                }
            });

    connect(m_localityFetcher, &geo::LocalityFetcher::progress, this,
            [this](int done, int total) {
                statusBar()->showMessage(
                    tr("Fetching photo localities — %1 / %2").arg(done).arg(total));
            });
    connect(m_localityFetcher, &geo::LocalityFetcher::finished, this,
            [this](bool ok, const QString &error, int updated) {
                if (m_fetchLocalitiesAction)
                    m_fetchLocalitiesAction->setEnabled(true);
                if (!ok) {
                    statusBar()->showMessage(
                        tr("Fetching photo localities failed: %1").arg(error), 10000);
                    return;
                }
                statusBar()->showMessage(
                    updated > 0 ? tr("Looked up %n new location(s).", nullptr, updated)
                                : tr("No new photo locations to look up."),
                    6000);
                m_model->reload();
                if (m_taxonModel)
                    m_taxonModel->reload();
                if (m_bestShotModel)
                    m_bestShotModel->reload();
                reloadLifeList();
            });

    connect(m_checklistImporter, &checklist::ChecklistImporter::progress, this,
            [this](int done, int total) {
                statusBar()->showMessage(tr("Importing checklist %1 / %2").arg(done).arg(total));
                updateTaskProgress(tr("Importing checklist…"), done, total);
            });
    connect(m_checklistImporter, &checklist::ChecklistImporter::finished, this,
            [this](bool ok, const QString &error, int imported, int skipped, int unresolved) {
                m_gate.setBusy(m_importChecklistAction, false);
                endTaskProgress();
                if (!ok) {
                    statusBar()->showMessage(tr("Checklist import failed: %1").arg(error), 10000);
                    return;
                }
                const int outside = m_checklistImporter->statusesOutsideProject();
                statusBar()->showMessage(
                    tr("Checklist imported — %1 added, %2 skipped, %3 unresolved")
                            .arg(imported).arg(skipped).arg(unresolved)
                        + (outside > 0
                               ? tr(" (statuses recorded for %n skipped taxa already known "
                                    "from other trees)",
                                    nullptr, outside)
                               : QString()),
                    10000);
                m_treeModel->setProject(currentProjectId());
                m_treeView->expandToDepth(1);
                refreshCoverage();
            });

    connect(m_treeImporter, &treefile::TreeImporter::progress, this,
            [this](int done, int total) {
                updateTaskProgress(tr("Importing reference tree…"), done, total);
            });
    connect(m_treeImporter, &treefile::TreeImporter::finished, this,
            [this](bool ok, const QString &error, int projectId, int imported, int lookedUp,
                   int unresolved) {
                m_importTreeAction->setEnabled(true);
                endTaskProgress();
                if (!ok) {
                    statusBar()->showMessage(tr("Reference tree import failed: %1").arg(error),
                                             10000);
                    return;
                }
                QString message = tr("Reference tree imported — %n taxa", nullptr, imported);
                if (lookedUp > 0)
                    message += tr(", %n looked up on iNaturalist", nullptr, lookedUp);
                if (unresolved > 0)
                    message += tr(", %n not found", nullptr, unresolved);
                statusBar()->showMessage(message + QLatin1Char('.'), 10000);
                // As after a tree build: place ancestry, origins, Australian
                // statuses for the new taxa, then show it.
                fetchMissingPlaceDetails();
                m_originFetcher->enqueue({projectId});
                syncAustralianSources(false, true);
                reloadProjectList();
                const int idx = m_projectCombo->findData(projectId);
                if (idx >= 0)
                    m_projectCombo->setCurrentIndex(idx);
                refreshCoverage();
            });

    auto &lightroomImporter = m_app.lightroomImporter();
    connect(&lightroomImporter, &lightroom::LightroomImporter::progress, this,
            [this](int done, int total) {
                statusBar()->showMessage(
                    tr("Importing Lightroom keywords %1 / %2").arg(done).arg(total));
                updateTaskProgress(tr("Importing Lightroom Catalog…"), done, total);
            });
    connect(&lightroomImporter, &lightroom::LightroomImporter::finished, this,
            [this](lightroom::LightroomImportEngine::Stats stats) {
                m_gate.setBusy(m_importLightroomAction, false);
                endTaskProgress();
                if (!stats.ok()) {
                    statusBar()->showMessage(tr("Lightroom import failed: %1").arg(stats.error),
                                             10000);
                    return;
                }
                statusBar()->showMessage(
                    tr("Lightroom catalog imported — %1 photo(s) matched, %2 keyword(s) resolved")
                        .arg(stats.photosMatched)
                        .arg(stats.keywordsResolved),
                    8000);
                startMatch();
            });

    auto &scanner = m_app.scanService();
    connect(&scanner, &scan::ScanService::started, this, [this] { setScanUiRunning(true); });
    connect(&scanner, &scan::ScanService::progress, this, &MainWindow::onScanProgress);
    connect(&scanner, &scan::ScanService::finished, this, &MainWindow::onScanFinished);

    connect(&m_app.libraryWatcher(), &scan::LibraryWatcher::changeDetected, this, [this] {
        // A change mid-scan may land after the running scan passed that
        // folder, so queue a follow-up rather than ignoring it.
        requestScan();   // quietly: its progress is in the status bar
    });

    m_model->reload();
    updateEmptyState();
    reloadProjectList();
    fetchMissingPlaceDetails();
    // Introduced taxa per tree region, from iNaturalist -- quietly, in the
    // background; a checklist's origins fill in (and override) as imported.
    if (m_app.catalogueEditable())
        m_originFetcher->enqueue(m_app.taxonomyStore().projectsMissingOrigins());
    syncAustralianSources(false, false);
    // A background fetch of the trees' common names that hadn't finished
    // carries on (only once one has been started: see updateCommonNames()).
    if (QFileInfo::exists(
            taxonomy::CommonNameFetcher::recordPathFor(m_app.settings().databasePath())))
        QTimer::singleShot(20000, this, [this] { updateCommonNames(false); });

    // The first tree's refresh (queued by reloadProjectList()) runs now,
    // before the window is shown -- not on the first event-loop turn after
    // show(), where a slow refresh stalls Qt's restore of the saved window
    // layout and the main-window layout later crashes (null raise()).
    if (m_coverageRefreshQueued)
        refreshCoverageNow();
    buildCatalogueTile();
    setupSync();
    setFeatureMode(m_advancedFeatures, false);   // after setupSync(): it knows about server catalogues

    // The view you were last in -- if it's still there (iNaturalist is
    // hidden in Basic mode): after setFeatureMode(), which decides that.
    {
        const QString last = m_app.settings().lastView();
        const QList<std::pair<QString, QAction *>> views = {{QStringLiteral("tree"), m_viewTreeAction},
                                                            {QStringLiteral("library"), m_viewLibraryAction},
                                                            {QStringLiteral("review"), m_viewReviewAction},
                                                            {QStringLiteral("inat"), m_viewInatAction},
                                                            {QStringLiteral("plan"), m_viewPlanAction},
                                                            {QStringLiteral("stats"), m_viewStatsAction},
                                                            {QStringLiteral("organise"), m_viewOrganiseAction}};
        for (const auto &[key, action] : views)
            if (key == last && action->isVisible())
                action->setChecked(true);
        m_startViewChosen = true;
    }

    // What the actions need: a tree, no scan running, photos. Re-checked as
    // those change, so an action that can't work is grey and says why.
    for (QAbstractItemModel *m : {static_cast<QAbstractItemModel *>(m_projectCombo->model()),
                                  static_cast<QAbstractItemModel *>(m_model)}) {
        connect(m, &QAbstractItemModel::rowsInserted, this, &MainWindow::updateActionAvailability);
        connect(m, &QAbstractItemModel::rowsRemoved, this, &MainWindow::updateActionAvailability);
        connect(m, &QAbstractItemModel::modelReset, this, &MainWindow::updateActionAvailability);
    }
    connect(m_projectCombo, &QComboBox::currentIndexChanged, this, &MainWindow::updateActionAvailability);
    updateActionAvailability();

    // New to PhotoLife (no library or no tree yet): the Getting Started
    // guide opens by itself -- whatever the saved window layout says.
    if (m_app.settings().guideShowAtStartup() && GettingStartedPanel::basicsMissing(guideState()))
        showGuide();
}

void MainWindow::showPhotoOfTheDay(bool atStartup)
{
    if (atStartup && !m_app.settings().photoOfDayAtStartup())
        return;
    const Settings &settings = m_app.settings();
    const catalogue::PhotoOfTheDay::State state{settings.photoOfDayDate(), settings.photoOfDayCaptureId(),
                                                settings.photoOfDayShown()};
    const std::optional<catalogue::PhotoOfTheDay::Pick> pick = catalogue::PhotoOfTheDay::choose(
        m_app.database().connectionName(), QDate::currentDate(), state,
        [](const QString &path) { return !CaptureDelegate::isOnlineOnly(path) && QFileInfo::exists(path); });
    if (!pick) {
        if (!atStartup)
            m_app.notices().muted(tr("There's no photo of the day to show yet: it's chosen from your library's "
                                     "identified photos (best shots first) whose files are on this computer."));
        return;
    }
    m_app.settings().setPhotoOfDay(pick->state.day, pick->state.captureId, pick->state.shown);
    auto *dialog = new PhotoOfTheDayDialog(m_app, *pick, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &PhotoOfTheDayDialog::showInLibrary, this, &MainWindow::showCaptureInLibrary);
    dialog->open();
}

void MainWindow::showCaptureInLibrary(int captureId)
{
    m_viewLibraryAction->setChecked(true);
    for (int r = 0; r < m_model->rowCount(); ++r) {
        const QModelIndex idx = m_model->index(r, 0);
        if (idx.data(model::CaptureListModel::IdRole).toInt() != captureId)
            continue;
        m_photoStack->setCurrentWidget(m_grid);
        m_grid->clearSelection();
        m_grid->setCurrentIndex(idx);
        m_grid->scrollTo(idx, QAbstractItemView::PositionAtCenter);
        m_grid->setFocus();
        return;
    }
    statusBar()->showMessage(tr("That photo isn't among those All Library Photos is showing now."), 8000);
}

bool MainWindow::hasAustralianTree() const
{
    auto &store = m_app.taxonomyStore();
    std::optional<taxonomy::Place> australia = store.placeByInatId(6744);
    if (!australia) {
        australia = taxonomy::Place{};
        australia->inatId = 6744;
    }
    QSqlQuery q(QSqlDatabase::database(m_app.database().connectionName(), false));
    if (!q.exec(QStringLiteral("SELECT DISTINCT place_inat_id FROM project "
                               "WHERE place_inat_id IS NOT NULL")))
        return false;
    while (q.next()) {
        taxonomy::Place place;
        if (const auto cached = store.placeByInatId(q.value(0).toLongLong()))
            place = *cached;
        place.inatId = q.value(0).toLongLong();
        if (taxonomy::TaxonomyStore::placeWithin(place, *australia))
            return true;
    }
    return false;
}

void MainWindow::updateAustralianSourcesNow()
{
    if (!ensureCanEdit())
        return;
    if (m_sourceSync.active)
        return;
    m_sourceSync = {};
    m_sourceSync.active = true;
    m_sourceSync.alaLine = tr("Atlas of Living Australia — finding the conservation lists…");
    m_sourceSync.apcLine = tr("Australian Plant Census — starting…");
    beginTaskProgress(tr("Updating Threatened & Introduced Status"), [this] {
        m_alaSync->cancel();
        m_apcSync->cancel();
        showTaskCancelling(tr("Cancelling…"));
    });
    updateSourceSyncProgress();
    // Either may already be running in the background; the window then
    // just follows it to the end.
    syncAustralianSources(true, false);
}

void MainWindow::updateSourceSyncProgress()
{
    if (!m_sourceSync.active)
        return;
    const double ala = m_sourceSync.alaDone ? 1.0
                       : m_sourceSync.alaCount > 0
                           ? double(m_sourceSync.alaIndex) / m_sourceSync.alaCount
                           : 0.0;
    const double apc = m_sourceSync.apcDone ? 1.0 : m_sourceSync.apcFraction;
    updateTaskProgress(m_sourceSync.alaLine + QLatin1Char('\n') + m_sourceSync.apcLine,
                       int(std::lround((ala + apc) * 500.0)), 1000);
}

void MainWindow::sourceSyncPartFinished()
{
    if (!m_sourceSync.active)
        return;   // a quiet background refresh
    updateSourceSyncProgress();
    if (!m_sourceSync.alaDone || !m_sourceSync.apcDone)
        return;
    m_sourceSync.active = false;
    endTaskProgress();
    statusBar()->showMessage(m_sourceSync.alaLine + QStringLiteral("  ") + m_sourceSync.apcLine,
                             15000);
}

void MainWindow::syncAustralianSources(bool force, bool rematchOnly)
{
    if (!m_app.catalogueEditable())
        return;   // a read-only shared copy: its editor keeps these current
    // ALA's state/national conservation lists and the APC's per-state plant
    // origins only mean anything for trees in Australia -- and the APC file
    // is ~100 MB, so don't fetch either for anyone without one.
    if (!force && !hasAustralianTree())
        return;
    auto due = [this](const QString &source) {
        const QDateTime last = m_app.settings().sourceSyncedAt(source);
        return !last.isValid() || last.daysTo(QDateTime::currentDateTime()) > 30;
    };
    // Unless forced, both re-match from their kept downloads when those are
    // recent enough -- so a new tree, or a catalogue that hasn't synced
    // these yet, doesn't download them all again.
    if (force || rematchOnly || due(QStringLiteral("ala")))
        m_alaSync->start(force);
    if (force || rematchOnly || due(QStringLiteral("apc")))
        m_apcSync->start(force);
}

MainWindow::~MainWindow() = default;

void MainWindow::fetchMissingPlaceDetails()
{
    // Which regions lie within which decides where a region's conservation
    // statuses count (see computeCoverage), and a region's outline is drawn
    // on the map and bounds its locality filter. Trees built before those
    // were recorded, or from a place search that didn't return them, get
    // them here -- quietly, in the background; bounding boxes stand in until
    // they arrive.
    if (!m_app.catalogueEditable())
        return;   // a read-only shared copy: its editor fetches these
    auto &store = m_app.taxonomyStore();
    QList<qint64> ids = store.projectPlacesMissingAncestry();
    for (qint64 id : store.projectPlacesMissingGeometry()) {
        if (!ids.contains(id))
            ids.append(id);
    }
    for (qsizetype i = 0; i < ids.size(); i += 30) {
        m_app.inatBackground().fetchPlaces(ids.mid(i, 30), [this, self = QPointer<MainWindow>(this)](net::Outcome<QList<taxonomy::Place>> out) {
            if (!self)
                return;   // gone while the request was out
            if (!out.ok())
                return;   // offline: try again next launch
            auto &store = m_app.taxonomyStore();
            bool changed = false;
            for (const taxonomy::Place &p : std::as_const(out.value)) {
                // Keeps whichever of the two was already known.
                changed = store.upsertPlace(p) || changed;
                if (p.ancestorIds.isEmpty())
                    store.markPlaceAncestryUnavailable(p.inatId);
                if (p.geometryGeoJson.isEmpty())
                    store.markPlaceGeometryUnavailable(p.inatId);
            }
            if (changed)
                refreshCoverage();
        });
    }
}

void MainWindow::buildMenus()
{
    QMenu *fileMenu = menuBar()->addMenu(tr("&File"));
    QMenu *libraryMenu = menuBar()->addMenu(tr("&Library"));
    QMenu *treeMenu = menuBar()->addMenu(tr("&Reference Tree"));
    QMenu *matchingMenu = menuBar()->addMenu(tr("&Matching"));
    QMenu *inatMenu = menuBar()->addMenu(tr("i&Naturalist Tools"));
    QMenu *organiseMenu = menuBar()->addMenu(tr("&Organise"));
    m_viewMenu = menuBar()->addMenu(tr("&View"));
    m_serverMenu = menuBar()->addMenu(tr("&Server"));
    QMenu *helpMenu = menuBar()->addMenu(tr("&Help"));

    buildFileMenu(fileMenu);
    buildLibraryMenu(libraryMenu);
    buildReferenceTreeMenu(treeMenu);
    buildViewMenu();                  // must precede buildMatchingMenu(): creates m_viewReviewAction
    buildMatchingMenu(matchingMenu);  // reuses m_matchAction + m_viewReviewAction
    buildInatMenu(inatMenu);          // after buildViewMenu(): switches via m_viewInatAction
    buildOrganiseMenu(organiseMenu);  // likewise, via m_viewOrganiseAction
    buildHelpMenu(helpMenu);
    buildServerMenu(m_serverMenu);
    buildToolBar();                   // last: reuses actions from every menu above + m_filterCombo
    buildNavRail();                   // the view actions, on the left edge
    // The catalogue tile's dot colour comes from the theme: again when it changes.
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, &MainWindow::updateCatalogueTile);

    // A local SQLite file doesn't have a meaningful "connected" state, so
    // this only appears for a shared Postgres catalogue -- and it checks
    // Database::backendFor() (what's actually open), not Settings, since
    // that's what the indicator needs to be honest about.
    if (Database::backendFor(m_app.database().connectionName())
        == CatalogueDescriptor::Backend::Postgres) {
        // Shown by the catalogue tile at the rail's foot: its dot and tooltip.
        const CatalogueDescriptor descriptor = m_app.settings().catalogueDescriptor();
        m_pgTarget = QStringLiteral("%1@%2:%3/%4")
                         .arg(descriptor.pgUser, descriptor.pgHost)
                         .arg(descriptor.pgPort)
                         .arg(descriptor.pgDbName);

        m_pgMonitor = new PostgresConnectionMonitor(m_app.database().connectionName(), this);
        connect(m_pgMonitor, &PostgresConnectionMonitor::connectedChanged, this, [this](bool connected) {
            m_pgConnected = connected;
            updateCatalogueTile();
            if (m_navRail)   // on a Postgres catalogue the tile shows, Basic or not
                m_navRail->setCatalogueVisible(true);
        });
        m_pgMonitor->start();
    }
}

void MainWindow::buildFileMenu(QMenu *fileMenu)
{
    // Catalogues: the Local one and any Server ones -- completely separate.
    QMenu *switchMenu = fileMenu->addMenu(tr("Switch &Catalogue"));
    m_switchCatalogueAction = switchMenu->menuAction();
    connect(switchMenu, &QMenu::aboutToShow, this, [this, switchMenu] {
        switchMenu->clear();
        const QString active = m_app.settings().activeProfile().id;
        for (const Settings::CatalogueProfile &p : m_app.settings().profiles()) {
            QAction *a = switchMenu->addAction(p.server ? tr("Server: %1").arg(p.name) : p.name);
            a->setCheckable(true);
            a->setChecked(p.id == active);
            connect(a, &QAction::triggered, this, [this, id = p.id] { switchToCatalogue(id); });
        }
    });
    m_manageCataloguesAction =
        fileMenu->addAction(tr("&Manage Catalogues…"), this, &MainWindow::showCatalogueSettings);
    fileMenu->addSeparator();
    fileMenu->addAction(tr("&Getting Started…"), this, [this] { showGuide(); })
        ->setToolTip(tr("A step-by-step guide to setting up PhotoLife"));
    QAction *settings = fileMenu->addAction(tr("&Settings…"), this, [this] { showSettings(); });
    settings->setObjectName(QStringLiteral("settingsAction"));
    settings->setShortcut(QKeySequence(QStringLiteral("Ctrl+,")));
    settings->setMenuRole(QAction::PreferencesRole);
    settings->setToolTip(tr("Basic or Advanced features, what opens at start-up, the appearance, and "
                            "the ranks the trees show"));


    fileMenu->addSeparator();
    QAction *quit = fileMenu->addAction(tr("E&xit"), this, &QWidget::close);
    quit->setShortcut(QKeySequence::Quit);
    quit->setMenuRole(QAction::QuitRole);
}

void MainWindow::buildLibraryMenu(QMenu *libraryMenu)
{
    m_addFolderAction = libraryMenu->addAction(tr("&Add Folder to Library…"),
                                               this, &MainWindow::addWatchedFolder);
    m_addFolderAction->setShortcut(QKeySequence::Open);

    m_manageFoldersAction = libraryMenu->addAction(tr("&Manage Library Folders…"),
                                                   this, &MainWindow::manageLibraryFolders);

    m_importLightroomAction = advanced(libraryMenu->addAction(tr("Import &Lightroom Catalog…"),
                                                              this, &MainWindow::importLightroom));

    // Where the catalogue is backed up before an upgrade changes it.
    QAction *backupFolder = libraryMenu->addAction(tr("Catalogue &Backup Folder…"), this, [this] {
        Settings &settings = m_app.settings();
        const QString fallback =
            QDir(QFileInfo(settings.databasePath()).absolutePath()).filePath(QStringLiteral("backups"));
        const QString current = settings.catalogueBackupFolder();
        const QString shown = current.isEmpty() ? fallback : current;
        const int kept = int(catalogueBackups(shown).size());
        Notice n;
        n.tone = QStringLiteral("muted");
        n.key = QStringLiteral("catalogue-backups");
        n.timeoutMs = 20000;
        n.text = tr("Before a new version upgrades the catalogue, it's backed up in %1: %n backup(s) there now, "
                    "the last 10 kept.%2",
                    nullptr, kept)
                     .arg(QDir::toNativeSeparators(shown),
                          current.isEmpty() ? QStringLiteral(" ") + tr("(Not chosen yet: you'll be asked at the next upgrade.)")
                                            : QString());
        if (QFileInfo(shown).isDir())
            n.actions << NoticeAction{tr("Show Folder"), [shown] { QDesktopServices::openUrl(QUrl::fromLocalFile(shown)); }};
        n.actions << NoticeAction{tr("Change…"), [this, shown] {
            const QString chosen = QFileDialog::getExistingDirectory(this, tr("Folder for Catalogue Backups"), shown);
            if (!chosen.isEmpty()) {
                m_app.settings().setCatalogueBackupFolder(chosen);
                m_app.notices().ok(tr("Catalogue backups go in %1 from now on.").arg(QDir::toNativeSeparators(chosen)),
                                   QStringLiteral("catalogue-backups"));
            }
        }};
        m_app.notices().post(n);
    });
    advanced(backupFolder);

    libraryMenu->addSeparator();
    m_scanAction = libraryMenu->addAction(tr("&Rescan Library"), this, &MainWindow::startScan);
    m_scanAction->setShortcut(QKeySequence::Refresh);

    m_cancelAction = libraryMenu->addAction(tr("&Stop Scan"),
                                            &m_app.scanService(), &scan::ScanService::cancel);
    m_cancelAction->setEnabled(false);

    libraryMenu->addSeparator();
    m_fixRawAction = advanced(libraryMenu->addAction(tr("Fix RAW Photo &Locations…"), this,
                                                     &MainWindow::fixRawGeolocation));
    libraryMenu->addAction(tr("Find &Duplicate Photos…"), this, [this] {
        if (!m_app.database().isOpen())
            return;
        QApplication::setOverrideCursor(Qt::WaitCursor);
        QString error;
        int stale = 0;
        // Kept online by photo sync counts as there; otherwise it must be on disk.
        const QList<catalogue::DuplicateGroup> groups = catalogue::findDuplicates(
            m_app.database().connectionName(), &error,
            [](const QString &path) { return CaptureDelegate::isOnlineOnly(path) || QFileInfo::exists(path); },
            &stale);
        QApplication::restoreOverrideCursor();
        if (!error.isEmpty()) {
            m_app.notices().error(tr("The library couldn't be searched for duplicates: %1").arg(error));
            return;
        }
        DuplicatesDialog dialog(groups, stale, this);
        dialog.exec();
    });
    m_fetchLocalitiesAction = advanced(libraryMenu->addAction(tr("Fetch Photo &Localities"),
                                                              this, &MainWindow::fetchPhotoLocalities));
    m_removeMissingAction = libraryMenu->addAction(tr("&Missing Photos…"), this, [this] { missingPhotos(); });
    m_removeMissingAction->setToolTip(tr("Photos whose files were moved, renamed or deleted outside PhotoLife: "
                                         "look for them and re-link them, or remove them from PhotoLife"));
    libraryMenu->setToolTipsVisible(true);   // the greyed-out actions say why
}

void MainWindow::buildReferenceTreeMenu(QMenu *treeMenu)
{
    // m_projectCombo (in the Reference Trees dock) stays the persistent
    // selector for which tree/project is active; every action here operates
    // on whatever tree currentProjectId() currently returns.
    m_newTreeAction = treeMenu->addAction(tr("&New Reference Tree…"),
                                          this, &MainWindow::newReferenceTree);
    m_deleteTreeAction = treeMenu->addAction(tr("&Delete Reference Tree…"),
                                             this, &MainWindow::deleteReferenceTree);
    m_importTreeAction = advanced(treeMenu->addAction(tr("I&mport Reference Tree…"),
                                                      this, &MainWindow::importReferenceTree));
    m_exportTreeAction = advanced(treeMenu->addAction(tr("E&xport Reference Tree…"), this,
                                                      &MainWindow::exportReferenceTree));

    treeMenu->addSeparator();
    m_refreshTreeAction = treeMenu->addAction(tr("Re&fresh Reference Tree"),
                                              this, &MainWindow::refreshReferenceTree);
    m_addTaxonAction = treeMenu->addAction(tr("&Add Taxon to Reference Tree…"),
                                           this, &MainWindow::addTaxonToReferenceTree);
    m_fetchInfraAction = advanced(treeMenu->addAction(tr("Fetch &Subspecies/Varieties…"),
                                                      this, &MainWindow::fetchInfraspecificTaxa));
    m_importChecklistAction = advanced(treeMenu->addAction(tr("&Import Checklist…"),
                                                           this, &MainWindow::importChecklist));

    treeMenu->addSeparator();
    m_fetchRefPhotosAction = advanced(treeMenu->addAction(tr("Fetch Reference &Photos"),
                                                          this, &MainWindow::fetchReferencePhotos));
    m_updateCommonNamesAction = advanced(treeMenu->addAction(tr("Update &Common Names"), this,
                                                             [this] { updateCommonNames(true); }));
    m_updateCommonNamesAction->setToolTip(
        tr("Fetches every English common name iNaturalist has — not just its preferred one — "
           "for the taxa your photos are matched to (a few minutes), matches the library again, "
           "then fetches the rest of your trees' taxa in the background. New trees get theirs "
           "by themselves."));
    treeMenu->setToolTipsVisible(true);
    QAction *updateStatuses = treeMenu->addAction(
        tr("Update Threatened && Introduced Status (Australia)"), this,
        &MainWindow::updateAustralianSourcesNow);
    advanced(updateStatuses);
    updateStatuses->setToolTip(
        tr("Re-downloads each state's and the national (EPBC) conservation lists from the "
           "Atlas of Living Australia, and native/introduced status by state for plants from "
           "the Australian Plant Census (about 100 MB). Both also refresh by themselves "
           "about monthly."));

    treeMenu->addSeparator();
    m_exportTreePhotosAction = treeMenu->addAction(tr("&Export Photo Collection…"),
                                                   this, &MainWindow::exportReferenceTreePhotos);
    m_contactSheetAction = treeMenu->addAction(tr("Export Reference Photo &Contact Sheet (PDF)…"), this,
                                               &MainWindow::exportReferenceContactSheet);
}

void MainWindow::buildViewMenu()
{
    m_viewMenu->setToolTipsVisible(true);   // so the Display submenu's tooltip shows

    m_viewModeGroup = new QActionGroup(this);
    m_viewModeGroup->setExclusive(true);

    m_viewTreeAction = m_viewMenu->addAction(tr("&Reference Tree"));
    m_viewTreeAction->setCheckable(true);
    m_viewTreeAction->setObjectName(QStringLiteral("viewTreeAction"));
    m_viewModeGroup->addAction(m_viewTreeAction);

    m_viewLibraryAction = m_viewMenu->addAction(tr("&All Library Photos"));
    m_viewLibraryAction->setCheckable(true);
    m_viewLibraryAction->setObjectName(QStringLiteral("viewLibraryAction"));
    m_viewModeGroup->addAction(m_viewLibraryAction);

    m_viewReviewAction = m_viewMenu->addAction(tr("&Review Unmatched"));
    m_viewReviewAction->setCheckable(true);
    m_viewReviewAction->setObjectName(QStringLiteral("viewReviewAction"));
    m_viewModeGroup->addAction(m_viewReviewAction);

    // Review's other tab, straight there.
    m_viewNotInTreeAction = advanced(m_viewMenu->addAction(tr("Photos &Not in a Tree")));
    m_viewNotInTreeAction->setObjectName(QStringLiteral("viewNotInTreeAction"));
    m_viewNotInTreeAction->setToolTip(tr("Review: photos matched to taxa your reference trees don't list"));
    connect(m_viewNotInTreeAction, &QAction::triggered, this, [this] {
        m_viewReviewAction->setChecked(true);
        if (m_reviewTabs)
            m_reviewTabs->setCurrentWidget(m_untreedPage);
    });

    m_viewInatAction = advanced(m_viewMenu->addAction(tr("&iNaturalist")));
    m_viewInatAction->setCheckable(true);
    m_viewInatAction->setObjectName(QStringLiteral("viewInatAction"));
    m_viewModeGroup->addAction(m_viewInatAction);

    m_viewPlanAction = advanced(m_viewMenu->addAction(tr("&Trip Planner")));
    m_viewPlanAction->setCheckable(true);
    m_viewPlanAction->setObjectName(QStringLiteral("viewPlanAction"));
    m_viewPlanAction->setToolTip(tr("Plan a trip: what you could photograph at a place, on your dates"));
    m_viewModeGroup->addAction(m_viewPlanAction);

    m_viewStatsAction = m_viewMenu->addAction(tr("&Stats"));
    m_viewStatsAction->setCheckable(true);
    m_viewStatsAction->setObjectName(QStringLiteral("viewStatsAction"));
    m_viewStatsAction->setToolTip(tr("Your photography as a whole: species, years, places and iNaturalist"));
    m_viewModeGroup->addAction(m_viewStatsAction);

    m_viewOrganiseAction = m_viewMenu->addAction(tr("&Organise New Photos"));
    m_viewOrganiseAction->setCheckable(true);
    m_viewOrganiseAction->setObjectName(QStringLiteral("viewOrganiseAction"));
    m_viewModeGroup->addAction(m_viewOrganiseAction);

    m_viewMenu->addSeparator();
    auto *fullScreen = m_viewMenu->addAction(tr("&Full Screen"));
    fullScreen->setCheckable(true);
    fullScreen->setShortcut(QKeySequence(Qt::Key_F11));
    fullScreen->setToolTip(tr("Fill the screen with PhotoLife (F11 again to go back)"));
    connect(fullScreen, &QAction::triggered, this, [this, fullScreen] {
        const bool on = !isFullScreen();
        on ? showFullScreen() : showNormal();
        fullScreen->setChecked(on);
    });
    // In step however it changed (the window manager's own control too).
    connect(m_viewMenu, &QMenu::aboutToShow, fullScreen, [this, fullScreen] { fullScreen->setChecked(isFullScreen()); });

    m_viewMenu->addAction(tr("Nature &Photo of the Day…"), this, [this] { showPhotoOfTheDay(false); });
    auto *photoAtStartup = m_viewMenu->addAction(tr("Show Photo of the Day at Start-up"));
    photoAtStartup->setCheckable(true);
    photoAtStartup->setToolTip(tr("A photo from your library, best shots first, pops up when PhotoLife opens: "
                                  "a new one each day."));
    connect(photoAtStartup, &QAction::toggled, this, [this](bool on) { m_app.settings().setPhotoOfDayAtStartup(on); });
    connect(m_viewMenu, &QMenu::aboutToShow, photoAtStartup, [this, photoAtStartup] {
        const QSignalBlocker block(photoAtStartup);
        photoAtStartup->setChecked(m_app.settings().photoOfDayAtStartup());
    });

    auto *displayMenu = m_viewMenu->addMenu(tr("&Display…"));
    displayMenu->menuAction()->setToolTip(
        tr("Choose what to show under each photo, in the Photos of Tree Selection "
           "and All Library Photos grids"));

    struct FieldOption { int bit; QString label; };
    const QList<FieldOption> fieldOptions = {
        {model::CaptureListModel::CaptionName, tr("Name")},
        {model::CaptureListModel::CaptionTaxon, tr("Matched Taxon")},
        {model::CaptureListModel::CaptionDate, tr("Date Taken")},
        {model::CaptureListModel::CaptionFilename, tr("Filename")},
        {model::CaptureListModel::CaptionLocality, tr("Locality")},
        {model::CaptureListModel::CaptionFileType, tr("File Type")},
    };
    const int initialFields = m_app.settings().captureCaptionFields();
    for (const FieldOption &opt : fieldOptions) {
        auto *box = new QCheckBox(opt.label, displayMenu);
        box->setChecked(initialFields & opt.bit);
        connect(box, &QCheckBox::toggled, this, [this, bit = opt.bit](bool on) {
            int fields = m_app.settings().captureCaptionFields();
            fields = on ? (fields | bit) : (fields & ~bit);
            applyCaptionFields(fields);
        });
        auto *action = new QWidgetAction(displayMenu);
        action->setDefaultWidget(box);
        displayMenu->addAction(action);
    }
    // The matched taxon shows both its names: which comes first (the
    // scientific one is in italics either way). Radio buttons, as the
    // fields are tick boxes: the menu stays open.
    displayMenu->addSection(tr("Matched taxon"));
    auto *namesOrder = new QButtonGroup(displayMenu);
    for (const auto &[commonFirst, label] : {std::pair{false, tr("Scientific Name First")},
                                             std::pair{true, tr("Common Name First")}}) {
        auto *radio = new QRadioButton(label, displayMenu);
        radio->setObjectName(commonFirst ? QStringLiteral("commonNameFirst") : QStringLiteral("scientificNameFirst"));
        radio->setToolTip(commonFirst ? tr("Little Raven \u00b7 Corvus mellori") : tr("Corvus mellori \u00b7 Little Raven"));
        radio->setChecked(m_app.settings().commonNameFirst() == commonFirst);
        namesOrder->addButton(radio);
        connect(radio, &QRadioButton::toggled, this, [this, commonFirst](bool on) {
            if (on)
                setCommonNameFirst(commonFirst);
        });
        auto *action = new QWidgetAction(displayMenu);
        action->setDefaultWidget(radio);
        displayMenu->addAction(action);
    }

    m_viewMenu->addSeparator();
    QAction *showLocality = m_viewMenu->addAction(tr("Show Tree &Locality on Map"));
    showLocality->setCheckable(true);
    showLocality->setChecked(m_app.settings().showMapLocality());
    showLocality->setToolTip(tr("Outline the active reference tree's region on the map."));
    connect(showLocality, &QAction::toggled, this, [this](bool on) {
        m_app.settings().setShowMapLocality(on);
        if (m_mapView)
            m_mapView->setShowLocality(on);
    });

    // View > Theme: System, Light or Dark (the rest is in Appearance...).
    QMenu *themeMenu = m_viewMenu->addMenu(tr("&Theme"));
    auto *themeGroup = new QActionGroup(themeMenu);
    themeGroup->setExclusive(true);
    QAction *systemTheme = themeMenu->addAction(tr("Same as the &System"));
    QAction *lightTheme = themeMenu->addAction(tr("&Light"));
    m_darkModeAction = themeMenu->addAction(tr("&Dark"));
    m_darkModeAction->setObjectName(QStringLiteral("darkModeAction"));
    const QList<std::pair<QAction *, ThemeMode>> themeModes = {
        {systemTheme, ThemeMode::System}, {lightTheme, ThemeMode::Light}, {m_darkModeAction, ThemeMode::Dark}};
    for (const auto &[action, mode] : themeModes) {
        action->setCheckable(true);
        themeGroup->addAction(action);
        connect(action, &QAction::triggered, this, [this, mode = mode] {
            AppearancePrefs p = ThemeManager::instance().prefs();
            p.themeMode = mode;
            AppearancePage::commit(m_app.settings(), p);
        });
    }
    const auto checkThemeMode = [themeModes] {
        const ThemeMode now = ThemeManager::instance().prefs().themeMode;
        for (const auto &[action, mode] : themeModes)
            action->setChecked(mode == now);
    };
    checkThemeMode();
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, checkThemeMode);

    QAction *appearance = m_viewMenu->addAction(tr("&Appearance…"));
    appearance->setObjectName(QStringLiteral("appearanceAction"));
    appearance->setToolTip(tr("Theme, accent colour, spacing, text size and the photo background"));
    connect(appearance, &QAction::triggered, this,
            [this] { showSettings(int(SettingsDialog::Page::Appearance)); });

    m_viewMenu->addSeparator();
    m_advancedFeaturesAction = m_viewMenu->addAction(tr("Ad&vanced Features"));
    m_advancedFeaturesAction->setCheckable(true);
    m_advancedFeaturesAction->setObjectName(QStringLiteral("advancedFeaturesAction"));
    m_advancedFeaturesAction->setChecked(m_advancedFeatures);
    m_advancedFeaturesAction->setToolTip(
        tr("Show every feature: the iNaturalist tools, server catalogues, Identify and more tools for "
           "reference trees and the library. Off, PhotoLife shows only the basic ones; nothing is lost "
           "either way."));
    connect(m_advancedFeaturesAction, &QAction::toggled, this, [this](bool on) { setFeatureMode(on, true); });
}

void MainWindow::buildMatchingMenu(QMenu *matchingMenu)
{
    m_matchAction = matchingMenu->addAction(tr("&Match Library"), this, [this] { startMatch(false); });
    m_matchAction->setToolTip(tr("Matches the photos that need it: new, unresolved, matched above species, or "
                                 "renamed or moved since -- every photo when your trees have changed."));
    m_rematchAllAction =
        advanced(matchingMenu->addAction(tr("Re-match &Everything"), this, [this] { startMatch(true); }));
    m_rematchAllAction->setToolTip(tr("Looks at every photo again, as Match Library did before it learned to skip "
                                      "the ones that can't have changed. Slower."));
    matchingMenu->setToolTipsVisible(true);
    connect(m_matchAction, &QAction::enabledChanged, m_rematchAllAction, &QAction::setEnabled);

    matchingMenu->addSeparator();
    // Same QAction as View's radio group -- Qt keeps both menus' copies in
    // sync (checked state, QActionGroup exclusivity) since they're one object.
    matchingMenu->addAction(m_viewReviewAction);
    QAction *learned = matchingMenu->addAction(tr("&Learned Names…"), this,
                                               [this] { showSettings(int(SettingsDialog::Page::LearnedNames)); });
    learned->setToolTip(tr("Opens Settings at Learned Names: the corrections PhotoLife has learned in Review."));
    advanced(learned);
}

void MainWindow::buildOrganiseMenu(QMenu *menu)
{
    // Like buildInatMenu(): m_organiseView is built later, in buildCentralWidget().
    // Back to the folder being organised, as it was left -- or, after a restart,
    // the last one opened (its names and rejects are saved in the folder).
    QAction *resume = menu->addAction(tr("&Continue Organising"), this, [this] {
        m_viewOrganiseAction->setChecked(true);
        if (m_organiseView->folder().isEmpty()) {
            const QString last = m_app.settings().organiseFolder();
            if (!last.isEmpty() && QFileInfo(last).isDir())
                m_organiseView->openFolder(last);
        }
    });
    resume->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O));
    connect(menu, &QMenu::aboutToShow, this, [this, resume] {
        QString folder = m_organiseView ? m_organiseView->folder() : QString();
        if (folder.isEmpty())
            folder = m_app.settings().organiseFolder();
        const bool there = !folder.isEmpty() && QFileInfo(folder).isDir();
        resume->setEnabled(there);
        resume->setText(there ? tr("&Continue Organising \u201c%1\u201d").arg(QFileInfo(folder).fileName())
                              : tr("&Continue Organising"));
        resume->setToolTip(there ? QDir::toNativeSeparators(folder)
                                 : tr("No download folder has been opened yet."));
    });
    menu->setToolTipsVisible(true);
    menu->addSeparator();
    menu->addAction(tr("&Open Download Folder…"), this, [this] {
        m_viewOrganiseAction->setChecked(true);
        m_organiseView->chooseFolder();
    });
    menu->addAction(tr("Organise into &Folders…"), this, [this] {
        m_viewOrganiseAction->setChecked(true);
        m_organiseView->commit();
    });
    menu->addAction(tr("&Undo Organise…"), this, [this] {
        m_viewOrganiseAction->setChecked(true);
        m_organiseView->undoLast();
    });
    // The folder being organised: Unsorted (one photo per run catalogued) or not.
    menu->addSeparator();
    QAction *unsorted = advanced(menu->addAction(tr("Mark This Folder Unsorted")));
    unsorted->setToolTip(tr("Unculled runs of shots: one photo of each run is kept in the catalogue (so its species "
                            "count), the others only remembered. Library → Manage Library Folders lists them."));
    connect(unsorted, &QAction::triggered, this, [this] {
        const QString folder = m_organiseView ? QDir::cleanPath(m_organiseView->folder()) : QString();
        if (folder.isEmpty() || !ensureCanEdit())
            return;
        const QString conn = m_app.database().connectionName();
        if (scan::Unsorted::contains(scan::Unsorted::folders(conn), folder)) {
            Confirm c;
            c.title = tr("Mark This Folder Sorted");
            c.text = tr("Catalogue (and match) every photo in \u201c%1\u201d again?")
                         .arg(QDir::toNativeSeparators(folder));
            c.accept = tr("Mark Sorted");
            if (!ConfirmDialog::ask(this, c))
                return;
            scan::Unsorted::unmark(conn, folder);
            addFolderAndMatch(folder, {});
            return;
        }
        Confirm c;
        c.title = tr("Mark This Folder Unsorted");
        c.text = tr("Mark \u201c%1\u201d Unsorted?").arg(QDir::toNativeSeparators(folder));
        c.detail = tr("One photo per run of shots stays in the catalogue; the others are only remembered (photos "
                      "you've named, starred, uploaded or marked are kept). No file is changed.");
        c.accept = tr("Mark Unsorted");
        if (!ConfirmDialog::ask(this, c))
            return;
        const scan::Unsorted::ThinResult r = scan::Unsorted::mark(conn, folder);
        if (!r.ok) {
            m_app.notices().error(tr("Couldn't mark the folder unsorted: %1").arg(r.error));
            return;
        }
        m_model->reload();
        m_taxonModel->reload();
        refreshCoverage();
        statusBar()->showMessage(tr("%1 photos in %2 runs: %3 kept in the catalogue, %4 only remembered.")
                                     .arg(r.photos).arg(r.runs).arg(r.kept).arg(r.removed),
                                 10000);
    });
    connect(menu, &QMenu::aboutToShow, this, [this, unsorted] {
        const QString folder = m_organiseView ? QDir::cleanPath(m_organiseView->folder()) : QString();
        const bool marked = !folder.isEmpty()
                            && scan::Unsorted::contains(scan::Unsorted::folders(m_app.database().connectionName()), folder);
        unsorted->setEnabled(!folder.isEmpty() && folder != QStringLiteral("."));
        unsorted->setText(marked ? tr("Mark This Folder Sorted") : tr("Mark This Folder Unsorted"));
    });
}

void MainWindow::buildInatMenu(QMenu *inatMenu)
{
    advanced(inatMenu->menuAction());
    // These just bring up the iNaturalist view -- m_inatView itself is only
    // built later, in buildCentralWidget(), hence the lambdas.
    inatMenu->addAction(tr("&Download My Observations"), this, [this] {
        m_viewInatAction->setChecked(true);
        m_inatView->showDownloadPage();
    });

    inatMenu->addAction(tr("&Compare Species with Trees"), this, [this] {
        m_viewInatAction->setChecked(true);
        m_inatView->showComparePage();
    });

    inatMenu->addAction(tr("&Upload Observations"), this, [this] {
        m_viewInatAction->setChecked(true);
        m_inatView->showUploadPage();
    });

    inatMenu->addSeparator();
    inatMenu->addAction(tr("iNaturalist &Account"), this, [this] {
        m_viewInatAction->setChecked(true);
        m_inatView->accountBar()->focusUsername();
    });
}

void MainWindow::showKeyboardShortcuts()
{
    if (!m_keysDialog) {
        m_keysDialog = new KeysDialog({}, this);
        m_keysDialog->setAttribute(Qt::WA_DeleteOnClose);
    }
    refreshKeyboardShortcuts();
    m_keysDialog->show();
    m_keysDialog->raise();
}

void MainWindow::refreshKeyboardShortcuts()
{
    if (!m_keysDialog)
        return;
    QList<KeySection> sections;
    const QString view = currentViewKey();
    if (view == QLatin1String("organise"))
        sections += m_organiseView->keySections();
    else if (view == QLatin1String("review") && m_reviewTabs && m_reviewTabs->currentWidget() == m_untreedPage)
        sections.append(TaxonListPage::keySection());
    else if (view == QLatin1String("review"))
        sections += m_reviewPane->keySections();
    // A photo grid on show: All Library Photos, or a Reference Tree tab with one.
    if (view == QLatin1String("library")
        || (view == QLatin1String("tree") && m_tabs && m_tabs->currentWidget()
            && m_tabs->currentWidget()->findChild<CaptureGridPage *>()))
        sections.append(CaptureGridPage::keySection(m_advancedFeatures));
    // The map, or a species list on show: Missing, Life List, Not in Any
    // Tree, Reference.
    if (view == QLatin1String("tree") && m_tabs && m_mapTab && m_tabs->currentWidget() == m_mapTab)
        sections.append(MapView::keySection());
    else if (view == QLatin1String("tree") && m_tabs
             && qobject_cast<TaxonListPage *>(m_tabs->currentWidget()))
        sections.append(TaxonListPage::keySection());
    // An iNaturalist tool: its list's keys.
    if (view == QLatin1String("plan")) {
        KeySection list = TaxonListPage::keySection();
        list.keys.append({QStringLiteral("K"), tr("Pin the selected targets, or unpin them.")});
        sections.append(list);
    }
    if (view == QLatin1String("inat") && m_inatView) {
        if (const KeySection s = m_inatView->currentKeySection(); !s.keys.isEmpty())
            sections.append(s);
    }
    // The Reference Trees panel, where it's on show.
    if (m_treeDock && !m_treeDock->isHidden())
        sections.append({tr("In the Reference Trees panel"),
                         {{QStringLiteral("/"), tr("Search the tree.")},
                          {tr("Enter"), tr("Show the taxon's photos.")},
                          {tr("← or →"), tr("Close or open a branch.")},
                          {QStringLiteral("*"), tr("Open everything under the taxon.")},
                          {tr("A letter"), tr("Jump to the next name starting with it.")},
                          {QStringLiteral("F9"), tr("Show or hide the panel.")}}});
    sections.append({tr("Everywhere"), keysFromActions(menuBar()->actions())});
    sections.append({tr("In the full-size viewer"), ImageViewer::keys()});
    m_keysDialog->setSections(sections);
}

void MainWindow::buildHelpMenu(QMenu *helpMenu)
{
    QAction *helpContents = helpMenu->addAction(
        tr("%1 &Help").arg(QString::fromLatin1(kAppName)), this, &MainWindow::showHelp);
    helpContents->setShortcut(QKeySequence::HelpContents);
    helpMenu->addAction(tr("&Getting Started…"), this, [this] { showGuide(); });
    // "?" doesn't fire while typing: text boxes take printable keys first.
    QAction *keys = helpMenu->addAction(tr("&Keyboard Shortcuts…"), this, &MainWindow::showKeyboardShortcuts);
    keys->setShortcut(QKeySequence(QStringLiteral("?")));
    keys->setObjectName(QStringLiteral("keyboardShortcutsAction"));
    helpMenu->addSeparator();
    QAction *checkUpdate = helpMenu->addAction(tr("Check for &Updates…"), this, [this] {
        auto &checker = m_app.updateChecker();
        statusBar()->showMessage(tr("Checking for updates…"), 4000);
        QApplication::setOverrideCursor(Qt::BusyCursor);
        checker.check();
    });
    checkUpdate->setMenuRole(QAction::ApplicationSpecificRole);
    helpMenu->addAction(tr("Storage &Usage…"), this, &MainWindow::showStorageUsage);
    QAction *about = helpMenu->addAction(
        tr("&About %1").arg(QString::fromLatin1(kAppName)), this, &MainWindow::showAbout);
    about->setMenuRole(QAction::AboutRole);

    // Checks only run when asked for (Help > Check for Updates), so every
    // outcome -- failures included -- gets a notice, and each offers a way to
    // the downloads.
    connect(&m_app.updateChecker(), &net::UpdateChecker::upToDate, this, [this](const QString &v) {
        QApplication::restoreOverrideCursor();
        statusBar()->clearMessage();
        m_app.notices().ok(tr("PhotoLife %1 is the latest version.").arg(v), QStringLiteral("updates"));
    });
    connect(&m_app.updateChecker(), &net::UpdateChecker::updateAvailable, this,
            [this](const QString &latest, const QString &releaseUrl) {
                QApplication::restoreOverrideCursor();
                statusBar()->clearMessage();
                QString version = latest;
                if (version.startsWith(QLatin1Char('v')))
                    version.remove(0, 1);
                Notice n;
                n.key = QStringLiteral("updates");
                n.timeoutMs = 0;   // stays until closed
                n.text = tr("PhotoLife %1 is available — you have %2. Download the installer for your system "
                            "and run it: your catalogues and settings are kept.")
                             .arg(version, QString::fromLatin1(kAppVersion));
                n.actions << NoticeAction{tr("Go to Downloads"), [] {
                    QDesktopServices::openUrl(QUrl(QString::fromLatin1(kDownloadPageUrl)));
                }};
                if (!releaseUrl.isEmpty())
                    n.actions << NoticeAction{tr("What's New"), [releaseUrl] { QDesktopServices::openUrl(QUrl(releaseUrl)); }};
                m_app.notices().post(n);
            });
    connect(&m_app.updateChecker(), &net::UpdateChecker::checkFailed, this,
            [this](const QString &err) {
                QApplication::restoreOverrideCursor();
                statusBar()->clearMessage();
                Notice n;
                n.key = QStringLiteral("updates");
                n.tone = QStringLiteral("error");
                n.text = tr("PhotoLife couldn't check for a newer version: %1. You're on %2; the latest is "
                            "always on the PhotoLife website.")
                             .arg(err, QString::fromLatin1(kAppVersion));
                n.actions = {{tr("Go to Downloads"),
                              [] { QDesktopServices::openUrl(QUrl(QString::fromLatin1(kDownloadPageUrl))); }}};
                m_app.notices().post(n);
            });
}

void MainWindow::buildToolBar()
{
    QToolBar *toolbar = addToolBar(tr("Library"));
    m_mainToolBar = toolbar;
    toolbar->setObjectName(QStringLiteral("libraryToolBar"));
    toolbar->setMovable(false);
    followTheme(toolbar, [toolbar] {   // icon size follows Comfortable / Compact
        const int side = currentThemeColors().iconToolbar;
        toolbar->setIconSize(QSize(side, side));
    });
    // Only what applies to the view you're in shows (updateToolBarForView()).
    // The buttons are the menus' actions, each in a button of its own here,
    // so hiding one from the tool bar leaves it in its menu.
    const auto button = [toolbar](QAction *action) {
        auto *b = new QToolButton(toolbar);
        b->setDefaultAction(action);
        b->setAutoRaise(true);
        b->setToolButtonStyle(Qt::ToolButtonTextOnly);
        b->setFocusPolicy(Qt::NoFocus);   // as a tool bar's own buttons
        return toolbar->addWidget(b);
    };
    m_toolLibraryItems << button(m_addFolderAction) << button(m_scanAction);
    m_toolStopItem = button(m_cancelAction);
    // Stop Scan shows in every view while a scan runs.
    connect(m_cancelAction, &QAction::changed, this, &MainWindow::updateToolBarForView);
    m_toolLibraryItems << toolbar->addSeparator() << button(m_matchAction);

    m_toolFilterItems << toolbar->addSeparator();
    m_toolFilterItems << toolbar->addWidget(new QLabel(tr("Show: "), toolbar));
    m_filterCombo = new QComboBox(toolbar);
    m_filterCombo->addItem(tr("All"), QString());
    m_filterCombo->addItem(tr("Auto-matched"), QStringLiteral("auto"));
    m_filterCombo->addItem(tr("Needs review"), QStringLiteral("pending"));
    m_filterCombo->addItem(tr("Unmatched"), QStringLiteral("unmatched"));
    m_filterCombo->addItem(tr("Confirmed"), QStringLiteral("confirmed"));
    connect(m_filterCombo, &QComboBox::currentIndexChanged, this, [this](int i) {
        m_model->setStatusFilter(m_filterCombo->itemData(i).toString());
        updateEmptyState();
    });
    m_toolFilterItems << toolbar->addWidget(m_filterCombo);

    // Search the whole library (Ctrl+F), at the right in every view: typing
    // shows All Library Photos, narrowed to photos matching every word. (On
    // a server, its buttons go just before it: setupSync().)
    auto *push = new QWidget(toolbar);
    push->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    toolbar->addWidget(push);
    m_librarySearch = new QLineEdit(toolbar);
    m_librarySearch->setPlaceholderText(tr("Search the library (Ctrl+F)"));
    m_librarySearch->setClearButtonEnabled(true);
    m_librarySearch->setMinimumWidth(240);
    m_librarySearch->setMaximumWidth(360);   // not the whole bar where little else shows
    m_librarySearch->setToolTip(tr("Find photos by name, scientific or common name, file name, folder, place or "
                                   "date (2025-10) — every word must match. Searches the whole library, including "
                                   "photos of species in no reference tree."));
    auto *searchTimer = new QTimer(this);
    searchTimer->setSingleShot(true);
    searchTimer->setInterval(300);
    connect(m_librarySearch, &QLineEdit::textChanged, searchTimer, qOverload<>(&QTimer::start));
    connect(searchTimer, &QTimer::timeout, this, [this] {
        const QString text = m_librarySearch->text().simplified();
        // place:Name -- a place saved from the map -- narrows to its area.
        const geo::PlaceQuery query = geo::extractPlace(text, savedPlaces());
        m_model->setAreaFilter(query.place ? std::optional<geo::GeoBox>(query.place->box) : std::nullopt);
        m_model->setSearch(query.rest);
        if (!query.unknown.isEmpty())
            statusBar()->showMessage(tr("No saved place called \u201c%1\u201d. Save one from the Map tab's "
                                        "Places menu.").arg(query.unknown),
                                     8000);
        if (!text.isEmpty() && !m_viewLibraryAction->isChecked())
            m_viewLibraryAction->trigger();
        updateEmptyState();
    });
    auto *focusSearch = new QShortcut(QKeySequence::Find, this);
    connect(focusSearch, &QShortcut::activated, this, [this] {
        m_librarySearch->setFocus();
        m_librarySearch->selectAll();
    });
    m_searchAction = toolbar->addWidget(m_librarySearch);
}

void MainWindow::buildReferenceTreeDock()
{
    auto *dock = new QDockWidget(tr("Reference Trees"), this);
    m_treeDock = dock;
    dock->setObjectName(QStringLiteral("referenceTreeDock"));
    dock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);

    auto *panel = new QWidget(dock);
    // Narrow enough to leave the photos room; its filters fold into one
    // button, and its names are cut short, before it gets this narrow.
    panel->setMinimumWidth(panel->fontMetrics().averageCharWidth() * 26);
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(6, 6, 6, 6);

    // The trees: kept in a combo out of sight (much else reads it); the
    // header above the tree shows and sets it.
    m_projectCombo = new QComboBox(panel);
    m_projectCombo->setObjectName(QStringLiteral("referenceTreeSelector"));
    m_projectCombo->hide();
    m_treePanelHeader = new TreePanelHeader(m_projectCombo, panel);
    m_treePanelHeader->setNewTreeAction(m_newTreeAction);
    m_treePanelHeader->setTreeItems([this](QMenu *menu) { fillTreeSelectorMenu(menu); });
    if (m_chooseTreeAction) {   // the Tree tabs' cards: only with a tree to choose, else just New Tree…
        const auto any = [this] { m_chooseTreeAction->setVisible(m_projectCombo->count() > 0); };
        connect(m_projectCombo->model(), &QAbstractItemModel::rowsInserted, this, any);
        connect(m_projectCombo->model(), &QAbstractItemModel::rowsRemoved, this, any);
        connect(m_projectCombo->model(), &QAbstractItemModel::modelReset, this, any);
        any();
    }
    connect(m_projectCombo, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (index >= 0)
            m_app.settings().setLastTree(m_projectCombo->itemData(index).toInt());   // for the next start-up
        m_treeModel->setProject(index >= 0 ? m_projectCombo->itemData(index).toInt() : -1);
        m_treeView->expandToDepth(1);
        refreshCoverage();
        fillTreeGaps(currentProjectId());
        m_inatView->followActiveTree(currentProjectId());

        // Land the user on the newly chosen tree: select its top node, scroll
        // to the top, give the tree keyboard focus, and switch to the photo
        // grid that follows the selection.
        const QModelIndex root = m_treeModel->index(0, 0);
        if (root.isValid()) {
            m_treeView->setCurrentIndex(root);
            m_treeView->scrollToTop();
            m_treeView->setFocus();
        }
        switchToTreeTab(m_tabs->widget(0));   // Photos of Tree Selection
    });

    m_treeSearch = new QLineEdit(panel);
    m_treeSearch->setPlaceholderText(tr("Search taxa — jumps as you type, Enter for next"));
    m_treeSearch->setClearButtonEnabled(true);
    connect(m_treeSearch, &QLineEdit::textChanged, this, &MainWindow::onTreeSearchChanged);
    connect(m_treeSearch, &QLineEdit::returnPressed, this, &MainWindow::onTreeSearchNext);

    // The filters: chips, or one Filters button when the panel is narrow.
    m_treeFilterBar = new TreeFilterBar(panel);
    m_photographedOnly = new QAction(tr("Photographed"), panel);
    m_photographedOnly->setCheckable(true);
    m_photographedOnly->setToolTip(tr("Only the taxa you've photographed"));
    connect(m_photographedOnly, &QAction::toggled, this, [this](bool on) {
        const bool wasCollapsed = collectExpandedTaxa().isEmpty();
        mutateTreePreservingState([this, on] { m_treeModel->setPhotographedOnly(on); });
        if (on && wasCollapsed)
            m_treeView->expandToDepth(6);   // one-shot reveal of the photographed taxa
        onTreeSelectionChanged();
    });

    m_showSeen = new QAction(tr("Seen"), panel);
    m_showSeen->setCheckable(true);
    m_showSeen->setToolTip(tr("Show a Seen column: tick the species you've seen but not "
                              "photographed yet. Photographed ones are ticked already. The total "
                              "under the tree counts the taxa shown."));

    // Coverage: kept in a combo out of sight; its chip's menu sets it.
    m_coverageFilterCombo = new QComboBox(panel);
    m_coverageFilterCombo->hide();
    m_coverageFilterCombo->addItem(tr("All coverage"),
                                   int(model::TaxonomyTreeModel::CoverageFilter::All));
    m_coverageFilterCombo->addItem(tr("Fully covered"),
                                   int(model::TaxonomyTreeModel::CoverageFilter::Complete));
    m_coverageFilterCombo->addItem(tr("Not fully covered"),
                                   int(model::TaxonomyTreeModel::CoverageFilter::Incomplete));
    m_coverageFilterCombo->setToolTip(
        tr("Show only the taxa whose Coverage is complete (X / X, or ✔ for a species) or "
           "incomplete, among the ranks you've chosen to show. Greyed rows aren't a match "
           "themselves — they're just the path to one."));
    connect(m_coverageFilterCombo, &QComboBox::currentIndexChanged, this, [this](int i) {
        const auto filter = model::TaxonomyTreeModel::CoverageFilter(
            m_coverageFilterCombo->itemData(i).toInt());
        const bool wasCollapsed = collectExpandedTaxa().isEmpty();
        mutateTreePreservingState([this, filter] { m_treeModel->setCoverageFilter(filter); });
        if (filter != model::TaxonomyTreeModel::CoverageFilter::All && wasCollapsed)
            m_treeView->expandToDepth(6);   // one-shot reveal of the matches
        onTreeSelectionChanged();
        m_treeFilterBar->setValue(m_coverageChip, m_coverageFilterCombo->currentText(), i > 0);
        const QList<QAction *> choices = m_coverageMenu->actions();
        if (i >= 0 && i < choices.size())
            choices.at(i)->setChecked(true);
    });
    m_coverageMenu = new QMenu(panel);
    auto *coverageGroup = new QActionGroup(m_coverageMenu);
    for (int i = 0; i < m_coverageFilterCombo->count(); ++i) {
        QAction *choice = m_coverageMenu->addAction(m_coverageFilterCombo->itemText(i));
        choice->setCheckable(true);
        choice->setChecked(i == 0);
        coverageGroup->addAction(choice);
        connect(choice, &QAction::triggered, this, [this, i] { m_coverageFilterCombo->setCurrentIndex(i); });
    }

    // Taken and Where: count only the photos taken then and there.
    // Taken: kept in a combo out of sight (fillTakenCombo, onTakenActivated);
    // its chip's menu is made from it.
    m_takenCombo = new QComboBox(panel);
    m_takenCombo->hide();
    m_takenCombo->setToolTip(tr("Count only the photos taken in a year, between dates you choose, or on a "
                                "trip. The tree's ticks and counts, its photos, the Life List and Statistics "
                                "all follow."));
    m_takenCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    connect(m_takenCombo, &QComboBox::activated, this, &MainWindow::onTakenActivated);
    m_takenMenu = new QMenu(panel);
    connect(m_takenMenu, &QMenu::aboutToShow, this, [this] {
        m_takenMenu->clear();
        auto *group = new QActionGroup(m_takenMenu);
        for (int i = 0; i < m_takenCombo->count(); ++i) {
            if (m_takenCombo->itemData(i, Qt::AccessibleDescriptionRole).toString() == QLatin1String("separator")) {
                m_takenMenu->addSeparator();
                continue;
            }
            QAction *choice = m_takenMenu->addAction(m_takenCombo->itemText(i));
            const QString key = m_takenCombo->itemData(i).toString();
            if (key != QLatin1String("dates") && key != QLatin1String("trips")) {
                choice->setCheckable(true);
                choice->setChecked(i == m_takenCombo->currentIndex());
                group->addAction(choice);
            }
            connect(choice, &QAction::triggered, this, [this, i] {
                m_takenCombo->setCurrentIndex(i);
                onTakenActivated(i);
            });
        }
    });
    m_rankFilterMenu = new QMenu(panel);
    connect(m_treeModel, &QAbstractItemModel::modelReset, this, &MainWindow::rebuildRankFilterMenu);
    connect(m_rankFilterMenu, &QMenu::aboutToShow, this, [this] {
        // Only what would change something.
        const QSet<QString> present(m_rankFilterOrder.cbegin(), m_rankFilterOrder.cend());
        const QSet<QString> hiddenHere = m_hiddenRanks & present;
        const bool atDefault = hiddenHere == (defaultHiddenRanks() & present);
        for (QAction *a : m_rankFilterMenu->actions()) {
            const QString key = a->objectName();
            if (key == QLatin1String("ranksShowAll"))
                a->setEnabled(!hiddenHere.isEmpty());
            else if (key == QLatin1String("ranksDefault") || key == QLatin1String("ranksMakeDefault"))
                a->setEnabled(!atDefault);
        }
    });

    m_treeFilterBar->addToggle(m_photographedOnly);
    m_treeFilterBar->addToggle(m_showSeen, false);
    m_coverageChip = m_treeFilterBar->addMenu(
        tr("Coverage"), m_coverageMenu,
        tr("Show only the taxa whose Coverage is complete (X / X, or ✔ for a species) or "
           "incomplete, among the ranks you've chosen to show. Greyed rows aren't a match "
           "themselves — they're just the path to one."));
    m_takenChip = m_treeFilterBar->addMenu(
        tr("Taken"), m_takenMenu,
        tr("Count only the photos taken in a year, between dates you choose, or on a "
           "trip. The tree's ticks and counts, its photos, the Life List and Statistics "
           "all follow."));
    m_whereChip = m_treeFilterBar->addButton(
        tr("Where"),
        [this](QWidget *anchor) {
            m_whereButton = anchor;
            showPlacePicker();
        },
        tr("Count only the photos taken in a country, state or town (as looked up from "
           "their GPS, or typed in the file name), or inside a place saved from the map."));
    m_whereButton = m_treeFilterBar->chip(m_whereChip);
    m_ranksChip = m_treeFilterBar->addMenu(tr("Ranks"), m_rankFilterMenu,
                                           tr("Choose which taxonomic ranks to show in the tree"));
    m_treeFilterBar->setValue(m_coverageChip, m_coverageFilterCombo->itemText(0), false);
    m_treeFilterBar->setValue(m_whereChip, tr("Anywhere"), false);
    updateRanksChip();
    connect(m_treeFilterBar, &TreeFilterBar::clearRequested, this, [this] {
        clearTreeFilters();
        if (m_hiddenRanks != defaultHiddenRanks())
            applyHiddenRanks(defaultHiddenRanks());   // Clear: back to the default ranks
    });
    fillTakenCombo();

    m_treeView = new QTreeView(panel);
    m_treeView->setModel(m_treeModel);

    // The same tree as columns, one step down per column (see TaxonColumnView).
    m_columnView = new TaxonColumnView(m_app, panel);
    m_columnView->setModel(m_treeModel);
    connect(m_columnView, &TaxonColumnView::taxonContextMenu, this, &MainWindow::showTaxonContextMenu);
    connect(m_columnView, &TaxonColumnView::taxonActivated, this,
            [this](const QModelIndex &) { switchToTreeTab(m_tabs->widget(0)); });   // Photos of Tree Selection
    connect(m_columnView->card(), &TaxonCard::showPhotosRequested, this, [this](qint64 inatId) {
        selectTaxonInTree(inatId);
        switchToTreeTab(m_tabs->widget(0));
    });
    // One current taxon for both: the tree's drives everything else.
    connect(m_columnView->selectionModel(), &QItemSelectionModel::currentChanged, this,
            [this](const QModelIndex &current) {
                if (m_syncingColumns || !current.isValid())
                    return;
                m_syncingColumns = true;
                m_treeView->setCurrentIndex(current.sibling(current.row(), 0));
                m_syncingColumns = false;
            });

    m_expandAllButton = new QAction(tr("Expand All"), panel);
    m_expandAllButton->setCheckable(true);
    m_expandAllButton->setToolTip(tr("Open every branch of the tree, and keep it open as you change "
                                     "trees or filters. Off goes back to the top levels."));
    const auto keepSelectionInView = [this] {
        if (m_treeView->currentIndex().isValid())
            m_treeView->scrollTo(m_treeView->currentIndex(), QAbstractItemView::PositionAtCenter);
        else
            m_treeView->scrollToTop();
    };
    connect(m_expandAllButton, &QAction::toggled, this, [this, keepSelectionInView](bool on) {
        if (on) {
            m_treeView->expandAll();
        } else {
            m_treeView->collapseAll();
            m_treeView->expandToDepth(1);
            // The selection may now be inside a closed branch: show its path.
            if (const QModelIndex cur = m_treeView->currentIndex(); cur.isValid())
                for (QModelIndex p = cur.parent(); p.isValid(); p = p.parent())
                    m_treeView->setExpanded(p, true);
        }
        keepSelectionInView();
    });
    // A new tree or filter rebuilds the model: open it all again once the
    // usual expansion (and selection) has been put back.
    connect(m_treeModel, &QAbstractItemModel::modelReset, this, [this, keepSelectionInView] {
        if (!m_expandAllButton->isChecked())
            return;
        QTimer::singleShot(0, this, [this, keepSelectionInView] {
            if (!m_expandAllButton->isChecked())
                return;
            m_treeView->expandAll();
            keepSelectionInView();
        });
    });
    m_treeView->setUniformRowHeights(true);
    m_treeView->setAlternatingRowColors(true);
    // One column that fits the panel: the rank, name and coverage are drawn
    // in it (TaxonTreeDelegate); only Seen's ticks keep a column of their own.
    m_treeView->setItemDelegate(new TaxonTreeDelegate(m_treeView));
    m_treeView->setHeaderHidden(true);
    m_treeView->setColumnHidden(model::TaxonomyTreeModel::RankColumn, true);
    m_treeView->setColumnHidden(model::TaxonomyTreeModel::CoverageColumn, true);
    m_treeView->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_treeView->header()->setStretchLastSection(false);
    m_treeView->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_treeView->header()->setSectionResizeMode(model::TaxonomyTreeModel::SeenColumn,
                                               QHeaderView::ResizeToContents);
    m_treeView->setAutoScroll(false);   // keep shallow names visible when selecting deep nodes
    connect(m_treeView->selectionModel(), &QItemSelectionModel::currentChanged,
            this, &MainWindow::onTreeSelectionChanged);
    connect(m_treeView->selectionModel(), &QItemSelectionModel::currentChanged, this,
            [this](const QModelIndex &current) {
                if (m_syncingColumns)
                    return;
                m_syncingColumns = true;
                m_columnView->setProjectId(currentProjectId());
                m_columnView->setCurrentIndex(current.isValid() ? current.sibling(current.row(), 0) : QModelIndex());
                m_syncingColumns = false;
            });
    connect(m_treeView, &QAbstractItemView::doubleClicked, this,
            [this](const QModelIndex &) { switchToTreeTab(m_tabs->widget(0)); });   // Photos of Tree Selection
    m_treeView->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_treeView, &QWidget::customContextMenuRequested,
            this, &MainWindow::showTreeContextMenu);
    // Keys in the tree (letters still jump to a name; * opens all under one):
    // / into the search, Enter to the taxon's photos.
    auto *searchKey = new QShortcut(QKeySequence(Qt::Key_Slash), m_treeView);
    searchKey->setContext(Qt::WidgetShortcut);
    connect(searchKey, &QShortcut::activated, this, [this] {
        m_treeSearch->setFocus(Qt::ShortcutFocusReason);
        m_treeSearch->selectAll();
    });
    for (const int key : {int(Qt::Key_Return), int(Qt::Key_Enter)}) {
        auto *photosKey = new QShortcut(QKeySequence(key), m_treeView);
        photosKey->setContext(Qt::WidgetShortcut);
        connect(photosKey, &QShortcut::activated, this, [this] {
            if (m_treeView->currentIndex().isValid())
                switchToTreeTab(m_tabs->widget(0));   // Photos of Tree Selection
        });
    }

    // The coverage summary: one line under the tree, opened out on a click.
    m_coverageFooter = new CoverageFooter(panel);
    m_coverageFooter->setOpen(m_app.settings().treeCoverageOpen());
    connect(m_coverageFooter, &CoverageFooter::openToggled, this,
            [this](bool open) { m_app.settings().setTreeCoverageOpen(open); });
    m_coveragePanel = m_coverageFooter->panel();
    connect(m_coveragePanel, &CoveragePanel::tierClicked, this,
            [this](const QString &status) { applyThreatenedFilter(false, status); });
    connect(m_coveragePanel, &CoveragePanel::anyThreatenedClicked, this,
            [this] { applyThreatenedFilter(true, QString()); });
    connect(m_coveragePanel, &CoveragePanel::introducedClicked, this,
            [this] { applyIntroducedFilter(!m_treeModel->introducedOnly()); });
    connect(m_coveragePanel, &CoveragePanel::clearFilterRequested, this, [this] {
        applyThreatenedFilter(false, QString());
        applyIntroducedFilter(false);
    });

    // The Seen column's total, under the tree.
    m_seenTally = new QLabel(panel);
    m_seenTally->setWordWrap(true);
    m_seenTally->setTextInteractionFlags(Qt::TextSelectableByMouse);
    {
        QPalette pal = m_seenTally->palette();
        pal.setColor(QPalette::WindowText, themeColors(currentThemeVariant()).mutedText);
        m_seenTally->setPalette(pal);
    }
    m_treeModel->setEditGuard([this] { return ensureCanEdit(); });
    connect(m_treeModel, &model::TaxonomyTreeModel::seenChanged, this, &MainWindow::updateSeenTally);
    connect(m_treeModel, &model::TaxonomyTreeModel::seenChanged, m_columnView, &TaxonColumnView::updateCard);
    const auto showSeen = [this](bool on) {
        m_treeView->setColumnHidden(model::TaxonomyTreeModel::SeenColumn, !on);
        m_columnView->setShowSeen(on);
        m_seenTally->setVisible(on);
        updateSeenTally();
    };
    connect(m_showSeen, &QAction::toggled, this, [this, showSeen](bool on) {
        m_app.settings().setTreeShowsSeen(on);
        showSeen(on);
    });
    m_showSeen->setChecked(m_app.settings().treeShowsSeen());
    showSeen(m_showSeen->isChecked());

    auto *treeBox = new QWidget(panel);
    auto *treeBoxLayout = new QVBoxLayout(treeBox);
    treeBoxLayout->setContentsMargins(0, 0, 0, 0);
    treeBoxLayout->setSpacing(2);
    m_treeStack = new QStackedWidget(treeBox);
    m_treeStack->addWidget(m_treeView);
    // The columns, with the taxon card beside them for a species or lower.
    auto *columnsPage = new QWidget(treeBox);
    auto *columnsLayout = new QHBoxLayout(columnsPage);
    columnsLayout->setContentsMargins(0, 0, 0, 0);
    columnsLayout->setSpacing(4);
    columnsLayout->addWidget(m_columnView, 1);
    m_columnView->card()->setParent(columnsPage);
    columnsLayout->addWidget(m_columnView->card());
    m_treeStack->addWidget(columnsPage);
    sizeStackToCurrentPage(m_treeStack);   // Tree view: the Columns page's width doesn't count
    // While a filter narrows the tree, say so above it -- the group counts
    // and the coverage box otherwise read as if nothing were hidden.
    m_treeFilterBanner = new QLabel(treeBox);
    m_treeFilterBanner->setObjectName(QStringLiteral("treeFilterBanner"));   // styled in theme.qss
    m_treeFilterBanner->setWordWrap(true);
    m_treeFilterBanner->setTextFormat(Qt::RichText);
    m_treeFilterBanner->hide();
    connect(m_treeFilterBanner, &QLabel::linkActivated, this, [this](const QString &) { clearTreeFilters(); });
    connect(m_treeModel, &QAbstractItemModel::modelReset, this, &MainWindow::updateTreeFilterBanner);
    treeBoxLayout->addWidget(m_treeFilterBanner);
    treeBoxLayout->addWidget(m_treeStack, 1);
    treeBoxLayout->addWidget(m_seenTally);

    m_treeModeButton = new QToolButton(panel);
    m_treeModeButton->setText(tr("Tree"));
    m_treeModeButton->setCheckable(true);
    m_treeModeButton->setToolTip(tr("Show the reference tree as an outline"));
    m_columnsModeButton = new QToolButton(panel);
    m_columnsModeButton->setText(tr("Columns"));
    m_columnsModeButton->setCheckable(true);
    m_columnsModeButton->setToolTip(tr("Browse the tree in columns: click a taxon and what's beneath it "
                                       "opens in the next column, down to the species. Hide ranks "
                                       "with Ranks… to make the columns line up by rank."));
    auto *modeGroup = new QButtonGroup(panel);
    modeGroup->setExclusive(true);
    modeGroup->addButton(m_treeModeButton);
    modeGroup->addButton(m_columnsModeButton);
    connect(m_treeModeButton, &QToolButton::clicked, this, [this] { setTreeColumnsMode(false, true); });
    connect(m_columnsModeButton, &QToolButton::clicked, this, [this] { setTreeColumnsMode(true, true); });

    layout->addWidget(m_treePanelHeader);
    layout->addWidget(m_treeSearch);
    layout->addWidget(m_treeFilterBar);
    // Tree | Columns, at the header's right.
    auto *modeSwitch = new QWidget(panel);
    modeSwitch->setObjectName(QStringLiteral("treeModeSwitch"));   // a segmented switch (views.qss)
    modeSwitch->setAttribute(Qt::WA_StyledBackground);
    auto *modeRow = new QHBoxLayout(modeSwitch);
    modeRow->setContentsMargins(2, 2, 2, 2);
    modeRow->setSpacing(0);
    for (QToolButton *b : {m_treeModeButton, m_columnsModeButton}) {
        b->setFocusPolicy(Qt::TabFocus);
        modeRow->addWidget(b);
    }
    m_treePanelHeader->addTrailing(modeSwitch);
    // With no tree chosen: a card saying how to get one, in place of an
    // empty box, a search and filters with nothing to search or filter.
    m_treePanelCard = new EmptyCard(panel);
    m_treePanelCard->setObjectName(QStringLiteral("treePanelCard"));
    m_treePanelCard->setCompact(true);
    m_treePanelChooseTree = m_treePanelCard->addButton(m_chooseTreeAction);
    m_treePanelNewTree = m_treePanelCard->addButton(m_newTreeAction);
    m_treePanelBody = new QStackedWidget(panel);
    m_treePanelBody->addWidget(treeBox);
    m_treePanelBody->addWidget(m_treePanelCard);
    layout->addWidget(m_treePanelBody, 1);
    layout->addWidget(m_coverageFooter);
    connect(m_treeModel, &QAbstractItemModel::modelReset, this, &MainWindow::updateTreePanelCard);
    connect(m_projectCombo->model(), &QAbstractItemModel::rowsInserted, this, &MainWindow::updateTreePanelCard);
    connect(m_projectCombo->model(), &QAbstractItemModel::rowsRemoved, this, &MainWindow::updateTreePanelCard);
    // The Reference tab's card says "Choose" or "Make" by the trees there are.
    connect(m_projectCombo->model(), &QAbstractItemModel::rowsInserted, this, &MainWindow::updateReferencePhotoStatus);
    connect(m_projectCombo->model(), &QAbstractItemModel::rowsRemoved, this, &MainWindow::updateReferencePhotoStatus);
    updateTreePanelCard();
    updateReferencePhotoStatus();
    dock->setWidget(panel);
    addDockWidget(Qt::LeftDockWidgetArea, dock);
    resizeDocks({dock}, {360}, Qt::Horizontal);
    // As last left (the panel's width comes back with the window layout).
    setTreeColumnsMode(m_app.settings().treeViewMode() == QLatin1String("columns"), false);

    // The dock's own close button hides it with no other way back short of
    // this menu entry -- and mainWindow/state persists that hidden state
    // across restarts (restoreLayout(), below), so without this there would
    // be no way to get the panel back at all once closed.
    QAction *toggle = dock->toggleViewAction();
    toggle->setText(tr("Reference Trees &Panel"));
    toggle->setShortcut(Qt::Key_F9);
    toggle->setToolTip(tr("Show or hide the Reference Trees panel (F9). Each view remembers "
                          "your choice; it starts hidden where the tree isn't used."));
    m_viewMenu->addSeparator();
    m_viewMenu->addAction(toggle);
    // Shown or hidden by hand (menu, F9, its close button): kept for this view.
    connect(dock, &QDockWidget::visibilityChanged, this, [this] {
        if (m_applyingTreePanel || !isVisible() || isMinimized())
            return;
        m_app.settings().setTreePanelShown(currentViewKey(), !m_treeDock->isHidden());
    });
}

void MainWindow::updateTreePanelCard()
{
    if (!m_treePanelCard)
        return;
    const bool noTree = currentProjectId() <= 0;
    if (noTree) {
        const bool any = m_projectCombo->count() > 0;
        m_treePanelCard->setMessage(
            any ? tr("Choose a reference tree") : tr("Make a reference tree"),
            any ? tr("Pick one of your trees above, or make a new one.")
                : tr("A reference tree is the list of species you want to photograph, such as the orchids of "
                     "Victoria or the birds of the world. PhotoLife gets it from iNaturalist and hangs your "
                     "photos on it."),
            any ? QList<QPushButton *>{m_treePanelChooseTree, m_treePanelNewTree}
                : QList<QPushButton *>{m_treePanelNewTree});
    } else {
        m_treePanelCard->clear();
    }
    m_treePanelBody->setCurrentWidget(noTree ? static_cast<QWidget *>(m_treePanelCard)
                                             : m_treePanelBody->widget(0));
    m_treeSearch->setVisible(!noTree);
    m_treeFilterBar->setVisible(!noTree);
    m_coverageFooter->setVisible(!noTree);
    m_treeModeButton->parentWidget()->setVisible(!noTree);   // Tree | Columns
}

void MainWindow::updateTreeFilterBanner()
{
    if (!m_treeFilterBanner)
        return;
    QStringList shown;
    if (m_treeModel->introducedOnly())
        shown << tr("introduced species");
    else if (!m_treeModel->statusFilter().isEmpty())
        shown << tr("%1 taxa").arg(m_treeModel->statusFilter().toHtmlEscaped());
    else if (m_treeModel->threatenedOnly())
        shown << tr("threatened taxa");
    if (m_treeModel->photographedOnly())
        shown << tr("taxa you've photographed");
    switch (m_treeModel->coverageFilter()) {
    case model::TaxonomyTreeModel::CoverageFilter::Complete:
        shown << tr("fully covered taxa");
        break;
    case model::TaxonomyTreeModel::CoverageFilter::Incomplete:
        shown << tr("taxa not fully covered");
        break;
    case model::TaxonomyTreeModel::CoverageFilter::All:
        break;
    }
    if (!m_photoFilter.isEmpty())
        shown << tr("photos from %1").arg(m_photoFilter.describe().toHtmlEscaped());
    if (shown.isEmpty()) {
        m_treeFilterBanner->hide();
        return;
    }
    if (!m_photoFilter.isEmpty() && shown.size() == 1) {
        // Only Taken and Where: nothing hidden, but every count is of those photos.
        m_treeFilterBanner->setText(tr("<b>Counting only</b> %1 — <a href=\"clear\">Show all</a>").arg(shown.first()));
        m_treeFilterBanner->setToolTip(tr("Taken and Where are on: a taxon counts as photographed only with a "
                                          "photo from then and there, in the tree, its photos, the Life List and "
                                          "Statistics. Show all clears them."));
        m_treeFilterBanner->show();
        return;
    }
    const bool countsNarrowed = m_treeModel->introducedOnly() || m_treeModel->threatenedOnly()
                                || !m_treeModel->statusFilter().isEmpty();
    m_treeFilterBanner->setText(tr("<b>Showing only</b> %1%2 — <a href=\"clear\">Show all</a>")
                                    .arg(shown.join(QStringLiteral(" · ")),
                                         countsNarrowed ? tr(" (and counting only them)") : QString()));
    m_treeFilterBanner->setToolTip(tr("Other taxa are hidden while this filter is on%1. Show all clears it.")
                                       .arg(countsNarrowed ? tr(", and the groups' Coverage counts only the "
                                                                "filtered taxa")
                                                           : QString()));
    m_treeFilterBanner->show();
}

void MainWindow::clearTreeFilters()
{
    applyThreatenedFilter(false, QString());
    applyIntroducedFilter(false);
    m_photographedOnly->setChecked(false);
    m_coverageFilterCombo->setCurrentIndex(0);   // All coverage
    setPhotoFilter({});
    updateTreeFilterBanner();
}

namespace {
// Taken's item for a filter: "all", "year:2025", "trip:3", or "range".
QString takenKey(Application &app, const coverage::PhotoFilter &f)
{
    if (!f.hasPeriod())
        return QStringLiteral("all");
    const QStringList trips = trips::names(app);
    for (int i = 0; i < trips.size(); ++i) {
        const coverage::PhotoFilter trip = trips::filter(app, i);
        if (trip.from == f.from && trip.to == f.to && trip.whenLabel == f.whenLabel)
            return QStringLiteral("trip:%1").arg(i);
    }
    if (f.from == QDate(f.from.year(), 1, 1) && f.to == QDate(f.from.year(), 12, 31))
        return QStringLiteral("year:%1").arg(f.from.year());
    return QStringLiteral("range");
}

// "14 March 2025", "March 2025", "2025", or "1 Mar 2025 – 9 Mar 2025".
QString periodLabel(const QDate &from, const QDate &to)
{
    const QLocale locale;
    if (from == to)
        return locale.toString(from, QStringLiteral("d MMMM yyyy"));
    if (from.day() == 1 && to == from.addMonths(1).addDays(-1))
        return locale.toString(from, QStringLiteral("MMMM yyyy"));
    if (from == QDate(from.year(), 1, 1) && to == QDate(from.year(), 12, 31))
        return QString::number(from.year());
    return QStringLiteral("%1 – %2").arg(locale.toString(from, QStringLiteral("d MMM yyyy")),
                                         locale.toString(to, QStringLiteral("d MMM yyyy")));
}
} // namespace

void MainWindow::setPhotoFilter(const coverage::PhotoFilter &filter)
{
    const bool changed = filter != m_photoFilter;
    m_photoFilter = filter;
    if (m_treeFilterBar) {
        const QString where = !filter.hasPlace()           ? tr("Anywhere")
                              : filter.whereLabel.isEmpty() ? tr("The trip's places")
                                                            : filter.whereLabel;
        m_treeFilterBar->setValue(m_whereChip, where, filter.hasPlace());
    }
    fillTakenCombo();
    if (!changed)
        return;
    if (m_taxonModel)
        m_taxonModel->setPhotoFilter(filter);
    if (m_bestShotModel)
        m_bestShotModel->setPhotoFilter(filter);
    updateTreeFilterBanner();
    refreshCoverage();   // the tree, the coverage box, Unphotographed Taxa, the Life List
}

void MainWindow::fillTakenCombo()
{
    if (!m_takenCombo)
        return;
    const QSignalBlocker block(m_takenCombo);
    m_takenCombo->clear();
    m_takenCombo->addItem(tr("Any time"), QStringLiteral("all"));
    const QString current = takenKey(m_app, m_photoFilter);
    if (current == QLatin1String("range"))
        m_takenCombo->addItem(m_photoFilter.whenLabel, QStringLiteral("range"));
    const int pid = currentProjectId();
    QList<int> years = pid > 0 && m_app.database().isOpen()
                           ? coverage::photoYears(m_app.database().connectionName(), pid)
                           : QList<int>{};
    // A year chosen keeps its place, photos or not (another tree's, say).
    if (current.startsWith(QLatin1String("year:")) && !years.contains(m_photoFilter.from.year())) {
        years << m_photoFilter.from.year();
        std::sort(years.begin(), years.end(), std::greater<int>());
    }
    for (int year : std::as_const(years))
        m_takenCombo->addItem(QString::number(year), QStringLiteral("year:%1").arg(year));
    const QStringList trips = trips::names(m_app);
    if (!trips.isEmpty())
        m_takenCombo->insertSeparator(m_takenCombo->count());
    for (int i = 0; i < trips.size(); ++i)
        m_takenCombo->addItem(tr("Trip: %1").arg(trips.at(i)), QStringLiteral("trip:%1").arg(i));
    m_takenCombo->insertSeparator(m_takenCombo->count());
    m_takenCombo->addItem(tr("Choose Dates…"), QStringLiteral("dates"));
    m_takenCombo->addItem(trips.isEmpty() ? tr("New Trip…") : tr("Edit Trips…"), QStringLiteral("trips"));
    m_takenCombo->setCurrentIndex(std::max(0, m_takenCombo->findData(current)));
    if (m_treeFilterBar)
        m_treeFilterBar->setValue(m_takenChip, m_takenCombo->currentText(), current != QLatin1String("all"));
}

void MainWindow::onTakenActivated(int index)
{
    const QString key = m_takenCombo->itemData(index).toString();
    if (key == QLatin1String("all")) {
        choosePeriod({}, {}, QString());
    } else if (key.startsWith(QLatin1String("year:"))) {
        const int year = key.mid(5).toInt();
        choosePeriod(QDate(year, 1, 1), QDate(year, 12, 31), QString::number(year));
    } else if (key.startsWith(QLatin1String("trip:"))) {
        setPhotoFilter(trips::filter(m_app, key.mid(5).toInt()));
    } else if (key == QLatin1String("dates")) {
        chooseDates();
    } else if (key == QLatin1String("trips")) {
        int added = -1;
        const bool saved = trips::edit(m_app, this, &added);
        if (saved && m_planView)
            m_planView->reload();
        if (saved && added >= 0) {
            setPhotoFilter(trips::filter(m_app, added));
            return;
        }
        // The trip chosen may have gone or changed: Any time then.
        if (takenKey(m_app, m_photoFilter) == QLatin1String("range") && m_photoFilter.whereLabel.isEmpty()
            && m_photoFilter.hasPlace())
            setPhotoFilter({});
        else
            fillTakenCombo();
    }
}

void MainWindow::choosePeriod(const QDate &from, const QDate &to, const QString &label)
{
    coverage::PhotoFilter f = m_photoFilter;
    // A trip's place goes with the trip.
    if (takenKey(m_app, f).startsWith(QLatin1String("trip:")) && f.whereLabel.isEmpty()) {
        f.words.clear();
        f.area.reset();
    }
    f.from = from;
    f.to = to;
    f.whenLabel = from.isValid() ? (label.isEmpty() ? periodLabel(from, to) : label) : QString();
    setPhotoFilter(f);
}

void MainWindow::choosePlace(const QString &place, const QString &name)
{
    coverage::PhotoFilter f = m_photoFilter;
    f.place = place;
    f.placeName = name;
    f.words.clear();
    f.area.reset();
    f.noPlace = false;
    f.whereLabel = name;
    setPhotoFilter(f);
}

void MainWindow::showPhotosWithNoPlace()
{
    coverage::PhotoFilter f = m_photoFilter;
    f.place.clear();
    f.placeName.clear();
    f.words.clear();
    f.area.reset();
    f.noPlace = true;
    f.whereLabel = tr("No place looked up");
    setPhotoFilter(f);
    // The whole tree's photos, not one taxon's.
    if (m_treeView && m_treeView->selectionModel()) {
        m_treeView->selectionModel()->clearSelection();
        m_treeView->selectionModel()->setCurrentIndex(QModelIndex(), QItemSelectionModel::NoUpdate);
    }
    switchToTreeTab(m_tabs->widget(0));   // Photos of Tree Selection
}

void MainWindow::chooseDates()
{
    const QDate today = QDate::currentDate();
    DateRangeDialog dialog(m_photoFilter.hasPeriod() ? m_photoFilter.from : today.addMonths(-1),
                           m_photoFilter.hasPeriod() && m_photoFilter.to.isValid() ? m_photoFilter.to : today, this);
    if (dialog.exec() != QDialog::Accepted || dialog.from() > dialog.to()) {
        fillTakenCombo();   // back to what was chosen
        return;
    }
    const QDate start = dialog.from();
    // This month so far still reads as the month.
    QDate end = dialog.to();
    if (start.day() == 1 && end == today && today.month() == start.month() && today.year() == start.year())
        end = start.addMonths(1).addDays(-1);
    choosePeriod(start, end, QString());
}

void MainWindow::showPlacePicker()
{
    if (!m_placePicker) {
        m_placePicker = new PlacePicker(this);
        connect(m_placePicker, &PlacePicker::chosen, this, [this](const coverage::PhotoFilter &where) {
            coverage::PhotoFilter f = m_photoFilter;
            f.place = where.place;
            f.placeName = where.placeName;
            f.area = where.area;
            f.noPlace = where.noPlace;
            f.words.clear();
            f.whereLabel = where.whereLabel;
            setPhotoFilter(f);
        });
    }
    // The places of the photos in the period chosen, if there is one.
    coverage::PhotoFilter when = m_photoFilter;
    when.place.clear();
    when.placeName.clear();
    when.words.clear();
    when.area.reset();
    when.noPlace = false;
    const int pid = currentProjectId();
    const QList<coverage::PhotoSighting> sightings =
        pid > 0 && m_app.database().isOpen()
            ? coverage::loadSightings(m_app.database().connectionName(), pid, when)
            : QList<coverage::PhotoSighting>{};
    m_placePicker->setPlaces(coverage::placeOutline(sightings),
                             geo::parseSavedPlaces(m_app.settings().savedPlaces()));
    m_placePicker->popup(m_whereButton);
}

void MainWindow::fillTreeGaps(int projectId)
{
    // Writes to the tree: not while a shared catalogue is read-only here (the
    // tree still shows such taxa under their nearest ancestor meanwhile).
    if (projectId <= 0 || m_treeGapsChecked.contains(projectId) || m_treeGaps->isRunning()
        || !m_app.catalogueEditable() || (m_builder && m_builder->isRunning()))
        return;
    m_treeGapsChecked.insert(projectId);
    m_treeGaps->fill(projectId);
}

void MainWindow::updateSeenTally()
{
    if (!m_seenTally || !m_seenTally->isVisibleTo(m_seenTally->parentWidget()))
        return;
    const coverage::SeenTotals t = m_treeModel->seenTotals();
    if (t.speciesShown == 0 && t.belowSeen == 0) {
        m_seenTally->setText(currentProjectId() > 0 ? tr("No species shown.") : QString());
        return;
    }
    const QLocale loc;
    QString text = tr("<b>Seen %1</b> of the %2 species shown — %3 photographed, %4 seen only")
                       .arg(loc.toString(t.speciesSeen), loc.toString(t.speciesShown),
                            loc.toString(t.speciesPhotographed), loc.toString(t.speciesSeenOnly));
    if (t.belowSeen > 0)
        text += QStringLiteral(" · ")
                + tr("also %Ln subspecies, varieties and hybrids", nullptr, t.belowSeen);
    m_seenTally->setText(text);
}

QString MainWindow::currentViewKey() const
{
    if (m_viewReviewAction && m_viewReviewAction->isChecked())
        return QStringLiteral("review");
    if (m_viewInatAction && m_viewInatAction->isChecked())
        return QStringLiteral("inat");
    if (m_viewOrganiseAction && m_viewOrganiseAction->isChecked())
        return QStringLiteral("organise");
    if (m_viewPlanAction && m_viewPlanAction->isChecked())
        return QStringLiteral("plan");
    if (m_viewStatsAction && m_viewStatsAction->isChecked())
        return QStringLiteral("stats");
    if (m_viewTreeAction && m_viewTreeAction->isChecked())
        return QStringLiteral("tree");
    return QStringLiteral("library");
}

// The tool bar for the view you're in: the library's actions where you work
// on library photos, the Show filter where it filters, search everywhere.
void MainWindow::updateToolBarForView()
{
    refreshKeyboardShortcuts();   // an open Keys window follows the view
    if (!m_mainToolBar || !m_toolStopItem)
        return;
    const QString view = currentViewKey();
    const bool libraryWork = view == QLatin1String("tree") || view == QLatin1String("library")
                             || view == QLatin1String("review");
    const bool photosShown = view == QLatin1String("library")
                             || (view == QLatin1String("tree") && m_tabs && m_tabs->currentIndex() == 0);
    for (QAction *item : std::as_const(m_toolLibraryItems))
        item->setVisible(libraryWork);
    m_toolStopItem->setVisible(libraryWork || m_cancelAction->isEnabled());
    for (QAction *item : std::as_const(m_toolFilterItems))
        item->setVisible(photosShown);
}

// The tree panel as this view has it: hidden where the tree isn't used
// (Review Unmatched, iNaturalist, Organise), unless shown there by hand.
void MainWindow::applyTreePanelForView()
{
    if (!m_treeDock)
        return;
    m_applyingTreePanel = true;
    m_treeDock->setVisible(m_app.settings().treePanelShown(currentViewKey()));
    m_applyingTreePanel = false;
}

int MainWindow::currentProjectId() const
{
    const QVariant data = m_projectCombo->currentData();
    return data.isValid() ? data.toInt() : -1;
}

void MainWindow::refreshCoverage()
{
    if (m_coverageRefreshQueued)
        return;
    m_coverageRefreshQueued = true;
    QTimer::singleShot(0, this, [this] {
        if (m_coverageRefreshQueued)   // not already run by refreshCoverageNow()
            refreshCoverageNow();
    });
}

void MainWindow::refreshCoverageNow()
{
    m_coverageRefreshQueued = false;
    if (m_inatView)
        m_inatView->downloadPage()->libraryChanged();   // photos, matches or trees did
    if (m_statsPage)
        m_statsPage->libraryChanged();
    // Phase timings, logged when the whole refresh is slow -- on a remote
    // catalogue they show which step the network time goes to.
    QElapsedTimer total, phase;
    total.start();
    phase.start();
    QStringList timings;
    auto lap = [&](const char *name) {
        timings << QStringLiteral("%1 %2").arg(QLatin1String(name)).arg(phase.restart());
    };
    auto logIfSlow = [&](int pid) {
        const qint64 ms = total.elapsed();
        if (ms >= 250)
            qInfo().noquote() << QStringLiteral("refreshCoverage(tree %1) %2 ms: %3")
                                     .arg(pid)
                                     .arg(ms)
                                     .arg(timings.join(QStringLiteral(", ")));
    };

    const int pid = currentProjectId();
    if (m_refPhotoModel)
        m_refPhotoModel->setProject(pid);
    lap("refPhotos");
    if (m_mapView)
        m_mapView->setActiveLocality(
            pid > 0 ? m_app.taxonomyStore().projectLocalityBox(pid) : std::nullopt,
            pid > 0 ? m_app.taxonomyStore().projectLocalityShapes(pid) : QList<geo::GeoShape>{});
    lap("locality");
    reloadUntreedTaxa();
    lap("untreed");
    if (pid <= 0 || !m_app.database().isOpen()) {
        m_coveragePanel->clear();
        mutateTreePreservingState([this] { m_treeModel->setCoverage({}); });
        // No tree: nothing missing from one (Missing's card says to choose one).
        m_coverage = {};
        updateMissingList();
        reloadLifeList();
        onTreeSelectionChanged();
        lap("tree");
        logIfSlow(pid);
        return;
    }
    m_coverage = coverage::computeCoverage(m_app.database().connectionName(), pid, m_photoFilter);
    lap("coverage");
    fillTakenCombo();   // a year with photos new to this tree
    // Stored only where the catalogue may change; a read-only shared copy
    // has the ones its editor stored.
    if (m_app.catalogueEditable())
        coverage::pickRepresentatives(m_app.database().connectionName(), pid);
    lap("representatives");
    m_coveragePanel->setCoverage(m_coverage);

    QStringList photoUrls;
    for (const auto &leaf : m_app.taxonomyStore().projectLeafPhotos(pid)) {
        if (!leaf.photoUrl.isEmpty())
            photoUrls << leaf.photoUrl;
    }
    const auto usage = m_app.photoCache().diskUsage(photoUrls);
    m_coveragePanel->setCacheUsage(usage.count, photoUrls.size(), usage.bytes);
    lap("leafPhotos");

    mutateTreePreservingState([this] { m_treeModel->setCoverage(m_coverage); });
    updateMissingList();
    reloadLifeList();
    lap("lifeList");
    onTreeSelectionChanged();
    lap("tree");
    logIfSlow(pid);
    scheduleChangesCount();   // most edits end in a refresh: recount what's unsent
}

QList<qint64> MainWindow::collectExpandedTaxa(const QModelIndex &parent) const
{
    QList<qint64> ids;
    const int rows = m_treeModel->rowCount(parent);
    for (int r = 0; r < rows; ++r) {
        const QModelIndex idx = m_treeModel->index(r, 0, parent);
        if (m_treeView->isExpanded(idx)) {
            ids << idx.data(model::TaxonomyTreeModel::InatIdRole).toLongLong();
            ids += collectExpandedTaxa(idx);   // only descend into expanded nodes
        }
    }
    return ids;
}

void MainWindow::mutateTreePreservingState(const std::function<void()> &mutate)
{
    // Snapshot while the view is idle (nothing here forces a layout).
    const QList<qint64> expanded = collectExpandedTaxa();
    const QModelIndex topIdx = m_treeView->indexAt(QPoint(2, 2));
    const qint64 topTaxon = topIdx.isValid()
                                ? topIdx.data(model::TaxonomyTreeModel::InatIdRole).toLongLong()
                                : 0;
    const QModelIndex curIdx = m_treeView->currentIndex();
    const int curColumn = curIdx.isValid() ? curIdx.column() : 0;
    const qint64 curTaxon = curIdx.isValid()
                                ? curIdx.data(model::TaxonomyTreeModel::InatIdRole).toLongLong()
                                : m_lastSelectedTaxon;

    m_restoringTreeState = true;
    mutate();

    // Restore: expansions, then the current index, then scroll (last — scrollTo
    // forces the pending layout; nothing before it may).
    for (qint64 id : expanded) {
        const QModelIndex idx = m_treeModel->indexForTaxon(id);
        if (idx.isValid())
            m_treeView->setExpanded(idx, true);
    }
    if (curTaxon > 0) {
        const QModelIndex idx = m_treeModel->indexForTaxon(curTaxon);
        if (idx.isValid())
            m_treeView->setCurrentIndex(idx.sibling(idx.row(), curColumn));
    }
    if (const QModelIndex top = m_treeModel->indexForTaxon(topTaxon); top.isValid())
        m_treeView->scrollTo(top, QAbstractItemView::PositionAtTop);
    else if (m_treeView->currentIndex().isValid())
        m_treeView->scrollTo(m_treeView->currentIndex(), QAbstractItemView::EnsureVisible);

    m_restoringTreeState = false;
}

void MainWindow::applyThreatenedFilter(bool anyThreatened, const QString &status)
{
    QString normalisedStatus = status;
    const bool wasActive = m_treeModel->threatenedOnly() || !m_treeModel->statusFilter().isEmpty();

    // Toggle off: re-clicking the currently active tier/summary clears it.
    if (m_treeModel->threatenedOnly() == anyThreatened
        && m_treeModel->statusFilter() == normalisedStatus && wasActive) {
        anyThreatened = false;
        normalisedStatus.clear();
    }
    if (m_treeModel->threatenedOnly() == anyThreatened
        && m_treeModel->statusFilter() == normalisedStatus)
        return;

    // The introduced filter and the threatened ones replace each other.
    if ((anyThreatened || !normalisedStatus.isEmpty()) && m_treeModel->introducedOnly())
        applyIntroducedFilter(false);

    // Switching straight from one threatened filter to another: clear first,
    // exactly as "Clear filter" would, then apply the new one as a fresh
    // filter -- otherwise the tree keeps the previous category's expanded
    // branches and the new category's taxa stay folded away.
    if (wasActive && (anyThreatened || !normalisedStatus.isEmpty())) {
        applyThreatenedFilter(false, QString());
        applyThreatenedFilter(anyThreatened, normalisedStatus);
        return;
    }

    // mutateTreePreservingState() normally re-selects m_lastSelectedTaxon when
    // nothing is currently selected; that must not happen here, since "no
    // node selected" is exactly the trigger for the aggregate-scope path in
    // onTreeSelectionChanged().
    m_lastSelectedTaxon = 0;
    mutateTreePreservingState([this, anyThreatened, normalisedStatus] {
        m_treeModel->setThreatenedOnly(anyThreatened);
        m_treeModel->setStatusFilter(normalisedStatus);
    });

    const bool nowActive = anyThreatened || !normalisedStatus.isEmpty();
    if (nowActive) {
        // Reveal every taxon in the category: the pruned tree is small, so
        // unlike photographedOnly a full expand is cheap.
        m_treeView->expandAll();
        m_treeView->scrollToTop();
    }
    m_coveragePanel->setActiveStatusFilter(anyThreatened, normalisedStatus);
    onTreeSelectionChanged();
}

void MainWindow::applyIntroducedFilter(bool on)
{
    if (m_treeModel->introducedOnly() == on)
        return;
    // Replaces any threatened filter, cleared first as "Clear filter" would.
    if (on && (m_treeModel->threatenedOnly() || !m_treeModel->statusFilter().isEmpty()))
        applyThreatenedFilter(false, QString());

    m_lastSelectedTaxon = 0;   // see applyThreatenedFilter()
    mutateTreePreservingState([this, on] { m_treeModel->setIntroducedOnly(on); });
    if (on) {
        m_treeView->expandAll();
        m_treeView->scrollToTop();
    }
    m_coveragePanel->setActiveIntroducedFilter(on);
    onTreeSelectionChanged();
}

void MainWindow::rebuildRankFilterMenu()
{
    const QStringList ranks = m_treeModel->availableRanks();
    if (ranks == m_rankFilterOrder)
        return;   // same ranks as last time; leave the menu (and its open state) alone

    m_rankFilterOrder = ranks;
    m_rankFilterMenu->clear();
    m_rankCheckboxes.clear();

    QAction *all = m_rankFilterMenu->addAction(tr("Show All Ranks"), this, [this] { applyHiddenRanks({}); });
    all->setObjectName(QStringLiteral("ranksShowAll"));
    QAction *back = m_rankFilterMenu->addAction(tr("Back to the Default Ranks"), this,
                                                [this] { applyHiddenRanks(defaultHiddenRanks()); });
    back->setObjectName(QStringLiteral("ranksDefault"));
    QAction *keep = m_rankFilterMenu->addAction(tr("Make These the Default"), this, [this] {
        // The ranks of this tree as they are now; the others as they were.
        const QSet<QString> present(m_rankFilterOrder.cbegin(), m_rankFilterOrder.cend());
        const QSet<QString> defaults = (defaultHiddenRanks() - present) | (m_hiddenRanks & present);
        m_app.settings().setTreeHiddenRanks(QStringList(defaults.cbegin(), defaults.cend()));
        updateRanksChip();
        if (m_settingsDialog)
            m_settingsDialog->sync(m_advancedFeatures);
        statusBar()->showMessage(tr("These ranks are now the default: the trees start with them each time "
                                    "PhotoLife opens."),
                                 6000);
    });
    keep->setObjectName(QStringLiteral("ranksMakeDefault"));
    keep->setToolTip(tr("Show these ranks each time PhotoLife opens (Settings → Reference Trees)"));
    m_rankFilterMenu->addSeparator();

    for (const QString &rank : ranks) {
        auto *box = new QCheckBox(rank, m_rankFilterMenu);
        box->setChecked(!m_hiddenRanks.contains(rank));
        connect(box, &QCheckBox::toggled, this, [this, rank](bool on) {
            QSet<QString> hidden = m_hiddenRanks;
            if (on)
                hidden.remove(rank);
            else
                hidden.insert(rank);
            applyHiddenRanks(hidden);
        });
        auto *action = new QWidgetAction(m_rankFilterMenu);
        action->setDefaultWidget(box);
        m_rankFilterMenu->addAction(action);
        m_rankCheckboxes.insert(rank, box);
    }

    m_rankFilterMenu->addSeparator();
    m_rankFilterMenu->addAction(tr("Default Ranks…"), this,
                                [this] { showSettings(int(SettingsDialog::Page::ReferenceTrees)); });
    updateRanksChip();
}

void MainWindow::applyHiddenRanks(const QSet<QString> &hidden)
{
    for (auto it = m_rankCheckboxes.cbegin(); it != m_rankCheckboxes.cend(); ++it) {
        const QSignalBlocker block(it.value());
        it.value()->setChecked(!hidden.contains(it.key()));
    }
    if (hidden != m_hiddenRanks) {
        m_hiddenRanks = hidden;
        mutateTreePreservingState([this] { m_treeModel->setHiddenRanks(m_hiddenRanks); });
    }
    updateRanksChip();
}

QSet<QString> MainWindow::defaultHiddenRanks() const
{
    const QStringList ranks = m_app.settings().treeHiddenRanks();
    return QSet<QString>(ranks.cbegin(), ranks.cend());
}

void MainWindow::updateRanksChip()
{
    if (m_ranksChip < 0)
        return;
    // Counted among the ranks this tree has: hiding one it hasn't changes nothing.
    QSet<QString> hidden = m_hiddenRanks, defaults = defaultHiddenRanks();
    if (!m_rankFilterOrder.isEmpty()) {
        const QSet<QString> present(m_rankFilterOrder.cbegin(), m_rankFilterOrder.cend());
        hidden &= present;
        defaults &= present;
    }
    const bool atDefault = hidden == defaults;
    m_treeFilterBar->setValue(m_ranksChip,
                              hidden.isEmpty() ? tr("All ranks")
                              : atDefault      ? tr("Default ranks")
                                               : tr("Ranks (%n hidden)", nullptr, int(hidden.size())),
                              !atDefault);
}

void MainWindow::showSettings(int page)
{
    if (!m_settingsDialog) {
        m_settingsDialog = new SettingsDialog(m_app.settings(), m_advancedFeatures, this);
        m_settingsDialog->setAttribute(Qt::WA_DeleteOnClose);
        connect(m_settingsDialog, &SettingsDialog::featureModeRequested, this,
                [this](bool on) { setFeatureMode(on, true); });
        connect(m_settingsDialog, &SettingsDialog::guideAtStartupChanged, m_guide,
                &GettingStartedPanel::setShowAtStartup);
        connect(m_settingsDialog, &SettingsDialog::defaultRanksChanged, this,
                [this] { applyHiddenRanks(defaultHiddenRanks()); });
        m_cataloguesPage = new CataloguesPage(m_app.settings(), &m_app);
        m_cataloguesPage->setCataloguesShown(m_advancedFeatures || m_app.settings().syncEnabled());
        m_settingsDialog->addPage(SettingsDialog::Page::Catalogues, tr("Catalogues"), m_cataloguesPage);
        connect(m_cataloguesPage, &CataloguesPage::activeServerEdited, this, &MainWindow::applyServerSettings);
        connect(m_cataloguesPage, &CataloguesPage::photosHereChanged, this, [this] {
            m_app.configureSync();
            updatePhotoStatus();
            // See what that means: photos to fetch, and copies here that can go.
            m_selectionFollowUp = true;
            runPhotoSync(libsync::PhotoSyncService::Mode::Check, true);
        });
        connect(m_cataloguesPage, &CataloguesPage::openRequested, this, [this](const QString &id) {
            m_settingsDialog->close();
            // After the window has closed.
            QTimer::singleShot(0, this, [this, id] { switchToCatalogue(id); });
        });
        m_learnedNamesPage = new LearnedNamesPage(m_app.database());
        m_learnedNamesPage->setCanEdit([this] { return ensureCanEdit(); });
        connect(m_learnedNamesPage, &LearnedNamesPage::aliasesChanged, this, [this] {
            m_app.notices().muted(tr("Forgotten names take effect on the next Match Library."));
        });
        m_settingsDialog->addPage(SettingsDialog::Page::LearnedNames, tr("Learned Names"), m_learnedNamesPage);
        auto *inat = new InatSettingsPage(m_app);
        m_settingsDialog->addPage(SettingsDialog::Page::Inaturalist, tr("iNaturalist"), inat);
        auto *ebird = new QWidget;
        auto *ebirdGroup = new QGroupBox(tr("Connection"), ebird);
        (new QVBoxLayout(ebirdGroup))->addWidget(new EbirdKeyBox(m_app, ebirdGroup));
        auto *ebirdLayout = new QVBoxLayout(ebird);
        ebirdLayout->setContentsMargins(0, 0, 0, 0);
        ebirdLayout->addWidget(ebirdGroup);
        ebirdLayout->addStretch(1);
        m_settingsDialog->addPage(SettingsDialog::Page::Ebird, tr("eBird"), ebird);
        if (m_inatView) {   // the account chip's bar and this one keep in step
            connect(inat, &InatSettingsPage::accountChanged, m_inatView->accountBar(), &InatAccountBar::reload);
            connect(m_inatView->accountBar(), &InatAccountBar::usernameCommitted, inat, &InatSettingsPage::sync);
        }
        connect(m_settingsDialog, &SettingsDialog::organiseSettingsChanged, this, [this] {
            if (m_mapView)
                m_mapView->setSatellite(m_app.settings().mapSatellite());
            if (m_organiseView)
                m_organiseView->reloadSettings();
        });
    } else {
        m_settingsDialog->sync(m_advancedFeatures);   // changed elsewhere meanwhile
        if (m_cataloguesPage)
            m_cataloguesPage->reload();
        if (m_learnedNamesPage)
            m_learnedNamesPage->reload();
    }
    QList<std::pair<int, QString>> trees;
    for (int i = 0; i < m_projectCombo->count(); ++i)
        trees.append({m_projectCombo->itemData(i).toInt(), m_projectCombo->itemData(i, kProjectNameRole).toString()});
    m_settingsDialog->setTrees(trees);
    if (page >= 0)
        m_settingsDialog->showPage(SettingsDialog::Page(page));
    m_settingsDialog->show();
    m_settingsDialog->raise();
    m_settingsDialog->activateWindow();
}

void MainWindow::onTreeSelectionChanged()
{
    if (m_restoringTreeState)
        return;

    const QModelIndex idx = m_treeView->currentIndex();
    m_selectedTaxon = idx.isValid()
                          ? idx.data(model::TaxonomyTreeModel::InatIdRole).toLongLong()
                          : 0;
    if (m_selectedTaxon > 0)
        m_lastSelectedTaxon = m_selectedTaxon;
    const int projectScope = currentProjectId();

    // With no node selected, an active threatened-status filter narrows the
    // photo tabs to the (possibly scattered) set of matching taxa instead of
    // "the whole tree" -- selecting a specific node always takes priority.
    const bool anyThreatened = m_treeModel->threatenedOnly();
    const QString statusFilter = m_treeModel->statusFilter();
    const bool introduced = m_treeModel->introducedOnly();
    const bool useStatusScope =
        m_selectedTaxon <= 0 && (anyThreatened || !statusFilter.isEmpty() || introduced);
    const QList<qint64> statusTaxa = !useStatusScope ? QList<qint64>()
                                     : introduced    ? m_treeModel->introducedTaxa()
                                     : anyThreatened ? m_treeModel->anyThreatenedTaxa()
                                                     : m_treeModel->taxaWithStatus(statusFilter);

    // Both "Photos of Tree Selection" and "My Best Shots" are confined to the
    // active reference tree; a taxon scope narrows them further to one branch.
    if (useStatusScope) {
        m_taxonModel->setTaxonSetScope(projectScope, statusTaxa);
        if (m_refPhotoModel)
            m_refPhotoModel->setTaxonSetScope(statusTaxa);
        if (m_bestShotModel)
            m_bestShotModel->setTaxonSetScope(projectScope, statusTaxa);
    } else {
        m_taxonModel->setScope(projectScope, m_selectedTaxon);
        if (m_refPhotoModel)
            m_refPhotoModel->setScope(m_selectedTaxon);
        if (m_bestShotModel)
            m_bestShotModel->setScope(projectScope, m_selectedTaxon);
    }
    if (m_reviewPane) {
        m_reviewPane->setTreeTaxon(
            useStatusScope ? 0 : m_selectedTaxon,
            (!useStatusScope && m_selectedTaxon > 0)
                ? idx.data(model::TaxonomyTreeModel::NameRole).toString()
                : QString());
    }
    if (m_inatView) {
        m_inatView->setTreeSelection(
            useStatusScope ? 0 : m_selectedTaxon,
            (!useStatusScope && m_selectedTaxon > 0)
                ? idx.data(model::TaxonomyTreeModel::NameRole).toString()
                : QString());
    }
    if (m_mapTab)
        m_mapTab->refreshPanel();

    if (useStatusScope) {
        m_taxonInfo->setText(
            anyThreatened
                ? tr("<i>Showing every photo of a threatened species in this tree.</i>")
                : tr("<i>Showing every photo of a %1 species in this tree.</i>")
                      .arg(statusFilter.toHtmlEscaped()));
        m_taxonRepImage->clear();
        if (m_bestShotHeader)
            m_bestShotHeader->setText(
                anyThreatened
                    ? tr("Your best shots of threatened species in \"%1\".")
                          .arg(m_projectCombo->currentText())
                    : tr("Your best shots of %1 species in \"%2\".")
                          .arg(statusFilter, m_projectCombo->currentText()));
        return;
    }

    if (m_selectedTaxon <= 0) {
        m_taxonInfo->setText(projectScope > 0
                                 ? tr("<i>Showing every photo in this reference tree. "
                                      "Select a taxon to narrow it.</i>")
                                 : tr("<i>Select a taxon in the tree to see its photos.</i>"));
        m_taxonRepImage->clear();
        if (m_bestShotHeader)
            m_bestShotHeader->setText(
                projectScope > 0
                    ? tr("Your best shots of species in \"%1\". Select a taxon to narrow "
                         "this to one branch.").arg(m_projectCombo->currentText())
                    : tr("Every photo you've starred as a best shot of its species."));
        return;
    }

    const auto cov = m_coverage.byTaxon.value(m_selectedTaxon);
    if (m_bestShotHeader)
        m_bestShotHeader->setText(
            tr("Your best shots of %1 and everything below it.").arg(cov.name));
    QString html = QStringLiteral("<h3 style='margin:0'>%1</h3>").arg(cov.name.toHtmlEscaped());
    if (!cov.commonName.isEmpty() && cov.commonName != cov.name)
        html += QStringLiteral("<div>%1</div>").arg(cov.commonName.toHtmlEscaped());
    html += QStringLiteral("<div style='color:%1'>%2</div>")
                .arg(pl::themeColors(pl::currentThemeVariant()).mutedText.name(), cov.rank);
    if (!cov.status.isEmpty())
        html += QStringLiteral("<div><b>%1</b></div>").arg(cov.status.toHtmlEscaped());

    if (cov.speciesTotal > 0)
        html += QStringLiteral("<p>%1 of %2 species photographed</p>")
                    .arg(cov.speciesWithPhotos).arg(cov.speciesTotal);
    html += QStringLiteral("<p>%1</p>")
                .arg(cov.captureCount == 1 ? tr("1 capture")
                                           : tr("%1 captures").arg(cov.captureCount));
    if (!cov.newestCapture.isEmpty())
        html += QStringLiteral("<p style='color:%1'>Most recent: %2</p>")
                    .arg(pl::themeColors(pl::currentThemeVariant()).mutedText.name(), cov.newestCapture);
    m_taxonInfo->setText(html);

    const auto rep = coverage::representativeFor(m_app.database().connectionName(),
                                                 currentProjectId(), m_selectedTaxon);
    if (!rep.previewPath.isEmpty()) {
        const QPixmap pm = m_app.thumbnails().thumbnail(rep.previewHash, rep.previewPath,
                                                        thumb::ThumbnailCache::kGridPx);
        m_taxonRepImage->setPixmap(pm.isNull()
                                       ? QPixmap()
                                       : pm.scaled(m_taxonRepImage->size(), Qt::KeepAspectRatio,
                                                   Qt::SmoothTransformation));
    } else {
        m_taxonRepImage->setPixmap({});
        m_taxonRepImage->setText(tr("no photo"));
    }
}

namespace {

QString missingTaxonLabel(const coverage::TaxonCoverage &tc)
{
    QString label = tc.name;
    if (!tc.commonName.isEmpty() && tc.commonName != tc.name)
        label = QStringLiteral("%1  ·  %2").arg(tc.name, tc.commonName);
    if (!tc.status.isEmpty())
        label += QStringLiteral("   — %1").arg(tc.status);
    return label;
}

bool matchesFilter(const coverage::TaxonCoverage &tc, const QString &filter)
{
    return filter.isEmpty() || tc.name.contains(filter, Qt::CaseInsensitive)
        || tc.commonName.contains(filter, Qt::CaseInsensitive);
}

} // namespace

void MainWindow::updateMissingList()
{
    if (!m_missingList)
        return;
    m_missingList->clear();

    // Every leaf-rank taxon (species, or an infraspecific/hybrid rank below
    // it) with no photo anywhere in its own subtree.
    QList<coverage::TaxonCoverage> missing;
    int missingSpecies = 0, missingBelow = 0;
    const bool showBelow = !m_missingInfra || m_missingInfra->isChecked();
    for (const auto &tc : m_coverage.byTaxon) {
        if (!taxonomy::TaxonomyStore::isLeafRank(tc.rank) || tc.subtreeHasPhotos)
            continue;
        const bool below = taxonomy::TaxonomyStore::isBelowSpeciesRank(tc.rank);
        ++(below ? missingBelow : missingSpecies);
        if (below && !showBelow)
            continue;
        missing.append(tc);
    }
    if (m_missingInfra) {
        m_missingInfra->setText(missingBelow > 0 ? tr("Subspecies (%1)").arg(missingBelow) : tr("Subspecies"));
        m_missingInfra->setEnabled(missingBelow > 0 || showBelow);
    }
    if (m_missingHeader) {
        const QString below = missingBelow == 0 ? QString()
                              : showBelow ? tr("\u00B7 %n below species", nullptr, missingBelow)
                                          : tr("\u00B7 %n below species hidden", nullptr, missingBelow);
        m_missingHeader->setCount(tr("%n species missing", nullptr, missingSpecies), below);
    }

    // Split into missing species (top-level rows) and missing infraspecific
    // taxa (nested under their parent species) -- e.g. a missing Acacia
    // verticillata var. ovoidea groups under Acacia verticillata even when
    // the species itself already has photos of the typical variety.
    QHash<qint64, coverage::TaxonCoverage> topLevel;   // by species inatId
    QHash<qint64, QList<coverage::TaxonCoverage>> childrenByParent;
    for (const auto &tc : missing) {
        if (taxonomy::TaxonomyStore::isInfraspecificRank(tc.rank) && tc.parentInatId > 0
            && m_coverage.byTaxon.contains(tc.parentInatId)) {
            childrenByParent[tc.parentInatId].append(tc);
        } else {
            topLevel.insert(tc.inatId, tc);
        }
    }
    // A species with a missing infraspecific child needs a row to hang it
    // off even when the species itself isn't missing (it has photos of a
    // different variety).
    for (auto it = childrenByParent.constBegin(); it != childrenByParent.constEnd(); ++it) {
        if (!topLevel.contains(it.key()))
            topLevel.insert(it.key(), m_coverage.byTaxon.value(it.key()));
    }

    QList<coverage::TaxonCoverage> topLevelList = topLevel.values();
    std::sort(topLevelList.begin(), topLevelList.end(),
              [](const coverage::TaxonCoverage &a, const coverage::TaxonCoverage &b) {
                  return a.name < b.name;
              });

    const QString filter = m_missingSearch ? m_missingSearch->text().trimmed() : QString();
    const QColor warning = pl::themeColors(pl::currentThemeVariant()).warning;
    // The missing taxa listed (not the species a missing variety hangs off),
    // for the photo grid.
    QSet<qint64> missingIds;
    for (const auto &tc : std::as_const(missing))
        missingIds.insert(tc.inatId);
    QList<qint64> shownIds;
    for (const auto &tc : topLevelList) {
        QList<coverage::TaxonCoverage> children = childrenByParent.value(tc.inatId);
        std::sort(children.begin(), children.end(),
                  [](const coverage::TaxonCoverage &a, const coverage::TaxonCoverage &b) {
                      return a.name < b.name;
                  });

        const bool selfMatches = matchesFilter(tc, filter);
        QList<coverage::TaxonCoverage> visibleChildren;
        for (const auto &child : children) {
            if (selfMatches || matchesFilter(child, filter))
                visibleChildren.append(child);
        }
        if (!selfMatches && visibleChildren.isEmpty())
            continue;

        if (selfMatches && missingIds.contains(tc.inatId))
            shownIds << tc.inatId;
        for (const auto &child : visibleChildren)
            shownIds << child.inatId;
        auto *parentItem = new QTreeWidgetItem(m_missingList);
        parentItem->setText(0, missingTaxonLabel(tc));
        parentItem->setData(0, Qt::UserRole, tc.inatId);
        if (!tc.status.isEmpty())
            parentItem->setForeground(0, warning);

        for (const auto &child : visibleChildren) {
            auto *childItem = new QTreeWidgetItem(parentItem);
            childItem->setText(0, missingTaxonLabel(child));
            childItem->setData(0, Qt::UserRole, child.inatId);
            if (!child.status.isEmpty())
                childItem->setForeground(0, warning);
        }
        parentItem->setExpanded(true);
    }

    if (m_missingAsGrid && m_missingAsGrid->isChecked()) {
        m_missingPhotoModel->setProject(currentProjectId());
        // An empty set would mean the whole tree: nothing, here.
        m_missingPhotoModel->setTaxonSetScope(shownIds.isEmpty() ? QList<qint64>{-1} : shownIds);
    }

    labelTreeTab(m_missingPage, tr("Missing"), tr("Unphotographed Taxa: the tree's taxa you haven't photographed yet"),
                 int(missing.size()));
    updateMissingCard(missingSpecies, missingBelow, showBelow, m_missingList->topLevelItemCount());
}

void MainWindow::updateMissingCard(int missingSpecies, int missingBelow, bool showBelow, int shown)
{
    if (!m_missingCard)
        return;
    bool card = true;
    const QString filter = m_missingSearch->text().trimmed();
    if (currentProjectId() <= 0) {
        const bool any = m_missingCard->anyTrees(m_missingChooseTree);
        m_missingCard->setMessage(EmptyCard::noTreeTitle(any),
                                  tr("Missing lists the species of a reference tree that you haven't photographed "
                                     "yet.") + QLatin1Char(' ') + EmptyCard::noTreeEnding(any),
                                  {m_missingChooseTree, m_missingNewTree});
    } else if (m_coverage.byTaxon.isEmpty()) {
        m_missingCard->setMessage(tr("This tree has no species yet"),
                                  tr("Build or refresh the tree from iNaturalist, or import a checklist into it, "
                                     "from the Reference Tree menu."));
    } else if (missingSpecies == 0 && (missingBelow == 0 || showBelow)) {
        m_missingCard->setMessage(tr("Well done!"), tr("You've photographed every species in this tree."));
    } else if (missingSpecies == 0) {
        m_missingCard->setMessage(tr("Every species photographed"),
                                  tr("Only subspecies, varieties and hybrids are left: %n of them.", nullptr,
                                     missingBelow),
                                  {m_missingShowBelow});
    } else if (shown == 0 && !filter.isEmpty()) {
        m_missingCard->setMessage(tr("No species match \u201C%1\u201D").arg(filter), {}, {m_missingClearFilter});
    } else {
        card = false;
        m_missingCard->clear();
    }
    m_missingBody->setCurrentWidget(card ? static_cast<QWidget *>(m_missingCard) : m_missingStack);
    if (auto *page = qobject_cast<TaxonListPage *>(m_missingPage))
        page->setPanelSuppressed(card);
    if (card)
        m_missingGridNote->hide();
}

void MainWindow::reassignPhotos(QListView *grid, model::CaptureListModel *model)
{
    if (!ensureCanEdit())
        return;
    QList<int> captureIds;
    const QModelIndexList selected = grid->selectionModel()->selectedIndexes();
    if (!selected.isEmpty()) {
        for (const QModelIndex &idx : selected)
            captureIds << idx.data(model::CaptureListModel::IdRole).toInt();
    } else {
        const int rows = model->rowCount();
        if (rows == 0) {
            statusBar()->showMessage(tr("No photos to reassign."), 5000);
            return;
        }
        // Nothing selected: all of them -- the picker's title says how many, and Cancel backs out.
        for (int r = 0; r < rows; ++r)
            captureIds << model->index(r, 0).data(model::CaptureListModel::IdRole).toInt();
    }

    TaxonPickerDialog picker(m_app.database().connectionName(), this);
    picker.setWindowTitle(selected.isEmpty() ? tr("Reassign All %1 Photo(s) Shown To…").arg(captureIds.size())
                                             : tr("Reassign %1 Photo(s) To…").arg(captureIds.size()));
    if (picker.exec() != QDialog::Accepted)
        return;
    const qint64 newTaxonInatId = picker.chosenTaxonInatId();
    if (newTaxonInatId <= 0)
        return;

    match::MatchReviewer reviewer(m_app.database().connectionName());
    int ok = 0;
    for (int captureId : std::as_const(captureIds)) {
        if (reviewer.confirm(captureId, newTaxonInatId, true))
            ++ok;
    }

    m_taxonModel->reload();
    m_model->reload();
    m_bestShotModel->reload();
    if (model != m_taxonModel && model != m_model && model != m_bestShotModel)
        model->reload();
    m_reviewPane->reload();
    updateEmptyState();
    refreshCoverage();
    updateReviewTabText();
    updateBestShotsTabText();

    statusBar()->showMessage(
        tr("Reassigned %1 of %2 photo(s).").arg(ok).arg(captureIds.size()), 6000);
}

void MainWindow::setCommonNameFirst(bool on)
{
    m_app.settings().setCommonNameFirst(on);
    names::setCommonFirst(on);
    for (model::CaptureListModel *m : {m_model, m_taxonModel, m_bestShotModel, m_untreedModel})
        if (m)
            m->refreshCaptions();
    // The species lists' panels, and the Trip Planner's names.
    for (TaxonListPage *page : std::as_const(m_taxonPages))
        page->refreshPanel();
    if (m_targetsPage)
        m_targetsPage->list()->viewport()->update();
}

void MainWindow::applyCaptionFields(int fields)
{
    m_app.settings().setCaptureCaptionFields(fields);
    m_model->setCaptionFields(fields);
    if (m_taxonModel)
        m_taxonModel->setCaptionFields(fields);
    if (m_bestShotModel)
        m_bestShotModel->setCaptionFields(fields);
    if (m_untreedModel)
        m_untreedModel->setCaptionFields(fields);

    // Grow the grid cells to fit however many caption lines are now showing.
    // File Type doesn't count — it's drawn as an on-image badge, not a line.
    int lines = 0;
    for (int b = fields & ~model::CaptureListModel::CaptionFileType; b; b &= (b - 1))
        ++lines;
    lines = std::max(lines, 1);
    for (CaptureGridPage *page : std::as_const(m_gridPages))
        page->setCaptionLines(lines);   // each at its own thumbnail size
}

void MainWindow::updateReviewTabText()
{
    scheduleGuideRefresh();
    const int n = m_reviewPane->queueCount();
    m_viewReviewAction->setText(n > 0 ? tr("&Review Unmatched (%1)").arg(n) : tr("&Review Unmatched"));
    if (m_reviewTabs)
        m_reviewTabs->setTabText(m_reviewTabs->indexOf(m_reviewPane),
                                 n > 0 ? tr("Unmatched (%L1)").arg(n) : tr("Unmatched"));
}

void MainWindow::switchToTreeTab(QWidget *page)
{
    m_viewTreeAction->setChecked(true);
    m_tabs->setCurrentWidget(page);
}

QAction *MainWindow::advanced(QAction *action)
{
    m_advancedActions << action;
    return action;
}

void MainWindow::setFeatureMode(bool advancedFeatures, bool announce)
{
    // Basic hides the Trip Planner: not while a plan is being exported.
    if (!advancedFeatures && m_targetsPage && m_targetsPage->isExporting()) {
        m_app.notices().warn(tr("The plan is still being exported: wait for it, or press Stop."),
                             QStringLiteral("plan-exporting"));
        QTimer::singleShot(0, this, [this] {
            if (m_advancedFeaturesAction && !m_advancedFeaturesAction->isChecked()) {
                const QSignalBlocker block(m_advancedFeaturesAction);
                m_advancedFeaturesAction->setChecked(true);
            }
        });
        return;
    }
    m_advancedFeatures = advancedFeatures;
    m_app.settings().setAdvancedFeatures(advancedFeatures);

    // Off anything about to be hidden first: the iNaturalist view, an advanced tab.
    if (!advancedFeatures) {
        if (m_viewInatAction->isChecked() || m_viewPlanAction->isChecked())
            m_viewTreeAction->setChecked(true);
        if (m_reviewTabs->currentWidget() == m_untreedPage)
            m_reviewTabs->setCurrentIndex(0);
    }
    if (m_statsPage)
        m_statsPage->setAdvanced(advancedFeatures);
    for (QAction *a : std::as_const(m_advancedActions))
        a->setVisible(advancedFeatures);
    // On a server catalogue, the way back to the Local one stays at hand.
    const bool server = m_app.settings().syncEnabled();
    m_switchCatalogueAction->setVisible(advancedFeatures || server);
    m_manageCataloguesAction->setVisible(advancedFeatures || server);
    if (m_navRail)   // the catalogue tile: which catalogue, and a way to switch
        m_navRail->setCatalogueVisible(advancedFeatures || server || m_pgConnected.has_value());
    if (const int i = m_reviewTabs->indexOf(m_untreedPage); i >= 0)
        m_reviewTabs->setTabVisible(i, advancedFeatures);
    m_reviewTabs->tabBar()->setVisible(advancedFeatures);   // one tab: no bar
    m_reviewPane->setAdvanced(advancedFeatures);
    m_organiseView->setAdvanced(advancedFeatures);
    for (CaptureGridPage *page : std::as_const(m_gridPages))
        page->setAdvanced(advancedFeatures);   // no Match or Upload in Basic
    refreshKeyboardShortcuts();   // Identify's keys come and go
    m_libraryTodo->setUploadChipVisible(advancedFeatures);
    m_treeTodo->setUploadChipVisible(advancedFeatures);
    m_guide->setAdvanced(advancedFeatures);
    {
        const QSignalBlocker block(m_advancedFeaturesAction);
        m_advancedFeaturesAction->setChecked(advancedFeatures);
    }
    if (m_settingsDialog)
        m_settingsDialog->sync(advancedFeatures);
    if (m_cataloguesPage)
        m_cataloguesPage->setCataloguesShown(advancedFeatures || m_app.settings().syncEnabled());
    if (announce)
        statusBar()->showMessage(advancedFeatures
                                     ? tr("All of PhotoLife's features are shown.")
                                     : tr("Basic features: some menus and tabs are hidden. View → Advanced Features "
                                          "shows them."),
                                 8000);
}

void MainWindow::updateBestShotsTabText()
{
    if (!m_bestShotModel)
        return;
    const int tab = m_tabs->indexOf(m_bestShotGrid->parentWidget());
    if (tab < 0)
        return;
    const int n = m_bestShotModel->captureCount();
    labelTreeTab(m_tabs->widget(tab), tr("Best"), tr("My Best Shots: the photos you've starred as a species' best"), n);
}

void MainWindow::labelTreeTab(QWidget *page, const QString &shortName, const QString &tooltip, int count)
{
    QTabWidget *tabs = nullptr;
    for (QTabWidget *t : {m_tabs, m_reviewTabs})
        if (t && page && t->indexOf(page) >= 0)
            tabs = t;
    if (!tabs)
        return;
    const int tab = tabs->indexOf(page);
    tabs->setTabText(tab, count > 0 ? tr("%1 (%L2)").arg(shortName).arg(count) : shortName);
    tabs->setTabToolTip(tab, tooltip);
}

void MainWindow::openViewer(QAbstractItemModel *model, const QModelIndex &clicked)
{
    if (!model || !clicked.isValid())
        return;

    // A photo only online comes down first.
    if (CaptureDelegate::isOnlineOnly(clicked.data(model::CaptureListModel::PreviewPathRole).toString())) {
        const QStringList files =
            onlineOnlyRenditions({clicked.data(model::CaptureListModel::IdRole).toInt()});
        // Opening it is asking for it: it comes down, and stays on this computer.
        m_app.notices().muted(tr("This photo is kept online: downloading it to open, and it stays on this "
                                 "computer."),
                              QStringLiteral("photo-online"));
        const QPointer<QAbstractItemModel> guard(model);
        const QPersistentModelIndex index(clicked);
        fetchPhotos(files, [this, guard, index] {
            if (guard && index.isValid()
                && QFileInfo::exists(index.data(model::CaptureListModel::PreviewPathRole).toString()))
                openViewer(guard, index);
        });
        return;
    }

    // Its file isn't where the catalogue last saw it: renamed or moved
    // outside PhotoLife, before the folder watcher's rescan caught up. Look
    // now, then open it under its new name.
    const QString clickedPath = clicked.data(model::CaptureListModel::PreviewPathRole).toString();
    if (!clickedPath.isEmpty() && !QFileInfo::exists(clickedPath)) {
        const int captureId = clicked.data(model::CaptureListModel::IdRole).toInt();
        if (!m_app.catalogueEditable()) {
            statusBar()->showMessage(tr("This photo's file isn't at %1 any more.").arg(clickedPath), 8000);
            return;
        }
        statusBar()->showMessage(tr("This photo's file has been renamed or moved — finding it…"));
        const QPointer<QAbstractItemModel> guard(model);
        requestScan([this, guard, captureId, clickedPath] {
            // The grids have reloaded by now (onScanFinished runs first).
            if (!guard)
                return;
            for (int r = 0; r < guard->rowCount(); ++r) {
                const QModelIndex at = guard->index(r, 0);
                if (at.data(model::CaptureListModel::IdRole).toInt() != captureId)
                    continue;
                const QString path = at.data(model::CaptureListModel::PreviewPathRole).toString();
                if (QFileInfo::exists(path)) {
                    statusBar()->clearMessage();
                    openViewer(guard, at);
                    return;
                }
                break;
            }
            statusBar()->showMessage(tr("Couldn't find this photo's file: it isn't at %1 any more, and no "
                                        "file with the same contents turned up in your library folders.")
                                         .arg(clickedPath),
                                     10000);
        });
        return;
    }

    QVector<ImageViewer::Item> items;
    int start = 0;
    for (int r = 0; r < model->rowCount(); ++r) {
        const QModelIndex idx = model->index(r, 0);
        ImageViewer::Item item;
        item.path = idx.data(model::CaptureListModel::PreviewPathRole).toString();
        item.title = idx.data(model::CaptureListModel::DisplayNameRole).toString();
        item.caption = idx.data(model::CaptureListModel::FullCaptionRole).toString();
        item.captureId = idx.data(model::CaptureListModel::IdRole).toInt();
        item.canBestShot =
            !idx.data(model::CaptureListModel::MatchedNameRole).toString().isEmpty();
        item.bestShot = idx.data(model::CaptureListModel::IsBestShotRole).toBool();
        item.canReject = item.captureId > 0;   // R: rejected in the library
        item.rejected = idx.data(model::CaptureListModel::RejectedRole).toBool();
        item.hasGps = idx.data(model::CaptureListModel::HasGpsRole).toBool();
        item.latitude = idx.data(model::CaptureListModel::LatitudeRole).toDouble();
        item.longitude = idx.data(model::CaptureListModel::LongitudeRole).toDouble();
        item.canIdentify = m_advancedFeatures;
        // From the file name or EXIF only (never a copy's file date).
        item.taken = QDate::fromString(idx.data(model::CaptureListModel::CapturedOnRole).toString().left(10),
                                       Qt::ISODate);
        item.hash = idx.data(model::CaptureListModel::PreviewHashRole).toString();
        item.species = idx.data(model::CaptureListModel::MatchedNameRole).toString();
        item.commonName = idx.data(model::CaptureListModel::MatchedCommonNameRole).toString();
        item.folder = idx.data(model::CaptureListModel::FolderPathRole).toString();
        if (item.path.isEmpty())
            continue;
        if (r == clicked.row())
            start = items.size();
        items.append(item);
    }
    showInViewer(items, start);
}

void MainWindow::showInViewer(const QVector<ImageViewer::Item> &items, int start)
{
    if (items.isEmpty())
        return;

    if (!m_viewer) {
        m_viewer = new ImageViewer(this);
        connect(m_viewer, &ImageViewer::bestShotToggleRequested, this,
                [this](qint64 captureId, bool nominate) {
                    if (captureId <= 0 || !ensureCanEdit())
                        return;
                    catalogue::BestShotStore store(m_app.database().connectionName());
                    if (store.setBestShots({int(captureId)}, nominate) < 0) {
                        statusBar()->showMessage(
                            tr("Could not update best shots: %1").arg(store.error()), 8000);
                        return;
                    }
                    const QList<int> ids{int(captureId)};
                    m_model->applyBestShot(ids, nominate);
                    m_taxonModel->applyBestShot(ids, nominate);
                    m_bestShotModel->reload();
                    updateBestShotsTabText();
                    m_viewer->markBestShot(captureId, nominate);
                    statusBar()->showMessage(nominate
                                                 ? tr("Added to your best shots.")
                                                 : tr("Removed from your best shots."),
                                             4000);
                });
        connect(m_viewer, &ImageViewer::rejectToggleRequested, this, [this](int index, bool reject) {
            ImageViewer::Item item = m_viewer->item(index);
            if (item.captureId <= 0 || !rejectPhotos({int(item.captureId)}, !reject, m_viewer))
                return;
            item.rejected = reject;
            // Renamed: its file's new name.
            QSqlQuery q(QSqlDatabase::database(m_app.database().connectionName(), false));
            q.prepare(QStringLiteral("SELECT path FROM rendition WHERE capture_id = ? ORDER BY (kind = 'raw'), id "
                                     "LIMIT 1"));
            q.addBindValue(item.captureId);
            if (q.exec() && q.next())
                item.path = q.value(0).toString();
            m_viewer->updateItem(index, item);
        });
        // I in the viewer: a suggestion picked becomes the photo's match.
        m_viewer->setIdentifyPanel(new IdentifyPanel(m_app));
        connect(m_viewer, &ImageViewer::taxonChosen, this, [this](int index, const taxonomy::Taxon &taxon) {
            confirmIdentified(m_viewer->item(index).captureId, taxon);
        });
        // Its panel goes with the grids' (P in either).
        connect(m_viewer, &ImageViewer::panelShownChanged, this, &MainWindow::setAllPanelsShown);
        connect(m_viewer, &ImageViewer::showInLibraryRequested, this,
                [this](qint64 captureId) { showCaptureInLibrary(int(captureId)); });
        connect(m_viewer, &ImageViewer::setLocationRequested, this, [this](int index) {
            ImageViewer::Item item = m_viewer->item(index);
            if (item.captureId <= 0 || !setLocationOnMap(QList<int>{int(item.captureId)}))
                return;
            QSqlQuery q(QSqlDatabase::database(m_app.database().connectionName(), false));
            q.prepare(QStringLiteral("SELECT latitude, longitude FROM capture WHERE id = ?"));
            q.addBindValue(item.captureId);
            if (q.exec() && q.next() && !q.value(0).isNull() && !q.value(1).isNull()) {
                item.hasGps = true;
                item.latitude = q.value(0).toDouble();
                item.longitude = q.value(1).toDouble();
                m_viewer->updateItem(index, item);
            }
        });
    }
    // Show before loading the image: on a freshly constructed dialog that has
    // never been shown, resize() in the constructor only records the desired
    // top-level size -- children (including the scroll area's viewport) aren't
    // actually laid out to it until the widget is shown. Calling setItems()
    // first would make its rescale() read the viewport's stale, tiny
    // pre-layout size, scaling the first photo down to a thumbnail that stays
    // wrong until the viewer is reopened.
    m_viewer->show();
    m_viewer->raise();
    m_viewer->activateWindow();
    m_viewer->setItems(items, start);
}

bool MainWindow::ensureCatalogueReachable()
{
    if (m_app.settings().catalogueDescriptor().backend != CatalogueDescriptor::Backend::Postgres)
        return true;

    // Probed on a background thread, exactly like the startup connect flow
    // in main.cpp (Database::probeReachable() over a throwaway connection) --
    // the point is to let a suspended Neon compute wake up here, where the
    // GUI thread stays responsive the whole time, rather than during the
    // first real, synchronous write the caller is about to make, which would
    // block the GUI thread for however long that takes and can look exactly
    // like a hang to the OS.
    CatalogueConnectDialog dialog(this);
    dialog.setCatalogueName(m_app.settings().activeProfile().name);
    dialog.hideUseLocalButton();
    dialog.setStatus(tr("Waking up the shared catalogue…"));
    dialog.show();

    struct ProbeResult
    {
        bool ok = false;
        QString error;
    };

    auto *watcher = new QFutureWatcher<ProbeResult>();
    QEventLoop waitLoop;
    ProbeResult result;
    connect(watcher, &QFutureWatcher<ProbeResult>::finished, &waitLoop, [&] {
        result = watcher->result();
        waitLoop.quit();
    });
    connect(watcher, &QFutureWatcher<ProbeResult>::finished, watcher, &QObject::deleteLater);

    const CatalogueDescriptor descriptor = m_app.settings().catalogueDescriptor();
    watcher->setFuture(QtConcurrent::run([descriptor] {
        ProbeResult r;
        r.ok = Database::probeReachable(descriptor, &r.error);
        return r;
    }));
    waitLoop.exec();
    dialog.close();

    if (!result.ok) {
        m_app.notices().error(tr("Couldn't reach the shared catalogue: %1").arg(result.error),
                              QStringLiteral("catalogue-unreachable"));
        return false;
    }
    return true;
}

void MainWindow::beginTaskProgress(const QString &title, std::function<void()> onCancel)
{
    delete m_taskProgress;
    m_taskProgress = new TaskProgressDialog(title, bool(onCancel), this);
    m_taskProgress->setWindowModality(Qt::ApplicationModal);
    m_taskProgress->setMinimumDuration(0);
    m_taskProgress->setAutoClose(false);
    m_taskProgress->setAutoReset(false);
    if (onCancel) {
        connect(m_taskProgress, &QProgressDialog::canceled, this,
                [onCancel] { onCancel(); });
    }
    m_taskProgress->show();
}

void MainWindow::updateTaskProgress(const QString &phase, int done, int total)
{
    if (!m_taskProgress)
        return;
    m_taskProgress->setLabelText(phase);
    if (total > 0) {
        m_taskProgress->setRange(0, total);
        // A modal QProgressDialog's setValue() processes events, so the
        // task's own finished signal can be delivered right here -- and its
        // handler calls endTaskProgress(), leaving m_taskProgress null.
        m_taskProgress->setValue(done);
        if (!m_taskProgress)
            return;
    } else {
        m_taskProgress->setRange(0, 0);   // busy/indeterminate
    }
    // QProgressDialog hides itself when its Cancel button is pressed, but the
    // task keeps running until it notices -- stay visible until
    // endTaskProgress() so the user can see it hasn't stopped yet.
    if (!m_taskProgress->isVisible())
        m_taskProgress->show();
}

void MainWindow::showTaskCancelling(const QString &label)
{
    if (!m_taskProgress)
        return;
    static_cast<TaskProgressDialog *>(m_taskProgress)->markCancelling();
    updateTaskProgress(label, 0, 0);
}

void MainWindow::endTaskProgress()
{
    if (!m_taskProgress)
        return;
    m_taskProgress->hide();   // not close(): TaskProgressDialog refuses to close by hand
    m_taskProgress->deleteLater();
    m_taskProgress = nullptr;
}

void MainWindow::refreshReferenceTree()
{
    if (!ensureCanEdit())
        return;
    if (m_builder->isRunning() || m_addingTaxon)
        return;
    const int pid = currentProjectId();
    if (pid <= 0) {
        notReady(tr("Refresh Reference Tree needs a reference tree: choose one first."));
        return;
    }
    if (!ensureCatalogueReachable())
        return;

    QSqlQuery q(QSqlDatabase::database(m_app.database().connectionName(), false));
    q.prepare(QStringLiteral(
        "SELECT p.name, rt.name, rt.rank, pl.name, p.root_taxon_inat_id, p.place_inat_id "
        "FROM project p "
        "LEFT JOIN taxon rt ON rt.inat_id = p.root_taxon_inat_id "
        "LEFT JOIN place pl ON pl.inat_id = p.place_inat_id WHERE p.id = ?"));
    q.addBindValue(pid);
    if (!q.exec() || !q.next() || q.value(1).isNull()) {
        m_app.notices().muted(tr("This tree can't be refreshed automatically: it wasn't made from an "
                                 "iNaturalist taxon and place."));
        return;
    }

    taxonomy::ProjectBuilder::Request request;
    request.projectName = q.value(0).toString();
    request.taxonQuery = q.value(1).toString();
    request.rank = q.value(2).toString();
    request.placeQuery = q.value(3).toString();
    // The very taxon and place it was built from, not a new search by name.
    const qint64 rootId = q.value(4).toLongLong();
    if (const auto root = m_app.taxonomyStore().taxaByInatIds({rootId}); root.contains(rootId))
        request.confirmedTaxon = root.value(rootId);
    // Every region it was built for.
    for (qint64 placeId : m_app.taxonomyStore().projectPlaceInatIds(pid)) {
        if (const auto place = m_app.taxonomyStore().placeByInatId(placeId))
            request.confirmedPlaces << *place;
    }

    m_gate.setBusy(m_refreshTreeAction, true);
    statusBar()->showMessage(tr("Refreshing reference tree…"));
    beginTaskProgress(tr("Refreshing Reference Tree"), [this] { m_builder->cancel(); });
    m_builder->start(request);
}

void MainWindow::addTaxonToReferenceTree()
{
    if (!ensureCanEdit())
        return;
    if (m_builder->isRunning() || m_addingTaxon)
        return;
    const int pid = currentProjectId();
    if (pid <= 0) {
        notReady(tr("Add Taxon needs a reference tree: choose one first."));
        return;
    }
    if (!ensureCatalogueReachable())
        return;

    TaxonConfirmDialog dialog(m_app.inat(), QString(), QString(), this,
                              tr("Add Taxon to Reference Tree"));
    if (dialog.exec() != QDialog::Accepted)
        return;
    const auto chosen = dialog.chosenTaxon();
    if (!chosen)
        return;

    addTaxonToTree(pid, chosen->inatId, chosen->name);
}

void MainWindow::addTaxonToTree(int pid, qint64 inatId, const QString &name)
{
    addTaxaToTree(pid, {{inatId, name}});
}

void MainWindow::addTaxaToTree(int pid, const QList<QPair<qint64, QString>> &taxa)
{
    if (taxa.isEmpty())
        return;
    if (m_builder->isRunning() || m_addingTaxon) {
        statusBar()->showMessage(
            tr("Wait for the current reference tree task to finish first."), 6000);
        return;
    }

    m_addingTaxon = true;
    m_gate.setBusy(m_addTaxonAction, true);
    m_newTreeAction->setEnabled(false);
    m_gate.setBusy(m_refreshTreeAction, true);
    m_gate.setBusy(m_deleteTreeAction, true);
    const QString first = taxa.size() == 1 ? tr("Fetching \"%1\" from iNaturalist…").arg(taxa.first().second)
                                           : tr("Fetching %n taxa from iNaturalist…", nullptr, int(taxa.size()));
    statusBar()->showMessage(first);
    beginTaskProgress(first);

    // One at a time, then the tree and the lists once.
    struct Run
    {
        int pid;
        QList<QPair<qint64, QString>> taxa;
        int next = 0;
        int added = 0;
        QStringList failed;
    };
    auto run = std::make_shared<Run>(Run{pid, taxa});
    auto finish = [this, run] {
        m_addingTaxon = false;
        m_gate.setBusy(m_addTaxonAction, false);
        m_newTreeAction->setEnabled(true);
        m_gate.setBusy(m_refreshTreeAction, false);
        m_gate.setBusy(m_deleteTreeAction, false);
        endTaskProgress();
        const int comboIndex = m_projectCombo->findData(run->pid);
        if (run->added > 0 && comboIndex >= 0) {
            if (run->pid == currentProjectId()) {
                const int pid = run->pid;
                mutateTreePreservingState([this, pid] { m_treeModel->setProject(pid); });
                refreshCoverage();
                updateMissingList();
                reloadProjectList();
            } else {
                reloadUntreedTaxa();
            }
        }
        const QString treeName = comboIndex >= 0 ? m_projectCombo->itemText(comboIndex) : QString();
        if (!run->failed.isEmpty() && run->taxa.size() == 1)
            m_app.notices().error(run->failed.first());
        else if (!run->failed.isEmpty())
            m_app.notices().problems(tr("Added %1 of %n taxa to \"%2\".", nullptr, int(run->taxa.size()))
                                         .arg(run->added)
                                         .arg(treeName),
                                     tr("Not added"), run->failed);
        else if (run->taxa.size() == 1)
            statusBar()->showMessage(tr("Added \"%1\" to \"%2\".").arg(run->taxa.first().second, treeName), 6000);
        else
            statusBar()->showMessage(
                tr("Added %n taxa to \"%1\".", nullptr, run->added).arg(treeName), 6000);
    };
    auto step = std::make_shared<std::function<void()>>();
    *step = [this, run, finish, step] {
        if (run->next >= run->taxa.size()) {
            finish();
            *step = nullptr;   // the cycle through the lambda's own copy ends
            return;
        }
        const auto [inatId, name] = run->taxa.at(run->next++);
        if (run->taxa.size() > 1)
            statusBar()->showMessage(tr("Fetching \"%1\" from iNaturalist (%2 of %3)…")
                                         .arg(name)
                                         .arg(run->next)
                                         .arg(run->taxa.size()));
        m_app.inat().fetchTaxon(inatId, [this, run, step, name](pl::net::Outcome<pl::net::TaxonDetail> out) {
            const auto again = [step] {
                if (*step)
                    (*step)();
            };
            if (!out.ok()) {
                run->failed << tr("Could not fetch \"%1\": %2").arg(name, out.error);
                again();
                return;
            }
            // The tree may have been deleted while the (async, non-modal) fetch
            // was in flight. (Switching to another tree is fine: the taxon
            // still goes into the one it was meant for.)
            if (m_projectCombo->findData(run->pid) < 0) {
                run->failed << tr("The reference tree was removed before \"%1\" could be added.").arg(name);
                run->next = int(run->taxa.size());
                again();
                return;
            }
            if (m_app.taxonomyStore().addTaxonWithAncestors(run->pid, out.value.ancestors, out.value.taxon))
                ++run->added;
            else
                run->failed << tr("Couldn't add \"%1\" to the reference tree.").arg(name);
            again();
        });
    };
    (*step)();
}

void MainWindow::fillTreeSelectorMenu(QMenu *menu)
{
    if (currentProjectId() <= 0)
        return;
    menu->addAction(tr("&Rename…"), this, &MainWindow::renameReferenceTree);
    menu->addSeparator();
    menu->addAction(m_refreshTreeAction);
    menu->addAction(m_exportTreeAction);
    menu->addSeparator();
    menu->addAction(m_deleteTreeAction);
}

void MainWindow::renameReferenceTree()
{
    const int pid = currentProjectId();
    if (pid <= 0 || !ensureCanEdit())
        return;
    auto &store = m_app.taxonomyStore();
    const QString current = store.projectName(pid);
    QString name = current;
    while (true) {
        bool ok = false;
        name = QInputDialog::getText(this, tr("Rename Reference Tree"), tr("New name:"),
                                     QLineEdit::Normal, name, &ok)
                   .trimmed();
        if (!ok || name.isEmpty() || name == current)
            return;
        if (!store.projectIdByName(name))
            break;
        QMessageBox::information(this, tr("Rename Reference Tree"),
                                 tr("A reference tree called \"%1\" already exists. Choose "
                                    "another name.")
                                     .arg(name));
    }
    if (!store.renameProject(pid, name)) {
        m_app.notices().error(tr("Couldn't rename the reference tree."));
        return;
    }
    reloadProjectList();   // keeps this tree selected (by id)
    statusBar()->showMessage(tr("Renamed \"%1\" to \"%2\".").arg(current, name), 6000);
}

void MainWindow::deleteReferenceTree()
{
    if (!ensureCanEdit())
        return;
    if (m_builder->isRunning() || m_addingTaxon)
        return;
    const int pid = currentProjectId();
    if (pid <= 0) {
        notReady(tr("Choose the reference tree to delete first."));
        return;
    }

    const QString name = m_projectCombo->currentText();
    Confirm c;
    c.title = tr("Delete Reference Tree");
    c.text = tr("Delete \u201c%1\u201d?").arg(name);
    c.detail = tr("This removes the tree and its coverage tracking. Your photos and any matches already made to "
                  "its taxa are not affected.");
    c.accept = tr("Delete");
    c.risky = true;
    if (!ConfirmDialog::ask(this, c))
        return;

    taxonomy::TaxonomyStore store(m_app.database().connectionName());
    if (!store.deleteProject(pid)) {
        m_app.notices().error(tr("Couldn't delete \"%1\".").arg(name));
        return;
    }

    reloadProjectList();
    statusBar()->showMessage(tr("Deleted \"%1\".").arg(name), 6000);
}

void MainWindow::fetchInfraspecificTaxa()
{
    startInfraspecificFetch(0, QString());   // whole tree
}

void MainWindow::startInfraspecificFetch(qint64 scopeInatId, const QString &scopeName)
{
    if (!ensureCanEdit())
        return;
    if (m_infraFiller->isRunning())
        return;
    const int pid = currentProjectId();
    if (pid <= 0) {
        notReady(tr("Fetch Subspecies/Varieties needs a reference tree: choose one first."));
        return;
    }
    if (!ensureCatalogueReachable())
        return;

    const bool scoped = scopeInatId > 0;
    const QString where = scoped && !scopeName.isEmpty() ? scopeName
                                                         : m_projectCombo->currentText();

    taxonomy::TaxonomyStore store(m_app.database().connectionName());
    const int pendingCount =
        int(store.projectSpeciesNeedingInfraCheck(pid, scopeInatId).size());
    if (pendingCount == 0) {
        m_app.notices().muted(scoped ? tr("No species to check for subspecies under \"%1\".").arg(where)
                                     : tr("Every species in \"%1\" has already been checked for subspecies.")
                                           .arg(where));
        return;
    }

    // No question first: it runs with Stop, and stopping keeps what's fetched.
    m_app.notices().muted(tr("Checking %1 species %2 \"%3\" for subspecies, varieties and hybrids: a few "
                             "requests each, so a large branch takes a while. Stopping keeps what's found; run "
                             "it again to carry on.")
                              .arg(pendingCount)
                              .arg(scoped ? tr("under") : tr("in"))
                              .arg(where));

    m_gate.setBusy(m_fetchInfraAction, true);
    statusBar()->showMessage(tr("Checking species for subspecies/varieties…"));
    beginTaskProgress(tr("Fetching Subspecies/Varieties"), [this] { m_infraFiller->cancel(); });
    m_infraFiller->start(pid, scopeInatId);
}

void MainWindow::setTreeColumnsMode(bool columns, bool resizePanel)
{
    m_treeModeButton->setChecked(!columns);
    m_columnsModeButton->setChecked(columns);
    m_expandAllButton->setEnabled(!columns);
    QWidget *columnsPage = m_columnView->parentWidget();
    const bool wasColumns = m_treeStack->currentWidget() == columnsPage;
    m_treeStack->setCurrentWidget(columns ? columnsPage : static_cast<QWidget *>(m_treeView));
    m_app.settings().setTreeViewMode(columns ? QStringLiteral("columns") : QStringLiteral("tree"));
    if (columns) {
        // Open the columns at the current taxon.
        m_syncingColumns = true;
        m_columnView->setProjectId(currentProjectId());
        const QModelIndex cur = m_treeView->currentIndex();
        m_columnView->setCurrentIndex(cur.isValid() ? cur.sibling(cur.row(), 0) : QModelIndex());
        m_syncingColumns = false;
    } else if (const QModelIndex cur = m_treeView->currentIndex(); cur.isValid()) {
        for (QModelIndex p = cur.parent(); p.isValid(); p = p.parent())
            m_treeView->setExpanded(p, true);
        m_treeView->scrollTo(cur, QAbstractItemView::PositionAtCenter);
    }
    if (!resizePanel || wasColumns == columns || !m_treeDock || m_treeDock->isFloating())
        return;
    // Columns need room: widen the panel, and give it back after.
    if (columns) {
        m_treeWidthBeforeColumns = m_treeDock->width();
        const int wanted = std::min(std::max(1100, m_treeDock->width()), int(width() * 0.65));
        if (wanted > m_treeDock->width())
            resizeDocks({m_treeDock}, {wanted}, Qt::Horizontal);
    } else if (m_treeWidthBeforeColumns > 0) {
        resizeDocks({m_treeDock}, {m_treeWidthBeforeColumns}, Qt::Horizontal);
        m_treeWidthBeforeColumns = 0;
    }
}

void MainWindow::showTreeContextMenu(const QPoint &pos)
{
    const QModelIndex idx = m_treeView->indexAt(pos);
    if (idx.isValid()) {
        showTaxonContextMenu(idx, m_treeView->viewport()->mapToGlobal(pos));
        return;
    }
    // Below the last row: what's for the whole tree.
    QMenu menu(this);
    menu.setToolTipsVisible(true);
    menu.addAction(m_expandAllButton);
    menu.exec(m_treeView->viewport()->mapToGlobal(pos));
}

void MainWindow::showTaxonContextMenu(const QModelIndex &idx, const QPoint &globalPos)
{
    if (!idx.isValid())
        return;

    const qint64 inatId = idx.data(model::TaxonomyTreeModel::InatIdRole).toLongLong();
    if (inatId <= 0)
        return;
    const QString name = idx.data(model::TaxonomyTreeModel::NameRole).toString();

    // Right-click acts on the clicked row, so make it the selection too — the
    // coverage panel and the photo grids follow along.
    m_treeView->setCurrentIndex(idx.sibling(idx.row(), 0));

    QMenu menu(this);
    menu.setToolTipsVisible(true);

    QAction *infra = menu.addAction(tr("Fetch Subspecies/Varieties under \"%1\"…").arg(name));
    infra->setEnabled(!m_infraFiller->isRunning() && currentProjectId() > 0);
    connect(infra, &QAction::triggered, this,
            [this, inatId, name] { startInfraspecificFetch(inatId, name); });

    QAction *groupMatch = menu.addAction(tr("Match Library Against \"%1\"").arg(name));
    groupMatch->setToolTip(
        tr("Re-check unmatched photos, photos waiting in Review Unmatched, and genus-level "
           "matches against the taxa in this group only. Your confirmed decisions are never "
           "changed."));
    groupMatch->setEnabled(!m_app.matchService().isRunning() && currentProjectId() > 0);
    connect(groupMatch, &QAction::triggered, this,
            [this, inatId, name] { startGroupMatch(inatId, name); });

    menu.addSeparator();

    QAction *showPhotos = menu.addAction(tr("Show Photos of This Taxon"));
    connect(showPhotos, &QAction::triggered, this, [this, inatId] {
        selectTaxonInTree(inatId);
        switchToTreeTab(m_tabs->widget(0));   // Photos of Tree Selection
    });

    QAction *openInat = menu.addAction(tr("Open on iNaturalist"));
    connect(openInat, &QAction::triggered, this, [inatId] {
        QDesktopServices::openUrl(
            QUrl(QStringLiteral("https://www.inaturalist.org/taxa/%1").arg(inatId)));
    });

    // Seen, for a species or lower taxon not photographed (the Seen column's tick).
    if (m_treeModel->canMarkSeen(inatId)) {
        menu.addSeparator();
        QAction *seen = menu.addAction(tr("Seen (Not Photographed)"));
        seen->setCheckable(true);
        seen->setChecked(m_treeModel->seenState(inatId).marked);
        seen->setToolTip(tr("Tick it in the Seen column: you've seen it, but have no photo of it yet."));
        connect(seen, &QAction::toggled, this, [this, inatId](bool on) {
            if (m_treeModel->setMarkedSeen(inatId, on) && on && !m_showSeen->isChecked())
                statusBar()->showMessage(tr("Ticked as seen — turn on Seen to see the ticks."), 5000);
        });
    }

    // The whole tree open (not in Columns, where it's disabled).
    menu.addSeparator();
    menu.addAction(m_expandAllButton);

    // Pruning the tree's own root isn't meaningful -- Delete Reference Tree
    // is the action for that -- so this is left off the menu for it.
    const auto rootId = m_app.taxonomyStore().projectRootTaxonInatId(currentProjectId());
    if (!rootId || *rootId != inatId) {
        menu.addSeparator();
        QAction *prune = menu.addAction(tr("Prune from Reference Tree…"));
        connect(prune, &QAction::triggered, this,
                [this, inatId, name] { pruneTaxonFromTree(inatId, name); });
    }

    menu.exec(globalPos);
}

void MainWindow::pruneTaxonFromTree(qint64 inatId, const QString &name)
{
    if (!ensureCanEdit())
        return;
    if (m_addingTaxon)
        return;
    const int pid = currentProjectId();
    if (pid <= 0)
        return;

    auto &store = m_app.taxonomyStore();
    const int count = store.projectPruneCount(pid, inatId);
    if (count <= 0)
        return;

    Confirm c;
    c.title = tr("Prune from Reference Tree");
    c.text = tr("Remove \u201c%1\u201d and %n other taxa from this tree?", nullptr, count - 1).arg(name);
    c.detail = tr("A future refresh won't bring them back. Photos and matches already made are not affected.");
    c.accept = tr("Prune");
    c.risky = true;
    if (!ConfirmDialog::ask(this, c))
        return;

    if (store.pruneTaxonFromProject(pid, inatId) < 0) {
        m_app.notices().error(tr("Couldn't prune \"%1\".").arg(name));
        return;
    }

    mutateTreePreservingState([this, pid] { m_treeModel->setProject(pid); });
    refreshCoverage();
    updateMissingList();
    reloadProjectList();
    statusBar()->showMessage(tr("Pruned \"%1\" from the tree.").arg(name), 6000);
}

void MainWindow::showMissingListContextMenu(const QPoint &pos)
{
    QTreeWidgetItem *item = m_missingList->itemAt(pos);
    if (!item)
        return;
    const qint64 inatId = item->data(0, Qt::UserRole).toLongLong();
    if (inatId <= 0)
        return;

    QMenu menu(this);
    QAction *viewPhoto = menu.addAction(tr("View Reference Photo"));
    connect(viewPhoto, &QAction::triggered, this, [this, inatId] { viewReferencePhoto(inatId); });
    menu.exec(m_missingList->viewport()->mapToGlobal(pos));
}

void MainWindow::viewReferencePhoto(qint64 inatId)
{
    const auto photo = m_app.taxonomyStore().taxonPhoto(inatId);

    if (!m_referencePhotoDialog)
        m_referencePhotoDialog = new ReferencePhotoDialog(m_app.photoCache(), this);
    // Show before loading the photo: on a freshly constructed, never-shown
    // dialog, showTaxon()'s rescale() would read the image label's stale
    // pre-layout size (see the same fix in openViewer() for ImageViewer).
    m_referencePhotoDialog->show();
    m_referencePhotoDialog->raise();
    m_referencePhotoDialog->activateWindow();
    m_referencePhotoDialog->showTaxon(inatId, photo.name, photo.commonName, photo.photoUrl,
                                      photo.attribution);
}

void MainWindow::importChecklist()
{
    if (!ensureCanEdit())
        return;
    if (m_checklistImporter->isRunning())
        return;
    const int pid = currentProjectId();
    if (pid <= 0) {
        notReady(tr("Choose or make a reference tree to import the checklist into first."));
        return;
    }
    if (!ensureCatalogueReachable())
        return;

    const QString path = QFileDialog::getOpenFileName(
        this, tr("Import Checklist CSV"), QDir::homePath(),
        tr("CSV files (*.csv);;All files (*)"));
    if (path.isEmpty())
        return;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        m_app.notices().error(tr("Couldn't read %1.").arg(QDir::toNativeSeparators(path)));
        return;
    }
    const auto entries = checklist::parseChecklistCsv(file.readAll());
    if (entries.isEmpty()) {
        m_app.notices().warn(tr("No usable rows found in %1.").arg(QFileInfo(path).fileName()));
        return;
    }

    const QString source = QInputDialog::getText(
        this, tr("Import Checklist"), tr("Status source label:"), QLineEdit::Normal,
        QFileInfo(path).completeBaseName());

    checklist::ChecklistImporter::Request request;
    request.projectId = pid;
    request.source = source;
    request.entries = entries;

    QSqlQuery q(QSqlDatabase::database(m_app.database().connectionName(), false));
    q.prepare(QStringLiteral("SELECT place_inat_id FROM project WHERE id = ?"));
    q.addBindValue(pid);
    if (q.exec() && q.next() && !q.value(0).isNull())
        request.placeInatId = q.value(0).toLongLong();

    m_gate.setBusy(m_importChecklistAction, true);
    statusBar()->showMessage(tr("Importing %1 checklist rows…").arg(entries.size()));
    beginTaskProgress(tr("Importing Checklist"), [this] { m_checklistImporter->cancel(); });
    m_checklistImporter->start(request);
}

void MainWindow::exportReferenceTree()
{
    const int pid = currentProjectId();
    if (pid <= 0) {
        notReady(tr("Choose the reference tree to export first."));
        return;
    }
    if (!ensureCatalogueReachable())
        return;

    const QString treeName = m_projectCombo->currentText();
    const QString xlsxFilter = tr("Excel workbook (*.xlsx)");
    const QString csvFilter = tr("CSV file (*.csv)");
    QString selectedFilter = xlsxFilter;
    QString path = QFileDialog::getSaveFileName(
        this, tr("Export Reference Tree"),
        QDir(QDir::homePath()).filePath(util::sanitizeFilenameComponent(treeName)
                                        + QStringLiteral(".xlsx")),
        xlsxFilter + QStringLiteral(";;") + csvFilter, &selectedFilter);
    if (path.isEmpty())
        return;
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix != QLatin1String("xlsx") && suffix != QLatin1String("csv"))
        path += selectedFilter == csvFilter ? QStringLiteral(".csv") : QStringLiteral(".xlsx");

    const coverage::ProjectCoverage coverage =
        coverage::computeCoverage(m_app.database().connectionName(), pid, m_photoFilter);
    const treefile::TreeFile file =
        treefile::exportProject(m_app.taxonomyStore(), pid, treeName, &coverage);
    QString error;
    if (!treefile::writeTreeFile(path, file, &error)) {
        m_app.notices().error(tr("Couldn't export the tree: %1").arg(error));
        return;
    }
    statusBar()->showMessage(tr("Exported %n taxa to %1.", nullptr, int(file.rows.size()))
                                 .arg(QFileInfo(path).fileName()),
                             8000);
}

void MainWindow::importReferenceTree()
{
    if (!ensureCanEdit())
        return;
    if (m_treeImporter->isRunning())
        return;
    if (!ensureCatalogueReachable())
        return;

    const QString path = QFileDialog::getOpenFileName(
        this, tr("Import Reference Tree"), QDir::homePath(),
        tr("Reference trees (*.xlsx *.csv);;Excel workbooks (*.xlsx);;CSV files (*.csv);;"
           "All files (*)"));
    if (path.isEmpty())
        return;

    QString error;
    const auto file = treefile::readTreeFile(path, &error);
    if (!file) {
        m_app.notices().error(tr("Couldn't read %1: %2").arg(QFileInfo(path).fileName(), error));
        return;
    }

    int withoutId = 0;
    for (const auto &row : file->rows) {
        if (!row.inatId)
            ++withoutId;
    }
    QString summary = tr("%n taxa in this file.", nullptr, int(file->rows.size()));
    if (withoutId > 0)
        summary += QLatin1Char(' ')
                   + tr("%n without an iNaturalist ID will be looked up online.", nullptr,
                        withoutId);

    QString name = file->name.isEmpty() ? QFileInfo(path).completeBaseName() : file->name;
    while (true) {
        bool ok = false;
        name = QInputDialog::getText(this, tr("Import Reference Tree"),
                                     summary + QStringLiteral("\n\n")
                                         + tr("Name for the new reference tree:"),
                                     QLineEdit::Normal, name, &ok)
                   .trimmed();
        if (!ok || name.isEmpty())
            return;
        if (!m_app.taxonomyStore().projectIdByName(name))
            break;
        QMessageBox::information(this, tr("Import Reference Tree"),
                                 tr("A reference tree called \"%1\" already exists. "
                                    "Choose another name.")
                                     .arg(name));
        name += tr(" (imported)");
    }

    treefile::TreeImporter::Request request;
    request.treeName = name;
    request.file = *file;
    request.defaultSource = QFileInfo(path).completeBaseName();

    m_importTreeAction->setEnabled(false);
    statusBar()->showMessage(tr("Importing reference tree \"%1\"…").arg(name));
    beginTaskProgress(tr("Importing Reference Tree"), [this] { m_treeImporter->cancel(); });
    m_treeImporter->start(request);
}

void MainWindow::importLightroom()
{
    if (!ensureCanEdit())
        return;
    if (m_app.lightroomImporter().isRunning())
        return;
    if (currentProjectId() <= 0) {
        notReady(tr("Import Lightroom Catalog needs a reference tree: choose or make one first."));
        return;
    }
    if (!ensureCatalogueReachable())
        return;

    const QString path = QFileDialog::getOpenFileName(
        this, tr("Import Lightroom Catalog"), QDir::homePath(),
        tr("Lightroom catalogs (*.lrcat);;All files (*)"));
    if (path.isEmpty())
        return;

    m_gate.setBusy(m_importLightroomAction, true);
    statusBar()->showMessage(tr("Importing Lightroom catalog…"));
    beginTaskProgress(tr("Importing Lightroom Catalog"),
                      [this] { m_app.lightroomImporter().cancel(); });
    m_app.lightroomImporter().start(path);
}

void MainWindow::reloadProjectList()
{
    scheduleGuideRefresh();
    const int previous = m_projectCombo->currentData().isValid()
                             ? m_projectCombo->currentData().toInt()
                             : -1;

    QSignalBlocker block(m_projectCombo);
    m_projectCombo->clear();

    if (m_app.database().isOpen()) {
        QSqlQuery q(QSqlDatabase::database(m_app.database().connectionName(), false));
        q.exec(QStringLiteral(
            "SELECT p.id, p.name, "
            "  EXISTS(SELECT 1 FROM project_excluded_taxon pe WHERE pe.project_id = p.id) "
            "FROM project p ORDER BY p.name"));
        while (q.next()) {
            const QString name = q.value(1).toString();
            const bool pruned = q.value(2).toBool();
            m_projectCombo->addItem(pruned ? tr("%1 (customized)").arg(name) : name,
                                    q.value(0).toInt());
            m_projectCombo->setItemData(m_projectCombo->count() - 1, name, kProjectNameRole);
        }
    }

    if (m_projectCombo->count() > 0) {
        int restore = m_projectCombo->findData(previous);
        if (previous < 0) {
            // Opening: the tree chosen in Settings, else the one last used.
            restore = m_projectCombo->findData(m_app.settings().startupTree());
            if (restore < 0)
                restore = m_projectCombo->findData(m_app.settings().lastTree());
        }
        m_projectCombo->setCurrentIndex(restore >= 0 ? restore : 0);
    }

    QList<std::pair<int, QString>> trees;
    for (int i = 0; i < m_projectCombo->count(); ++i)
        trees.append({m_projectCombo->itemData(i).toInt(), m_projectCombo->itemText(i)});
    m_inatView->setTrees(trees, currentProjectId());
    if (m_settingsDialog) {
        QList<std::pair<int, QString>> named;
        for (int i = 0; i < m_projectCombo->count(); ++i)
            named.append({m_projectCombo->itemData(i).toInt(), m_projectCombo->itemData(i, kProjectNameRole).toString()});
        m_settingsDialog->setTrees(named);
    }

    if (m_projectCombo->count() == 0) {
        m_treeModel->setProject(-1);
        refreshCoverage();
        return;
    }
    m_treeModel->setProject(m_projectCombo->currentData().toInt());
    m_treeView->expandToDepth(1);
    refreshCoverage();
}

void MainWindow::startMatch(bool everything)
{
    if (!ensureCanEdit())
        return;
    if (m_app.matchService().isRunning() || m_matchAfterScanPending)
        return;
    if (m_model->captureCount() == 0 && m_app.settings().watchedRoots().isEmpty()) {
        notReady(tr("Match Library needs photos: add a folder with Library \u2192 Add Folder to Library\u2026"));
        return;
    }
    beginMatchProgress(everything ? tr("Re-match Everything") : tr("Match Library"));
    scanThenMatch([this, everything] {
        m_groupMatchName.clear();
        m_matchingDownload = false;
        if (everything)
            m_app.matchService().startEverything();
        else
            m_app.matchService().start();
    });
}

void MainWindow::scanThenMatch(std::function<void()> startMatching)
{
    // Matching reads the names recorded by the last scan, so a rename or
    // move the folder watcher hasn't caught up with yet (a renamed folder
    // especially) would otherwise be matched under its old name. Unchanged
    // files aren't re-read, so this scan is normally quick.
    if (m_app.settings().watchedRoots().isEmpty()) {
        startMatching();
        return;
    }
    m_matchAfterScanPending = true;
    m_gate.setBusy(m_matchAction, true);
    statusBar()->showMessage(tr("Checking the library for changes before matching…"));
    requestScan([this, startMatching = std::move(startMatching)] {
        m_matchAfterScanPending = false;
        m_gate.setBusy(m_matchAction, false);
        if (m_matchCancelled) {
            endMatchProgress();
            statusBar()->showMessage(tr("Matching cancelled."), 6000);
            return;
        }
        if (!m_lastScanCompleted) {
            endMatchProgress();
            statusBar()->showMessage(
                tr("Matching skipped — the library scan didn't finish, so some names could "
                   "be out of date."),
                10000);
            return;
        }
        if (m_app.matchService().isRunning()) {
            endMatchProgress();
            return;
        }
        startMatching();
    });
}

void MainWindow::beginMatchProgress(const QString &title)
{
    m_matchProgressActive = true;
    m_matchCancelled = false;
    beginTaskProgress(title, [this] {
        m_matchCancelled = true;
        if (m_app.scanService().isRunning())
            m_app.scanService().cancel();
        if (m_app.matchService().isRunning())
            m_app.matchService().cancel();
        showTaskCancelling(tr("Cancelling…"));
    });
    updateTaskProgress(m_app.settings().watchedRoots().isEmpty()
                           ? tr("Matching…")
                           : tr("Checking the library for changes…"),
                       0, 0);
}

void MainWindow::endMatchProgress()
{
    if (!m_matchProgressActive)
        return;
    m_matchProgressActive = false;
    endTaskProgress();
}

void MainWindow::resolveStaleDecisions(const QList<match::StaleDecision> &stale)
{
    StaleMatchDialog dialog(stale, this);
    if (dialog.exec() != QDialog::Accepted)
        return;

    match::MatchReviewer reviewer(m_app.database().connectionName());
    int moved = 0, kept = 0;
    for (const match::StaleDecision &s : dialog.toReassociate()) {
        if (reviewer.confirm(s.captureId, s.suggestedInatId, false))
            ++moved;
    }
    for (const match::StaleDecision &s : dialog.toKeep()) {
        if (reviewer.keepDecision(s.captureId))
            ++kept;
    }

    m_taxonModel->reload();
    m_model->reload();
    m_bestShotModel->reload();
    m_reviewPane->reload();
    updateEmptyState();
    refreshCoverage();
    updateReviewTabText();
    updateBestShotsTabText();
    statusBar()->showMessage(tr("Re-associated %1 renamed photo(s); kept %2 as identified.")
                                 .arg(moved)
                                 .arg(kept),
                             8000);
}

void MainWindow::startGroupMatch(qint64 inatId, const QString &name)
{
    if (!ensureCanEdit())
        return;
    if (m_app.matchService().isRunning() || m_matchAfterScanPending)
        return;
    const int pid = currentProjectId();
    if (pid <= 0 || !ensureCatalogueReachable())
        return;

    const QList<qint64> ids = m_app.taxonomyStore().projectSubtreeTaxonIds(pid, inatId);
    if (ids.isEmpty()) {
        statusBar()->showMessage(tr("\"%1\" has no taxa in this tree to match against.").arg(name),
                                 6000);
        return;
    }
    beginMatchProgress(tr("Match Library Against \"%1\"").arg(name));
    scanThenMatch([this, name, group = QSet<qint64>(ids.begin(), ids.end())] {
        m_groupMatchName = name;
        m_matchingDownload = false;
        m_app.matchService().start(group);
    });
}

void MainWindow::newReferenceTree()
{
    if (!ensureCanEdit())
        return;
    if (m_builder->isRunning())
        return;
    if (!ensureCatalogueReachable())
        return;

    // The group and region are picked from iNaturalist's own matches in the
    // dialog, so they arrive confirmed: nothing more to ask.
    NewProjectDialog dialog(m_app.inat(), this, &m_app.tileCache());
    if (dialog.exec() != QDialog::Accepted)
        return;
    const taxonomy::ProjectBuilder::Request request = dialog.request();

    m_newTreeAction->setEnabled(false);
    m_builderIsNewTree = true;
    statusBar()->showMessage(tr("Building reference tree…"));
    beginTaskProgress(tr("Building Reference Tree"), [this] { m_builder->cancel(); });
    m_builder->start(request);
}


void MainWindow::uploadSelection(QListView *grid)
{
    QList<int> ids;
    for (const QModelIndex &s : grid->selectionModel()->selectedIndexes())
        ids << s.data(model::CaptureListModel::IdRole).toInt();
    if (ids.isEmpty())
        return;
    m_viewInatAction->setChecked(true);
    m_inatView->showUploadPage();
    m_inatView->uploadPage()->addCaptures(ids);
}

CaptureGridPage *MainWindow::wrapGrid(QListView *grid, QAbstractItemModel *model, const QString &viewKey,
                                      QWidget *gridArea)
{
    auto *page = new CaptureGridPage(grid, gridArea, this);
    page->setThumbSize(m_app.settings().gridThumbSize(viewKey));
    // Its order: newest or oldest first, or by species; each grid its own.
    page->setSort(m_app.settings().gridSort(viewKey));
    if (auto *captures = qobject_cast<model::CaptureListModel *>(model)) {
        captures->setSort(model::CaptureListModel::Sort(page->sort()));
        connect(page, &CaptureGridPage::sortChanged, this, [this, captures, viewKey](int sort) {
            captures->setSort(model::CaptureListModel::Sort(sort));
            m_app.settings().setGridSort(viewKey, sort);
        });
    }
    page->setPanelShown(m_app.settings().gridPanelShown());
    page->setAdvanced(m_advancedFeatures);
    connect(page, &CaptureGridPage::thumbSizeChanged, this,
            [this, viewKey](int px) { m_app.settings().setGridThumbSize(viewKey, px); });
    // One setting for every grid, and the species lists: they all follow.
    connect(page, &CaptureGridPage::panelShownChanged, this, &MainWindow::setAllPanelsShown);
    connect(page, &CaptureGridPage::actionRequested, this,
            [this, grid, model](CapturePanel::Action action) { gridAction(grid, model, int(action)); });
    m_gridPages << page;
    return page;
}

void MainWindow::setAllPanelsShown(bool shown)
{
    m_app.settings().setGridPanelShown(shown);
    for (CaptureGridPage *p : std::as_const(m_gridPages))
        p->setPanelShown(shown);
    for (TaxonListPage *p : std::as_const(m_taxonPages))
        p->setPanelShown(shown);
    if (m_inatView)
        m_inatView->setPanelShown(shown);
    if (m_viewer && m_viewer->panelShown() != shown)
        m_viewer->setPanelShown(shown);
}

TaxonListPage *MainWindow::wrapTaxonList(QWidget *content, TabHeader *header, bool withPanel)
{
    auto *page = new TaxonListPage(content, header, withPanel ? new TaxonPanel(&m_app.photoCache()) : nullptr, this);
    page->setPanelShown(m_app.settings().gridPanelShown());
    connect(page, &TaxonListPage::panelShownChanged, this, &MainWindow::setAllPanelsShown);
    if (withPanel) {
        connect(page, &TaxonListPage::actionRequested, this,
                [this](TaxonPanel::Action action, qint64 id) { taxonAction(int(action), id); });
        // What the panel shows: the tree's coverage, the life list, and the
        // reference photo the taxonomy cache knows of.
        page->setInfoSource([this](qint64 inatId) {
            TaxonPanel::Info info;
            info.inatId = inatId;
            if (const auto it = m_coverage.byTaxon.constFind(inatId); it != m_coverage.byTaxon.constEnd()) {
                info.name = it->name;
                info.commonName = it->commonName;
                info.rank = it->rank;
                info.status = it->status;
                info.introduced = it->introduced;
                info.photoCount = it->captureCount;
            }
            const auto photo = m_app.taxonomyStore().taxonPhoto(inatId);
            if (photo.found) {
                if (info.name.isEmpty())
                    info.name = photo.name;
                if (info.commonName.isEmpty())
                    info.commonName = photo.commonName;
                info.photoUrl = photo.photoUrl;
                info.attribution = photo.attribution;
            }
            if (m_lifeListPage) {
                if (const auto entry = m_lifeListPage->entry(inatId)) {
                    info.firstOn = entry->firstOn;
                    info.firstPlace = entry->locality;
                    info.photoCount = std::max(info.photoCount, entry->photoCount);
                    if (info.rank.isEmpty())
                        info.rank = entry->rank;
                }
            }
            return info;
        });
    } else {
        connect(page, &TaxonListPage::actionRequested, this,
                [this](TaxonPanel::Action action, qint64 id) { untreedAction(int(action), id); });
    }
    m_taxonPages << page;
    return page;
}

void MainWindow::taxonAction(int action, qint64 inatId)
{
    if (inatId <= 0)
        return;
    switch (TaxonPanel::Action(action)) {
    case TaxonPanel::Action::ShowInTree:
        selectTaxonInTree(inatId);
        if (m_treeView)
            m_treeView->setFocus(Qt::OtherFocusReason);
        break;
    case TaxonPanel::Action::ShowPhotos:
        selectTaxonInTree(inatId);
        switchToTreeTab(m_tabs->widget(0));   // Photos of Tree Selection
        break;
    case TaxonPanel::Action::ViewLarger:
        viewReferencePhoto(inatId);
        break;
    case TaxonPanel::Action::OpenInat:
        QDesktopServices::openUrl(QUrl(QStringLiteral("https://www.inaturalist.org/taxa/%1").arg(inatId)));
        break;
    }
}

void MainWindow::untreedAction(int action, qint64 inatId)
{
    switch (TaxonPanel::Action(action)) {
    case TaxonPanel::Action::ShowInTree:   // Enter: the tab's button (add it to the tree, or reassign)
        if (m_untreedAddButton->isEnabled())
            m_untreedAddButton->click();
        break;
    case TaxonPanel::Action::ShowPhotos:   // S: over to its photos, beside the list
        if (m_untreedGrid->isVisible()) {
            m_untreedGrid->setFocus(Qt::OtherFocusReason);
            if (!m_untreedGrid->currentIndex().isValid() && m_untreedModel->rowCount() > 0)
                m_untreedGrid->setCurrentIndex(m_untreedModel->index(0, 0));
        }
        break;
    case TaxonPanel::Action::ViewLarger:
        if (inatId > 0)
            viewReferencePhoto(inatId);
        break;
    case TaxonPanel::Action::OpenInat:
        if (inatId > 0)
            QDesktopServices::openUrl(QUrl(QStringLiteral("https://www.inaturalist.org/taxa/%1").arg(inatId)));
        break;
    }
}

void MainWindow::gridAction(QListView *grid, QAbstractItemModel *model, int action)
{
    using Action = CapturePanel::Action;
    const QModelIndexList selected = grid->selectionModel()->selectedIndexes();
    QModelIndex current = grid->currentIndex();
    if (!current.isValid() && !selected.isEmpty())
        current = selected.constFirst();
    switch (Action(action)) {
    case Action::FullSize:
        openViewer(model, current);
        break;
    case Action::BestShot: {
        // As the right-click menu: add while some identified ones aren't starred.
        int best = 0, matched = 0;
        for (const QModelIndex &s : selected) {
            best += s.data(model::CaptureListModel::IsBestShotRole).toBool() ? 1 : 0;
            matched += s.data(model::CaptureListModel::MatchedNameRole).toString().isEmpty() ? 0 : 1;
        }
        if (matched > best)
            setBestShotForSelection(grid, true);
        else if (best > 0)
            setBestShotForSelection(grid, false);
        break;
    }
    case Action::SetLocation:
        if (!selected.isEmpty())
            setLocationOnMap(grid);
        break;
    case Action::MatchInat:
        if (m_advancedFeatures && !selected.isEmpty())
            matchWithInatObservation(grid);
        break;
    case Action::Upload:
        if (m_advancedFeatures)
            uploadSelection(grid);
        break;
    case Action::Reveal:
        if (const QString path = current.data(model::CaptureListModel::PreviewPathRole).toString(); !path.isEmpty())
            revealInFileManager(path);
        break;
    case Action::Reject:
        rejectSelection(grid);
        break;
    case Action::LookForIt:
    case Action::RemoveMissing: {
        // The selected photos whose files are gone (the panel counts the same).
        QList<int> ids;
        QModelIndexList on = selected;
        if (on.isEmpty() && current.isValid())
            on << current;
        for (const QModelIndex &s : std::as_const(on))
            if (s.column() == 0 && CaptureDelegate::isMissing(s))
                ids << s.data(model::CaptureListModel::IdRole).toInt();
        if (!ids.isEmpty())
            missingPhotos(ids, Action(action) == Action::LookForIt ? MissingStart::Look : MissingStart::Remove);
        break;
    }
    }
}

QListView *MainWindow::makeCaptureGrid(QAbstractItemModel *model)
{
    auto *grid = new QListView(this);
    grid->setModel(model);
    grid->setViewMode(QListView::IconMode);
    grid->setResizeMode(QListView::Adjust);
    grid->setMovement(QListView::Static);
    grid->setUniformItemSizes(true);
    grid->setSelectionMode(QAbstractItemView::ExtendedSelection);
    grid->setEditTriggers(QAbstractItemView::NoEditTriggers);   // read-only grid; no renaming
    grid->setIconSize(QSize(192, 192));
    grid->setGridSize(QSize(212, 232));
    grid->setWordWrap(true);
    grid->setSpacing(6);

    grid->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(grid, &QWidget::customContextMenuRequested, this, [this, grid](const QPoint &pos) {
        const QModelIndex idx = grid->indexAt(pos);
        if (!idx.isValid())
            return;
        // Right-click doesn't extend a selection: if the clicked photo isn't
        // already selected, act on it alone.
        if (!grid->selectionModel()->isSelected(idx))
            grid->setCurrentIndex(idx);

        const QModelIndexList sel = grid->selectionModel()->selectedIndexes();
        const int selected = sel.size();
        const QString path = idx.data(model::CaptureListModel::PreviewPathRole).toString();

        int nBest = 0, nMatched = 0;
        for (const QModelIndex &s : sel) {
            if (s.data(model::CaptureListModel::IsBestShotRole).toBool())
                ++nBest;
            if (!s.data(model::CaptureListModel::MatchedNameRole).toString().isEmpty())
                ++nMatched;
        }

        QMenu menu(grid);
        menu.setToolTipsVisible(true);
        QAction *reveal = menu.addAction(tr("Open in File Manager"));
        reveal->setEnabled(!path.isEmpty());
        connect(reveal, &QAction::triggered, this, [path] { revealInFileManager(path); });
        QList<int> onlineIds;
        for (const QModelIndex &s : sel) {
            if (CaptureDelegate::isOnlineOnly(s.data(model::CaptureListModel::PreviewPathRole).toString()))
                onlineIds << s.data(model::CaptureListModel::IdRole).toInt();
        }
        if (!onlineIds.isEmpty()) {
            QAction *download = menu.addAction(
                tr("Download to This Computer (%Ln)", nullptr, int(onlineIds.size())));
            download->setToolTip(tr("These photos are kept online only; download them and keep "
                                    "them here"));
            connect(download, &QAction::triggered, this, [this, onlineIds] {
                fetchPhotos(onlineOnlyRenditions(onlineIds), {});
            });
        }

        menu.addSeparator();
        QAction *addBest = menu.addAction(
            selected == 1 && nMatched == 1
                ? tr("Add to Best Shots of %1")
                      .arg(idx.data(model::CaptureListModel::MatchedNameRole).toString())
                : tr("Add to Best Shot of Species"));
        addBest->setEnabled(nMatched > nBest);
        connect(addBest, &QAction::triggered, this,
                [this, grid] { setBestShotForSelection(grid, true); });

        QAction *removeBest = menu.addAction(tr("Remove from Best Shot of Species"));
        removeBest->setEnabled(nBest > 0);
        connect(removeBest, &QAction::triggered, this,
                [this, grid] { setBestShotForSelection(grid, false); });
        int nRejected = 0;
        for (const QModelIndex &s : sel)
            nRejected += s.data(model::CaptureListModel::RejectedRole).toBool() ? 1 : 0;
        QAction *reject = menu.addAction(nRejected == sel.size() && nRejected > 0 ? tr("Keep (Bring Back)")
                                                                                  : tr("Reject…"));
        reject->setShortcut(QKeySequence(Qt::Key_R));
        reject->setToolTip(tr("Hide them everywhere photos are shown; nothing is deleted. The Rejected filter "
                              "shows them again."));
        connect(reject, &QAction::triggered, this, [this, grid] { rejectSelection(grid); });

        menu.addSeparator();
        // The species and/or coordinates of one of the user's own iNat
        // observations, matched by eye -- for photos with a date to search by.
        QAction *matchInat = menu.addAction(tr("Attempt to Match with iNat Observation to Fetch Data…"));
        bool anyDated = false;
        for (const QModelIndex &s : sel)
            anyDated = anyDated || !s.data(model::CaptureListModel::CapturedOnRole).toString().isEmpty();
        const bool haveUser = !m_app.settings().inatUsername().isEmpty();
        matchInat->setEnabled(anyDated && haveUser);
        matchInat->setToolTip(!haveUser ? tr("Needs your iNaturalist username: iNaturalist Tools \u2192 "
                                             "iNaturalist Account.")
                              : anyDated ? tr("Find your iNaturalist observation of these photos, by its "
                                              "photo, and take its species and/or coordinates.")
                                         : tr("Needs photos with a date taken, to find the observation by."));
        connect(matchInat, &QAction::triggered, this, [this, grid] { matchWithInatObservation(grid); });
        QAction *upload = menu.addAction(tr("Upload to iNaturalist…"));
        upload->setToolTip(tr("Send these photos to your iNaturalist account as new observations, from "
                              "the Upload Observations tab."));
        connect(upload, &QAction::triggered, this, [this, grid] { uploadSelection(grid); });
        // Already on iNaturalist (posted from the app or website): out of
        // To upload, remembered.
        QMenu *onInat = menu.addMenu(tr("Already on iNaturalist"));
        onInat->setToolTipsVisible(true);
        const auto selectedIds = [grid] {
            QList<int> ids;
            for (const QModelIndex &s : grid->selectionModel()->selectedIndexes())
                ids << s.data(model::CaptureListModel::IdRole).toInt();
            return ids;
        };
        const auto afterMarking = [this] {
            m_model->reload();
            m_taxonModel->reload();
            m_inatView->presencePage()->reload();
        };
        QAction *markOn = onInat->addAction(tr("Mark as On iNaturalist…"));
        markOn->setToolTip(tr("They're on your iNaturalist account already: they leave To upload. Give the "
                              "observation's number or link to link them to it."));
        connect(markOn, &QAction::triggered, this, [this, selectedIds, afterMarking] {
            if (!ensureCanEdit())
                return;
            const QList<int> ids = selectedIds();
            bool ok = false;
            const QString text = QInputDialog::getText(
                this, tr("Mark as On iNaturalist"),
                tr("%n photo(s) are on iNaturalist already. The observation's number or link (optional):",
                   nullptr, int(ids.size())),
                QLineEdit::Normal, QString(), &ok);
            if (!ok)
                return;
            static const QRegularExpression number(QStringLiteral("(\\d{3,})\\s*/?\\s*$"));
            const QRegularExpressionMatch m = number.match(text.trimmed());
            const qint64 observation = m.hasMatch() ? m.captured(1).toLongLong() : 0;
            if (!text.trimmed().isEmpty() && observation <= 0) {
                m_app.notices().warn(tr("\u201c%1\u201d isn't an observation number or link.").arg(text.trimmed()));
                return;
            }
            inat::PresenceStore::markOnInat(m_app.database().connectionName(), ids, observation,
                                            inat::PresenceConfidence::None, QString(), QStringLiteral("user"));
            afterMarking();
            statusBar()->showMessage(tr("%n photo(s) marked as on iNaturalist.", nullptr, int(ids.size())), 6000);
        });
        QAction *markNot = onInat->addAction(tr("Mark as Not on iNaturalist"));
        markNot->setToolTip(tr("They aren't there: Already on iNaturalist? won't suggest them again."));
        connect(markNot, &QAction::triggered, this, [this, selectedIds, afterMarking] {
            if (!ensureCanEdit())
                return;
            inat::PresenceStore::markNotOnInat(m_app.database().connectionName(), selectedIds());
            afterMarking();
        });
        QAction *clearMark = onInat->addAction(tr("Clear iNaturalist Mark"));
        clearMark->setToolTip(tr("Forget what was decided about them (a photo uploaded from PhotoLife keeps its "
                                 "observation)."));
        connect(clearMark, &QAction::triggered, this, [this, selectedIds, afterMarking] {
            if (!ensureCanEdit())
                return;
            inat::PresenceStore::clearStatus(m_app.database().connectionName(), selectedIds());
            afterMarking();
        });
        // Basic features: none of the iNaturalist ones.
        matchInat->setVisible(m_advancedFeatures);
        upload->setVisible(m_advancedFeatures);
        onInat->menuAction()->setVisible(m_advancedFeatures);
        QAction *locate = menu.addAction(tr("Set Location on Map…"));
        locate->setToolTip(tr("Put a pin on a map where these photos were taken, or move it: written "
                              "into a JPEG, an .xmp sidecar beside a RAW, and the catalogue."));
        connect(locate, &QAction::triggered, this, [this, grid] { setLocationOnMap(grid); });
        QList<int> chosen;
        int withGps = 0, located = 0;
        for (const QModelIndex &s : sel) {
            chosen << s.data(model::CaptureListModel::IdRole).toInt();
            if (s.data(model::CaptureListModel::HasGpsRole).toBool()) {
                ++withGps;
                located = chosen.constLast();
            }
        }
        QAction *copyLoc = menu.addAction(tr("Copy Location"));
        copyLoc->setEnabled(sel.size() == 1 && withGps == 1);
        copyLoc->setToolTip(tr("Copy where this photo was taken, to paste on others (or anywhere else, as "
                               "\"latitude, longitude\")."));
        connect(copyLoc, &QAction::triggered, this, [this, located] { copyLocation(located); });
        const std::optional<QPointF> clip = geo::parseLatLon(QApplication::clipboard()->text());
        QAction *pasteLoc = menu.addAction(clip ? tr("Paste Location (%1)").arg(geo::formatLatLon(clip->y(), clip->x()))
                                                : tr("Paste Location"));
        pasteLoc->setEnabled(clip.has_value());
        pasteLoc->setToolTip(clip ? tr("Give these photos the copied location, as Set Location on Map does.")
                                  : tr("Copy a location first: from a photo, or as \"latitude, longitude\" "
                                       "from a map."));
        connect(pasteLoc, &QAction::triggered, this, [this, chosen] { pasteLocation(chosen); });
        QAction *fromGpx = menu.addAction(tr("Create Geotag from GPX…"));
        fromGpx->setToolTip(tr("Give these photos the positions a GPS track (.gpx) recorded at the times they "
                               "were taken."));
        fromGpx->setEnabled(onlineIds.size() < sel.size());
        connect(fromGpx, &QAction::triggered, this, [this, chosen] { geotagFromGpx(chosen); });

        menu.addSeparator();
        QAction *rename = menu.addAction(tr("Rename Files on Drive…"));
        rename->setEnabled(onlineIds.size() < sel.size());
        rename->setToolTip(onlineIds.size() < sel.size()
                               ? tr("Rename these photos' actual files on your drive (and, if you like, their "
                                    "folder).")
                               : tr("These photos are kept online only: download them to rename them."));
        connect(rename, &QAction::triggered, this, [this, grid] { renameOnDrive(grid); });
        if (!m_lastRename.isEmpty()) {
            QAction *undo = menu.addAction(tr("Undo Last Rename on Drive"));
            undo->setToolTip(tr("Put back the names the last Rename Files on Drive gave."));
            connect(undo, &QAction::triggered, this, &MainWindow::undoLastRename);
        }

        menu.addSeparator();
        QAction *remove = menu.addAction(
            selected > 1 ? tr("Remove %1 Photos from PhotoLife…").arg(selected)
                         : tr("Remove Photo from PhotoLife…"));
        connect(remove, &QAction::triggered, this, [this, grid] { removeSelectedCaptures(grid); });

        menu.exec(grid->viewport()->mapToGlobal(pos));
    });

    return grid;
}

void MainWindow::setBestShotForSelection(QListView *grid, bool nominate)
{
    if (!ensureCanEdit())
        return;
    QList<int> ids;
    int skipped = 0;
    const QModelIndexList selected = grid->selectionModel()->selectedIndexes();
    for (const QModelIndex &idx : selected) {
        const int id = idx.data(model::CaptureListModel::IdRole).toInt();
        if (id <= 0 || ids.contains(id))
            continue;
        if (nominate
            && idx.data(model::CaptureListModel::MatchedNameRole).toString().isEmpty()) {
            ++skipped;
            continue;
        }
        ids.append(id);
    }
    if (ids.isEmpty()) {
        if (skipped > 0)
            statusBar()->showMessage(
                tr("Identify a photo before adding it to your best shots."), 6000);
        return;
    }

    catalogue::BestShotStore store(m_app.database().connectionName());
    const int changed = store.setBestShots(ids, nominate);
    if (changed < 0) {
        statusBar()->showMessage(
            tr("Could not update best shots: %1").arg(store.error()), 8000);
        return;
    }

    m_model->applyBestShot(ids, nominate);
    m_taxonModel->applyBestShot(ids, nominate);
    m_bestShotModel->reload();
    updateBestShotsTabText();

    if (nominate) {
        QString msg = tr("Added %n photo(s) to your best shots.", nullptr, int(ids.size()));
        if (skipped > 0)
            msg += QLatin1Char(' ')
                   + tr("%n unidentified photo(s) skipped.", nullptr, skipped);
        statusBar()->showMessage(msg, 6000);
    } else {
        statusBar()->showMessage(
            tr("Removed %n photo(s) from your best shots.", nullptr, int(ids.size())), 6000);
    }
}

void MainWindow::rejectSelection(QListView *grid)
{
    QList<int> ids;
    int rejected = 0;
    QModelIndexList on = grid->selectionModel()->selectedIndexes();
    if (on.isEmpty() && grid->currentIndex().isValid())
        on << grid->currentIndex();
    for (const QModelIndex &idx : std::as_const(on)) {
        const int id = idx.data(model::CaptureListModel::IdRole).toInt();
        if (id <= 0 || ids.contains(id))
            continue;
        ids << id;
        rejected += idx.data(model::CaptureListModel::RejectedRole).toBool() ? 1 : 0;
    }
    if (!ids.isEmpty())
        rejectPhotos(ids, rejected == ids.size());
}

bool MainWindow::rejectPhotos(const QList<int> &ids, bool keep, QWidget *dialogParent)
{
    if (ids.isEmpty() || !ensureCanEdit())
        return false;
    bool rename = m_app.settings().rejectRename();
    if (!keep && m_app.settings().rejectAsk()) {
        RejectPhotosDialog::Input in;
        in.photos = int(ids.size());
        QStringList marks;
        for (int id : ids)
            marks << QString::number(id);
        const QString idList = marks.join(QLatin1Char(','));
        QSqlQuery q(QSqlDatabase::database(m_app.database().connectionName(), false));
        if (q.exec(QStringLiteral("SELECT path FROM rendition WHERE capture_id = %1 ORDER BY (kind = 'raw') DESC, id "
                                  "LIMIT 1")
                       .arg(ids.first()))
            && q.next())
            in.exampleFile = QFileInfo(q.value(0).toString()).fileName();
        if (q.exec(QStringLiteral("SELECT COUNT(*) FROM capture c WHERE c.id IN (%1) AND (c.inat_observation_id IS NOT "
                                  "NULL OR EXISTS (SELECT 1 FROM capture_inat_status s WHERE s.capture_id = c.id AND "
                                  "s.status = 'on_inat'))")
                       .arg(idList))
            && q.next())
            in.onInat = q.value(0).toInt();
        if (q.exec(QStringLiteral("SELECT COUNT(*) FROM best_shot WHERE capture_id IN (%1)").arg(idList)) && q.next())
            in.bestShots = q.value(0).toInt();
        RejectPhotosDialog dialog(in, m_app.settings(), dialogParent ? dialogParent : this);
        if (dialog.exec() != QDialog::Accepted)
            return false;
        rename = dialog.renameFiles();
    }
    return applyReject(ids, keep, rename);
}

bool MainWindow::applyReject(const QList<int> &ids, bool keep, bool rename)
{
    catalogue::RejectStore store(m_app.database().connectionName());
    const catalogue::RejectStore::Outcome out = keep ? store.keep(ids) : store.reject(ids, rename);
    if (out.changed == 0) {
        if (!store.error().isEmpty())
            m_app.notices().post({tr("Couldn't change the rejects: %1").arg(store.error()), QStringLiteral("error")});
        return false;
    }

    reloadAfterLibraryChange();
    updateUnmatchedHint();

    Notice n;
    n.key = QStringLiteral("reject");
    if (keep)
        n.text = out.renamed > 0 ? tr("Brought back %n photo(s), with their old file names.", nullptr, out.changed)
                                 : tr("Brought back %n photo(s).", nullptr, out.changed);
    else
        n.text = out.renamed > 0
                     ? tr("Rejected %n photo(s) and renamed their files “REJECT - …”. The Rejected "
                          "filter shows them.",
                          nullptr, out.changed)
                     : tr("Rejected %n photo(s): hidden, nothing deleted. The Rejected filter shows them.", nullptr,
                          out.changed);
    if (!out.failures.isEmpty()) {
        n.tone = QStringLiteral("warn");
        n.text += QLatin1Char(' ') + tr("%n couldn't be renamed.", nullptr, int(out.failures.size()));
        n.detailsTitle = tr("Not renamed");
        n.details = out.failures;
    }
    const bool renamed = out.renamed > 0;
    n.actions << NoticeAction{tr("Undo"), [this, ids, keep, renamed] { applyReject(ids, !keep, renamed); }};
    m_app.notices().post(n);
    return true;
}

void MainWindow::removeSelectedCaptures(QListView *grid)
{
    QList<int> ids;
    const QModelIndexList selected = grid->selectionModel()->selectedIndexes();
    for (const QModelIndex &idx : selected) {
        const int id = idx.data(model::CaptureListModel::IdRole).toInt();
        if (id > 0 && !ids.contains(id))
            ids.append(id);
    }
    if (ids.isEmpty())
        return;

    Confirm c;
    c.title = tr("Remove from PhotoLife");
    c.text = tr("Remove %n photo(s) from PhotoLife's catalogue?", nullptr, int(ids.size()));
    c.detail = tr("No files are deleted from your drive: this only drops the catalogue entry, its thumbnail and "
                  "any match. A rescan re-imports photos whose files are still present.");
    c.accept = tr("Remove");
    c.risky = true;
    if (!ConfirmDialog::ask(this, c))
        return;

    scan::CatalogueMaintenance maint(m_app.database().connectionName());
    const int removed = maint.forgetCaptures(ids);
    if (removed <= 0) {
        statusBar()->showMessage(
            tr("Could not remove the selected photos: %1").arg(maint.error()), 8000);
        return;
    }

    m_model->reload();
    m_taxonModel->reload();
    m_bestShotModel->reload();
    m_reviewPane->reload();
    updateEmptyState();
    refreshCoverage();
    updateReviewTabText();
    updateBestShotsTabText();
    statusBar()->showMessage(
        tr("Removed %n photo(s) from the catalogue.", nullptr, removed), 6000);
}

// When a photo was taken, to the second, from its own EXIF (the catalogue
// often has just the date its file name gives), else the catalogue's time.
// Held as UTC: a clock reading, compared without zone rules.
static QDateTime photoTakenAt(const QString &path, const QString &capturedOn)
{
    QDateTime when;
    if (QFileInfo::exists(path)) {
        if (!scan::FileScanner::rawExtensions().contains(QFileInfo(path).suffix().toLower())) {
            when = scan::readJpegExif(path).dateTimeOriginal;
        } else if (raw::isAvailable()) {
            QByteArray bytes = raw::extractEmbeddedJpegBytes(path);
            QBuffer buffer(&bytes);
            if (buffer.open(QIODevice::ReadOnly))
                when = scan::readJpegExif(buffer).dateTimeOriginal;
        }
    }
    if (!when.isValid() && capturedOn.size() > 10)   // "YYYY-MM-DDTHH:MM..."
        when = QDateTime::fromString(capturedOn.left(19), Qt::ISODate);
    return when.isValid() ? QDateTime(when.date(), when.time(), QTimeZone::utc()) : QDateTime();
}

void MainWindow::matchWithInatObservation(QListView *grid)
{
    QList<InatMatchTarget> targets;
    for (const QModelIndex &idx : grid->selectionModel()->selectedIndexes()) {
        InatMatchTarget t;
        t.captureId = idx.data(model::CaptureListModel::IdRole).toInt();
        t.path = idx.data(model::CaptureListModel::PreviewPathRole).toString();
        t.isRaw = idx.data(model::CaptureListModel::PreviewIsRawRole).toBool();
        t.hasGps = idx.data(model::CaptureListModel::HasGpsRole).toBool();
        t.date = QDate::fromString(idx.data(model::CaptureListModel::CapturedOnRole).toString().left(10),
                                   Qt::ISODate);
        // An unreviewed guess doesn't count as having a species.
        if (idx.data(model::CaptureListModel::MatchStatusRole).toString() != QLatin1String("pending"))
            t.taxonInatId = idx.data(model::CaptureListModel::MatchedTaxonInatIdRole).toLongLong();
        targets << t;
    }
    matchTargetsWithInat(targets, false, QString());
}

void MainWindow::matchReviewPhotosWithInat(const QList<qint64> &captureIds, const QStringList &previewPaths,
                                           const QStringList &nameTexts)
{
    QList<InatMatchTarget> targets;
    QStringList names;   // each once, as filed
    QSqlQuery q(QSqlDatabase::database(m_app.database().connectionName(), false));
    q.prepare(QStringLiteral("SELECT captured_on, latitude IS NOT NULL AND longitude IS NOT NULL "
                             "FROM capture WHERE id = ?"));
    for (int i = 0; i < captureIds.size(); ++i) {
        InatMatchTarget t;
        t.captureId = int(captureIds.at(i));
        t.path = previewPaths.value(i);
        t.isRaw = scan::FileScanner::rawExtensions().contains(QFileInfo(t.path).suffix().toLower());
        q.addBindValue(captureIds.at(i));
        if (q.exec() && q.next()) {
            t.date = QDate::fromString(q.value(0).toString().left(10), Qt::ISODate);
            t.hasGps = q.value(1).toBool();
        }
        targets << t;
        if (!nameTexts.value(i).isEmpty() && !names.contains(nameTexts.value(i)))
            names << nameTexts.value(i);
    }
    const bool anyDated = std::any_of(targets.cbegin(), targets.cend(),
                                      [](const InatMatchTarget &t) { return t.date.isValid(); });
    if (!anyDated) {
        m_app.notices().muted(tr("%n photo(s) have no date taken, so their iNaturalist observation can't be "
                                  "looked for.", nullptr, int(targets.size())));
        return;
    }
    // Confirming them here teaches PhotoLife each photo's name, as Confirm does.
    matchTargetsWithInat(targets, true, names.join(QStringLiteral("\u201d, \u201c")));
}

void MainWindow::matchTargetsWithInat(const QList<InatMatchTarget> &targets, bool learnAlias,
                                      const QString &photoName)
{
    const QString title = tr("Match with iNat Observations");
    const QString username = m_app.settings().inatUsername();
    if (username.isEmpty()) {
        notReady(tr("%1 needs your iNaturalist username: set it in iNaturalist Tools \u2192 "
                    "iNaturalist Account.").arg(title));
        return;
    }
    if (!ensureCanEdit())
        return;
    // The shared INatClient's token is otherwise only ever applied by the
    // iNaturalist view's account bar -- it can't be assumed already set. With
    // it, the user's own obscured observations come back with true coordinates.
    m_app.inat().setAccessToken(m_app.settings().inatApiToken());

    InatObservationMatchDialog::Selection selection;
    for (const InatMatchTarget &t : targets) {
        if (t.date.isValid()) {
            selection.from = selection.from.isValid() ? std::min(selection.from, t.date) : t.date;
            selection.to = selection.to.isValid() ? std::max(selection.to, t.date) : t.date;
        }
    }
    if (targets.isEmpty() || !selection.from.isValid())
        return;
    selection.photoName = photoName;
    selection.fromReview = learnAlias;
    selection.preferCommonName = m_app.settings().inatRenameWithCommonName();
    selection.window = m_app.settings().inatMatchWindow();
    {
        // Each photo: when it was taken (to the second where its EXIF says),
        // where, its species and its name, to pair it and to compare.
        QSqlDatabase db = QSqlDatabase::database(m_app.database().connectionName(), false);
        QSqlQuery about(db);
        about.prepare(QStringLiteral("SELECT captured_on, latitude, longitude, base_name, name_text "
                                     "FROM capture WHERE id = ?"));
        QSqlQuery hash(db);
        hash.prepare(QStringLiteral("SELECT content_hash FROM rendition WHERE path = ?"));
        QSqlQuery species(db);
        species.prepare(QStringLiteral("SELECT name, common_name, ancestry FROM taxon WHERE inat_id = ?"));
        QHash<qint64, std::pair<QString, QList<qint64>>> known;   // each species asked about once
        QApplication::setOverrideCursor(Qt::WaitCursor);
        for (const InatMatchTarget &t : targets) {
            InatObservationMatchDialog::Selection::Photo photo;
            photo.captureId = t.captureId;
            photo.path = t.path;
            photo.label = QFileInfo(t.path).fileName();
            photo.date = t.date;
            photo.taxonInatId = t.taxonInatId;
            hash.addBindValue(t.path);
            if (hash.exec() && hash.next())
                photo.contentHash = hash.value(0).toString();
            QString capturedOn;
            about.addBindValue(t.captureId);
            if (about.exec() && about.next()) {
                capturedOn = about.value(0).toString();
                if (!about.value(1).isNull() && !about.value(2).isNull()) {
                    photo.latitude = about.value(1).toDouble();
                    photo.longitude = about.value(2).toDouble();
                }
                photo.baseName = about.value(3).toString();
                photo.nameText = about.value(4).toString();
            }
            photo.taken = photoTakenAt(t.path, capturedOn);
            if (t.taxonInatId > 0) {
                auto it = known.find(t.taxonInatId);
                if (it == known.end()) {
                    it = known.insert(t.taxonInatId, {});
                    species.addBindValue(t.taxonInatId);
                    if (species.exec() && species.next()) {
                        const QString common = species.value(1).toString();
                        *it = {common.isEmpty() ? species.value(0).toString() : common,
                               net::inat::ancestryIds(species.value(2).toString())};
                    }
                }
                photo.speciesName = it->first;
                photo.taxonAncestorIds = it->second;
            }
            selection.shown << photo;
        }
        QApplication::restoreOverrideCursor();
    }

    InatObservationMatchDialog dialog(m_app.inat(), m_app.photoCache(), username, selection, this,
                                      &m_app.thumbnails());
    if (const QByteArray geometry = m_app.settings().inatMatchGeometry(); !geometry.isEmpty())
        dialog.restoreGeometry(geometry);
    const int accepted = dialog.exec();
    m_app.settings().setInatMatchGeometry(dialog.saveGeometry());
    if (dialog.windowChosen())
        m_app.settings().setInatMatchWindow(int(dialog.window()));
    if (accepted != QDialog::Accepted)
        return;

    // The pairs, by observation, in the order the photos were taken.
    struct Group
    {
        taxonomy::Observation observation;
        QList<InatMatchTarget> targets;
        QString renameTo;
    };
    QList<Group> groups;
    QHash<int, InatMatchTarget> byId;
    for (const InatMatchTarget &t : targets)
        byId.insert(t.captureId, t);
    const QList<std::optional<taxonomy::Observation>> pairs = dialog.pairs();
    const QList<InatObservationMatchDialog::Selection::Photo> &photos = dialog.photos();
    for (int i = 0; i < pairs.size() && i < photos.size(); ++i) {
        if (!pairs.at(i) || !byId.contains(photos.at(i).captureId))
            continue;
        const taxonomy::Observation &obs = *pairs.at(i);
        auto group = std::find_if(groups.begin(), groups.end(),
                                  [&obs](const Group &g) { return g.observation.id == obs.id; });
        if (group == groups.end()) {
            groups.append({obs, {}, dialog.renameFiles() ? dialog.renameName(obs) : QString()});
            group = groups.end() - 1;
        }
        group->targets << byId.value(photos.at(i).captureId);
    }
    if (groups.isEmpty())
        return;
    if (dialog.renameFiles())
        m_app.settings().setInatRenameWithCommonName(dialog.renameWithCommonName());
    const int matched = int(std::accumulate(groups.cbegin(), groups.cend(), qsizetype(0),
                                            [](qsizetype n, const Group &g) { return n + g.targets.size(); }));

    // Coordinates: each photo its own observation's.
    int located = 0;
    if (dialog.applyCoordinates()) {
        QList<InatMatchTarget> placed;
        QHash<int, QPointF> each;
        for (const Group &g : std::as_const(groups)) {
            if (!g.observation.latitude || !g.observation.longitude)
                continue;
            for (const InatMatchTarget &t : g.targets) {
                placed << t;
                each.insert(t.captureId, QPointF(*g.observation.latitude, *g.observation.longitude));
            }
        }
        located = applyCoordinates(placed, 0, 0, dialog.replaceExistingCoordinates(),
                                   geo::GeotagWriter::RawMode::Sidecar, title, &each);
    }

    // The link: on iNaturalist as that observation, so Upload leaves them
    // be. Photos uploaded from here keep the link the upload made.
    int linked = 0;
    if (dialog.rememberObservation()) {
        const QString conn = m_app.database().connectionName();
        QSqlQuery uploaded(QSqlDatabase::database(conn, false));
        uploaded.prepare(QStringLiteral("SELECT 1 FROM capture WHERE id = ? AND inat_photo_id > 0"));
        for (const Group &g : std::as_const(groups)) {
            QList<int> ids;
            for (const InatMatchTarget &t : g.targets) {
                uploaded.addBindValue(t.captureId);
                if (!(uploaded.exec() && uploaded.next()))
                    ids << t.captureId;
            }
            if (inat::PresenceStore::markOnInat(conn, ids, g.observation.id, inat::PresenceConfidence::None,
                                                tr("Matched by hand"), QStringLiteral("user")))
                linked += int(ids.size());
        }
        if (m_inatView && m_inatView->presencePage())
            m_inatView->presencePage()->reload();
    }

    const auto report = [this, matched, groupCount = int(groups.size()), located, linked](int named, int renamed,
                                                                                          const QString &extra) {
        QStringList done;
        if (named > 0)
            done << tr("set the species of %n", nullptr, named);
        if (renamed > 0)
            done << tr("renamed %n", nullptr, renamed);
        if (located > 0)
            done << tr("added coordinates to %n", nullptr, located);
        if (linked > 0)
            done << tr("linked %n", nullptr, linked);
        QString message = tr("Matched %n photo(s) with %1", nullptr, matched)
                              .arg(tr("%n iNaturalist observation(s)", nullptr, groupCount));
        if (!done.isEmpty())
            message += QStringLiteral(": ") + done.join(QStringLiteral(", "));
        message += QLatin1Char('.');
        if (!extra.isEmpty())
            message += QLatin1Char(' ') + extra;
        statusBar()->showMessage(message, 10000);
    };

    if (!dialog.applySpecies()) {
        reloadAfterMatching();
        report(0, 0, QString());
        return;
    }
    // The species: each group's, once all are in the taxonomy.
    QList<std::pair<qint64, QString>> needed;
    for (const Group &g : std::as_const(groups)) {
        const std::pair<qint64, QString> taxon{g.observation.taxonInatId, g.observation.taxonName};
        if (taxon.first > 0 && !taxon.second.isEmpty() && !needed.contains(taxon))
            needed << taxon;
    }
    withTaxaKnown(needed, title, [this, groups, learnAlias, photoName, report] {
        match::MatchReviewer reviewer(m_app.database().connectionName());
        int named = 0, renamed = 0;
        QSet<qint64> species;
        for (const Group &g : groups) {
            if (g.observation.taxonInatId <= 0 || g.observation.taxonName.isEmpty())
                continue;
            species.insert(g.observation.taxonInatId);
            // An alias only from Review Unmatched (as Confirm there does): in
            // the library the photo's file or folder name didn't give this species.
            for (const InatMatchTarget &t : g.targets)
                if (reviewer.confirm(t.captureId, g.observation.taxonInatId, learnAlias))
                    ++named;
            if (!g.renameTo.isEmpty()) {
                int n = 0;
                renameCapturesFromInat(g.targets, g.renameTo, &n);
                renamed += n;
            }
        }
        reloadAfterMatching();
        QString extra;
        if (learnAlias && named > 0 && !photoName.isEmpty()) {
            const Group &first = groups.first();
            extra = species.size() == 1
                        ? tr("“%1” will now be recognised as %2.")
                              .arg(photoName, !first.observation.taxonCommonName.isEmpty()
                                                  ? first.observation.taxonCommonName
                                                  : first.observation.taxonName)
                        : tr("Their names will now be recognised.");
        }
        report(named, renamed, extra);
    });
}

geo::GeotagWriter::RawMode MainWindow::savedRawMode() const
{
    return geo::GeotagWriter::rawMode(m_app.settings().geotagWriteIntoRaw(), m_app.settings().geotagRawSidecar());
}

int MainWindow::applyCoordinates(const QList<InatMatchTarget> &targets, double lat, double lon,
                                 bool replace, geo::GeotagWriter::RawMode rawMode, const QString &title,
                                 const QHash<int, QPointF> *each)
{
    QSqlDatabase db = QSqlDatabase::database(m_app.database().connectionName(), false);
    QStringList failures;
    int done = 0;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    for (const InatMatchTarget &t : targets) {
        if (t.hasGps && !replace)
            continue;
        if (each && !each->contains(t.captureId))
            continue;
        const double setLat = each ? each->value(t.captureId).x() : lat;
        const double setLon = each ? each->value(t.captureId).y() : lon;
        double useLat = setLat, useLon = setLon;
        // Into the photo's files where they're here (photos kept online carry
        // it in the catalogue only -- a rescan never blanks coordinates the
        // catalogue has).
        QStringList renditions;
        QSqlQuery files(db);
        files.prepare(QStringLiteral("SELECT path FROM rendition WHERE capture_id = ? ORDER BY path"));
        files.addBindValue(t.captureId);
        if (files.exec()) {
            while (files.next()) {
                const QString path = files.value(0).toString();
                if (!CaptureDelegate::isOnlineOnly(path) && QFileInfo::exists(path))
                    renditions << path;
            }
        }
        if (!renditions.isEmpty()) {
            const geo::GeotagWriter::Result written = geo::GeotagWriter::writeShot(
                renditions, QFileInfo(renditions.first()).completeBaseName(), setLat, setLon, rawMode);
            failures << written.failures;
            // What's now actually in a JPEG, to the precision EXIF keeps.
            for (const QString &path : std::as_const(renditions)) {
                const scan::ExifData reread = scan::readJpegExif(path);
                if (reread.hasGps()) {
                    useLat = *reread.latitude;
                    useLon = *reread.longitude;
                    break;
                }
            }
        }
        QSqlQuery q(db);
        q.prepare(QStringLiteral("UPDATE capture SET latitude = ?, longitude = ? WHERE id = ?"));
        q.addBindValue(useLat);
        q.addBindValue(useLon);
        q.addBindValue(t.captureId);
        if (!q.exec())
            continue;
        m_model->applyGps(t.captureId, useLat, useLon);
        m_taxonModel->applyGps(t.captureId, useLat, useLon);
        m_bestShotModel->applyGps(t.captureId, useLat, useLon);
        ++done;
    }
    QApplication::restoreOverrideCursor();
    if (!failures.isEmpty())
        m_app.notices().problems(tr("The location couldn't be written into %n file(s), so for those it's kept in "
                                    "PhotoLife's catalogue only.",
                                    nullptr, int(failures.size())),
                                 title, failures, QString(), QStringLiteral("warn"));
    if (done > 0) {
        reloadLifeList();   // its Where column, once the place is known
        // The new spot's place name, from OpenStreetMap: only locations not
        // looked up before, so usually one request.
        if (!m_localityFetcher->isRunning()) {
            if (m_fetchLocalitiesAction)
                m_fetchLocalitiesAction->setEnabled(false);
            m_localityFetcher->start();
        }
    }
    return done;
}

void MainWindow::geotagFromGpx(const QList<int> &captureIds)
{
    const QString title = tr("Create Geotag from GPX");
    if (captureIds.isEmpty() || !ensureCanEdit())
        return;
    // Each photo's time: only an EXIF one has the time of day.
    QList<QDateTime> taken;
    {
        QSqlQuery q(QSqlDatabase::database(m_app.database().connectionName(), false));
        q.prepare(QStringLiteral("SELECT captured_on, date_source FROM capture WHERE id = ?"));
        for (int id : captureIds) {
            q.addBindValue(id);
            QDateTime t;
            if (q.exec() && q.next() && q.value(1).toString() == QLatin1String("exif")) {
                t = QDateTime::fromString(q.value(0).toString(), Qt::ISODate);
                if (t.isValid())
                    t.setTimeSpec(Qt::LocalTime);
            }
            taken << t;
        }
    }
    GpxGeotagDialog dialog(m_app, taken, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const int offset = dialog.offsetSeconds();
    QHash<int, QPointF> positions;
    for (int i = 0; i < captureIds.size(); ++i) {
        if (!taken.at(i).isValid())
            continue;
        if (const auto match = dialog.track().positionAt(taken.at(i).addSecs(offset).toUTC()))
            positions.insert(captureIds.at(i), QPointF(match->latitude, match->longitude));
    }
    QList<InatMatchTarget> targets;
    for (const InatMatchTarget &t : geotagTargets(captureIds)) {
        if (positions.contains(t.captureId))
            targets << t;
    }
    const int located = int(std::count_if(targets.cbegin(), targets.cend(), [](const InatMatchTarget &t) { return t.hasGps; }));
    bool replace = true;
    if (located > 0) {
        Confirm c;
        c.title = title;
        c.text = tr("%n of these photos already have a location.", nullptr, located);
        c.detail = tr("Replace it with the position from the track, or keep theirs and set only the others?");
        c.accept = tr("Replace");
        c.extra = {tr("Keep Theirs")};
        c.byDefault = 1;
        const int choice = ConfirmDialog::choose(this, c);
        if (choice < 0)
            return;
        replace = choice == 0;
    }
    const int done = applyCoordinates(targets, 0, 0, replace, savedRawMode(), title, &positions);
    const int left = int(captureIds.size()) - int(positions.size());
    statusBar()->showMessage(left > 0 ? tr("Set the location of %n photo(s) from the GPX track; %1 weren't on it.", nullptr, done)
                                            .arg(left)
                                      : tr("Set the location of %n photo(s) from the GPX track.", nullptr, done),
                             8000);
}

void MainWindow::setLocationOnMap(QListView *grid)
{
    QList<int> ids;
    for (const QModelIndex &idx : grid->selectionModel()->selectedIndexes())
        ids << idx.data(model::CaptureListModel::IdRole).toInt();
    setLocationOnMap(ids);
}

bool MainWindow::setLocationOnMap(const QList<int> &captureIds)
{
    if (captureIds.isEmpty() || !ensureCanEdit())
        return false;
    QSqlDatabase db = QSqlDatabase::database(m_app.database().connectionName(), false);
    QList<InatMatchTarget> targets;
    QList<GeotagDialog::Photo> photos;
    QSet<int> ids;
    QSet<QString> dates;
    QSqlQuery shot(db);
    shot.prepare(QStringLiteral(
        "SELECT r.path, r.kind, r.content_hash, c.captured_on, c.latitude, c.longitude "
        "FROM capture c JOIN rendition r ON r.id = (SELECT id FROM rendition WHERE capture_id = c.id "
        "  ORDER BY (kind = 'raw'), id LIMIT 1) "
        "WHERE c.id = ?"));
    for (const int captureId : captureIds) {
        shot.addBindValue(captureId);
        if (!shot.exec() || !shot.next())
            continue;
        InatMatchTarget t;
        t.captureId = captureId;
        t.path = shot.value(0).toString();
        t.isRaw = shot.value(1).toString() == QLatin1String("raw");
        t.hasGps = !shot.value(4).isNull() && !shot.value(5).isNull();
        targets << t;
        ids.insert(t.captureId);
        GeotagDialog::Photo p;
        p.path = t.path;
        p.label = QFileInfo(t.path).fileName();
        p.isRaw = t.isRaw;
        p.contentHash = shot.value(2).toString();
        const QString on = shot.value(3).toString();
        p.taken = QDateTime::fromString(on, Qt::ISODate);
        if (!p.taken.isValid())
            p.taken = QDateTime(QDate::fromString(on.left(10), Qt::ISODate), QTime(12, 0));
        if (on.size() >= 10)
            dates.insert(on.left(10));
        if (t.hasGps) {
            p.latitude = shot.value(4).toDouble();
            p.longitude = shot.value(5).toDouble();
        }
        photos << p;
    }
    if (targets.isEmpty())
        return false;
    // Clues: other photos with a location taken the same day.
    QList<GeotagDialog::Clue> clues;
    QSqlQuery q(db);
    q.prepare(QStringLiteral("SELECT id, base_name, captured_on, latitude, longitude FROM capture "
                             "WHERE latitude IS NOT NULL AND longitude IS NOT NULL "
                             "AND substr(captured_on, 1, 10) = ? LIMIT 300"));
    for (const QString &day : std::as_const(dates)) {
        q.addBindValue(day);
        if (!q.exec())
            continue;
        while (q.next()) {
            if (ids.contains(q.value(0).toInt()))
                continue;
            clues << GeotagDialog::Clue{q.value(3).toDouble(), q.value(4).toDouble(), q.value(1).toString(),
                                        QDateTime::fromString(q.value(2).toString(), Qt::ISODate)};
        }
    }

    GeotagDialog dialog(m_app, photos, clues, this);
    if (dialog.exec() != QDialog::Accepted)
        return false;
    const int done = applyCoordinates(targets, dialog.latitude(), dialog.longitude(), dialog.replaceExisting(),
                                      dialog.rawMode(), tr("Set Location on Map"));
    statusBar()->showMessage(tr("Set the location of %n photo(s).", nullptr, done), 6000);
    return done > 0;
}

QList<MainWindow::InatMatchTarget> MainWindow::geotagTargets(const QList<int> &captureIds) const
{
    QList<InatMatchTarget> targets;
    QSqlQuery q(QSqlDatabase::database(m_app.database().connectionName(), false));
    q.prepare(QStringLiteral(
        "SELECT r.path, r.kind, c.latitude, c.longitude "
        "FROM capture c JOIN rendition r ON r.id = (SELECT id FROM rendition WHERE capture_id = c.id "
        "  ORDER BY (kind = 'raw'), id LIMIT 1) "
        "WHERE c.id = ?"));
    for (const int captureId : captureIds) {
        q.addBindValue(captureId);
        if (!q.exec() || !q.next())
            continue;
        InatMatchTarget t;
        t.captureId = captureId;
        t.path = q.value(0).toString();
        t.isRaw = q.value(1).toString() == QLatin1String("raw");
        t.hasGps = !q.value(2).isNull() && !q.value(3).isNull();
        targets << t;
    }
    return targets;
}

void MainWindow::copyLocation(int captureId)
{
    QSqlQuery q(QSqlDatabase::database(m_app.database().connectionName(), false));
    q.prepare(QStringLiteral("SELECT latitude, longitude FROM capture WHERE id = ? "
                             "AND latitude IS NOT NULL AND longitude IS NOT NULL"));
    q.addBindValue(captureId);
    if (!q.exec() || !q.next())
        return;
    const QString text = geo::formatLatLon(q.value(0).toDouble(), q.value(1).toDouble());
    QApplication::clipboard()->setText(text);
    statusBar()->showMessage(tr("Copied the location %1. Right-click photos → Paste Location to give it to them.")
                                 .arg(text),
                             8000);
}

bool MainWindow::pasteLocation(const QList<int> &captureIds)
{
    const QString title = tr("Paste Location");
    const std::optional<QPointF> at = geo::parseLatLon(QApplication::clipboard()->text());
    if (!at) {
        notReady(tr("There's no location to paste. Copy one from a photo (right-click → Copy Location), or "
                    "copy \"latitude, longitude\" from a map."));
        return false;
    }
    if (captureIds.isEmpty() || !ensureCanEdit())
        return false;
    const QList<InatMatchTarget> targets = geotagTargets(captureIds);
    const int located = int(std::count_if(targets.cbegin(), targets.cend(),
                                          [](const InatMatchTarget &t) { return t.hasGps; }));
    bool replace = false;
    if (located > 0) {
        const bool all = located == targets.size();
        Confirm c;
        c.title = title;
        c.text = all ? (located == 1 ? tr("This photo already has a location. Replace it with %1?")
                                            : tr("These photos already have a location. Replace them with %1?"))
                                  .arg(geo::formatLatLon(at->y(), at->x()))
                            : (located == 1 ? tr("1 of these photos already has a location. Replace it too?")
                                            : tr("%1 of these photos already have a location. Replace theirs "
                                                 "too?").arg(located));
        c.accept = all ? tr("Replace") : tr("Replace Theirs Too");
        if (!all) {
            c.extra = {tr("Keep Theirs")};
            c.byDefault = 1;
        }
        const int choice = ConfirmDialog::choose(this, c);
        if (choice == 0)
            replace = true;
        else if (choice != 1)
            return false;
    }
    const int done = applyCoordinates(targets, at->y(), at->x(), replace, savedRawMode(), title);
    statusBar()->showMessage(done == 1 ? tr("Pasted the location onto 1 photo.")
                                       : tr("Pasted the location onto %1 photos.").arg(done),
                             6000);
    return done > 0;
}

QString MainWindow::renameCapturesFromInat(const QList<InatMatchTarget> &targets, const QString &name,
                                           int *renamedCount)
{
    stopScanForFileChange();
    scan::CaptureRenamer renamer(m_app.database().connectionName());
    int renamed = 0;
    QStringList failures;
    for (const InatMatchTarget &t : targets) {
        const scan::CaptureRenamer::Result r = renamer.rename(t.captureId, name);
        if (r.renamed)
            ++renamed;
        else if (!r.error.isEmpty())
            failures << QStringLiteral("%1: %2").arg(QFileInfo(t.path).completeBaseName(), r.error);
    }
    if (!failures.isEmpty())
        m_app.notices().problems(tr("%n photo(s) couldn't be renamed and keep their names.", nullptr,
                                    int(failures.size())),
                                 tr("Match with iNat Observation"), failures);
    if (renamedCount)
        *renamedCount = renamed;
    return renamed > 0 ? tr("Renamed %n photo(s) \u201c%1\u201d.", nullptr, renamed).arg(name) : QString();
}

void MainWindow::renameOnDrive(QListView *grid)
{
    QList<qint64> ids;
    for (const QModelIndex &s : grid->selectionModel()->selectedIndexes())
        ids << s.data(model::CaptureListModel::IdRole).toLongLong();
    if (ids.isEmpty() || !ensureCanEdit())
        return;
    RenameFilesDialog dialog(m_app.database().connectionName(), ids, m_app.settings(), this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    stopScanForFileChange();

    const QString title = tr("Rename Files on Drive");
    LastRename done;
    QStringList failures;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    scan::CaptureRenamer renamer(m_app.database().connectionName());
    for (const scan::LibraryRenamer::Photo &p : dialog.photos()) {
        if (!p.onDisk || p.newStem == p.oldStem)
            continue;
        const scan::CaptureRenamer::Result r = renamer.renameTo(p.captureId, p.newStem);
        if (r.renamed)
            done.stems.append({p.captureId, p.oldStem});
        else if (!r.error.isEmpty())
            failures << QStringLiteral("%1: %2").arg(p.oldStem, r.error);
    }
    QString folderNote;
    if (const int folderId = dialog.folderId(); folderId > 0) {
        QString before;
        QSqlQuery q(QSqlDatabase::database(m_app.database().connectionName(), false));
        q.prepare(QStringLiteral("SELECT name FROM folder WHERE id = ?"));
        q.addBindValue(folderId);
        if (q.exec() && q.next())
            before = q.value(0).toString();
        const scan::LibraryRenamer::FolderResult r = scan::LibraryRenamer::renameFolder(
            m_app.database().connectionName(), folderId, dialog.folderName(), m_app.settings().watchedRoots());
        if (r.renamed) {
            done.folderId = folderId;
            done.folderName = before;
            folderNote = tr(", and the folder to “%1”").arg(QFileInfo(r.newPath).fileName());
        } else if (!r.error.isEmpty()) {
            failures << tr("The folder “%1”: %2").arg(before, r.error);
        }
    }
    QApplication::restoreOverrideCursor();
    if (!done.isEmpty())
        m_lastRename = done;
    if (!failures.isEmpty())
        m_app.notices().problems(tr("%n file(s) couldn't be renamed, and kept their names.", nullptr,
                                    int(failures.size())),
                                 title, failures);
    reloadAfterMatching();
    // So the folder's new name is read for its species, and watched.
    if (done.folderId > 0)
        requestScan();
    const int renamed = int(done.stems.size());
    statusBar()->showMessage((renamed == 1 ? tr("Renamed 1 photo on drive") : tr("Renamed %1 photos on drive").arg(renamed))
                                 + folderNote
                                 + tr(". Right-click → Undo Last Rename on Drive puts the names back."),
                             10000);
}

void MainWindow::undoLastRename()
{
    if (m_lastRename.isEmpty() || !ensureCanEdit())
        return;
    stopScanForFileChange();
    const LastRename last = m_lastRename;
    m_lastRename = {};
    QStringList failures;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    if (last.folderId > 0) {
        const scan::LibraryRenamer::FolderResult r = scan::LibraryRenamer::renameFolder(
            m_app.database().connectionName(), last.folderId, last.folderName, m_app.settings().watchedRoots());
        if (!r.renamed && !r.error.isEmpty())
            failures << tr("The folder: %1").arg(r.error);
    }
    scan::CaptureRenamer renamer(m_app.database().connectionName());
    int back = 0;
    for (const auto &[captureId, stem] : last.stems) {
        const scan::CaptureRenamer::Result r = renamer.renameTo(captureId, stem);
        if (r.renamed)
            ++back;
        else if (!r.error.isEmpty())
            failures << QStringLiteral("%1: %2").arg(stem, r.error);
    }
    QApplication::restoreOverrideCursor();
    if (!failures.isEmpty())
        m_app.notices().problems(tr("%n file(s) couldn't be put back.", nullptr, int(failures.size())),
                                 tr("Undo Last Rename on Drive"), failures);
    reloadAfterMatching();
    if (last.folderId > 0)
        requestScan();
    statusBar()->showMessage(back == 1 ? tr("Put back the name of 1 photo.")
                                       : tr("Put back the names of %1 photos.").arg(back),
                             6000);
}

void MainWindow::applyInatSpecies(const QList<InatMatchTarget> &targets,
                                  const taxonomy::Observation &observation, int located,
                                  const QString &learnName, const QString &renameTo)
{
    const auto confirmAll = [this, targets, observation, located, learnName, renameTo] {
        match::MatchReviewer reviewer(m_app.database().connectionName());
        int named = 0;
        for (const InatMatchTarget &t : targets) {
            // An alias only when asked (from Review Unmatched, as Confirm
            // there does): in the library the photo's file or folder name
            // didn't give this species.
            if (reviewer.confirm(t.captureId, observation.taxonInatId, !learnName.isEmpty()))
                ++named;
        }
        const QString renameNote = renameTo.isEmpty() ? QString() : renameCapturesFromInat(targets, renameTo);
        reloadAfterMatching();
        const QString species = !observation.taxonCommonName.isEmpty() ? observation.taxonCommonName
                                                                        : observation.taxonName;
        QString message = tr("Set %n photo(s) to %1", nullptr, named).arg(species);
        if (located > 0)
            message += tr(" and added coordinates to %n", nullptr, located);
        message += tr(", from iNaturalist observation %1.").arg(observation.id);
        if (!learnName.isEmpty() && named > 0)
            message += QStringLiteral(" ") + tr("\u201c%1\u201d will now be recognised as %2.").arg(learnName, species);
        if (!renameNote.isEmpty())
            message += QStringLiteral(" ") + renameNote;
        statusBar()->showMessage(message, 10000);
    };
    withTaxonKnown(observation.taxonInatId, observation.taxonName, tr("Match with iNat Observation"),
                   confirmAll);
}

void MainWindow::withTaxaKnown(QList<std::pair<qint64, QString>> taxa, const QString &title,
                               const std::function<void()> &then)
{
    if (taxa.isEmpty()) {
        then();
        return;
    }
    const std::pair<qint64, QString> first = taxa.takeFirst();
    withTaxonKnown(first.first, first.second, title,
                   [this, taxa, title, then] { withTaxaKnown(taxa, title, then); });
}

void MainWindow::withTaxonKnown(qint64 taxonInatId, const QString &name, const QString &title,
                                const std::function<void()> &then)
{
    // Already known here: straight on.
    if (m_app.taxonomyStore().taxonLocalId(taxonInatId)) {
        then();
        return;
    }
    // Otherwise fetch it, with the ancestors not yet known, so it sits in the
    // right place in the taxonomy (it isn't added to any reference tree).
    statusBar()->showMessage(tr("Fetching %1 from iNaturalist…").arg(name));
    m_app.inat().fetchTaxon(taxonInatId, [this, self = QPointer<MainWindow>(this), taxonInatId, name, title, then](net::Outcome<net::TaxonDetail> out) {
        if (!self)
            return;   // gone while the request was out
        if (!out.ok()) {
            statusBar()->clearMessage();
            m_app.notices().error(tr("Couldn't fetch %1 from iNaturalist, so the species wasn't set: %2")
                                      .arg(name, out.error));
            return;
        }
        taxonomy::TaxonomyStore &store = m_app.taxonomyStore();
        for (const taxonomy::Taxon &a : out.value.ancestors) {
            if (!store.taxonLocalId(a.inatId))
                store.upsertTaxon(a);
        }
        if (store.upsertTaxon(out.value.taxon) <= 0 || !store.taxonLocalId(taxonInatId)) {
            statusBar()->clearMessage();
            m_app.notices().error(tr("Couldn't add %1 to the taxonomy, so the species wasn't set.").arg(name));
            return;
        }
        then();
    });
}

void MainWindow::reloadAfterMatching()
{
    if (m_inatView && m_inatView->checkIdsPage())
        m_inatView->checkIdsPage()->refreshLocal();
    m_taxonModel->reload();
    m_model->reload();
    m_bestShotModel->reload();
    if (m_untreedModel)
        m_untreedModel->reload();
    m_reviewPane->reload();
    updateEmptyState();
    refreshCoverage();
    updateReviewTabText();
    updateBestShotsTabText();
}

void MainWindow::reviewTreeChanges(int projectId, const QList<taxonomy::TreeChange> &changes)
{
    taxonomy::TaxonomyStore &store = m_app.taxonomyStore();
    QString treeName;
    QString placeName;
    {
        QSqlQuery q(QSqlDatabase::database(m_app.database().connectionName(), false));
        q.prepare(QStringLiteral("SELECT name, place_inat_id FROM project WHERE id = ?"));
        q.addBindValue(projectId);
        if (q.exec() && q.next()) {
            treeName = q.value(0).toString();
            if (!q.value(1).isNull()) {
                if (const auto place = store.placeByInatId(q.value(1).toLongLong()))
                    placeName = place->displayName.isEmpty() ? place->name : place->displayName;
            }
        }
    }
    statusBar()->clearMessage();
    TreeChangesDialog dialog(changes, treeName, placeName, this);
    if (dialog.exec() != QDialog::Accepted) {
        statusBar()->showMessage(tr("The tree is as it was; the next refresh asks again."), 8000);
        return;
    }
    if (!ensureCanEdit())
        return;

    struct Tally
    {
        int pruned = 0;
        int kept = 0;
        int renamed = 0;
        int photos = 0;
    };
    auto tally = std::make_shared<Tally>();
    QList<qint64> keep;
    QList<TreeChangesDialog::Choice> moves;
    for (const TreeChangesDialog::Choice &c : dialog.choices()) {
        if (c.action == TreeChangesDialog::Action::Prune) {
            if (store.pruneTaxonFromProject(projectId, c.change.taxon.inatId) >= 0)
                ++tally->pruned;
        } else if (c.action == TreeChangesDialog::Action::Keep) {
            keep << c.change.taxon.inatId;
        } else if (c.action == TreeChangesDialog::Action::Move && c.moveTo.inatId > 0) {
            moves << c;
        }
    }
    if (!keep.isEmpty() && store.keepProjectTaxa(projectId, keep))
        tally->kept = int(keep.size());

    const auto refresh = [this, projectId, tally] {
        mutateTreePreservingState([this, projectId] { m_treeModel->setProject(projectId); });
        reloadAfterMatching();
        updateMissingList();
        reloadProjectList();
        QStringList parts;
        if (tally->renamed > 0)
            parts << tr("moved %n renamed taxa", nullptr, tally->renamed)
                         + (tally->photos > 0 ? tr(" (%n photos)", nullptr, tally->photos) : QString());
        if (tally->pruned > 0)
            parts << tr("pruned %n", nullptr, tally->pruned);
        if (tally->kept > 0)
            parts << tr("kept %n", nullptr, tally->kept);
        statusBar()->showMessage(parts.isEmpty() ? tr("The tree is as it was; the next refresh asks again.")
                                                 : tr("Tree updated: %1.").arg(parts.join(QStringLiteral(", "))),
                                 10000);
    };
    refresh();

    // Each move may first need its new name fetched, so one at a time.
    auto next = std::make_shared<std::function<void(int)>>();
    // Holds itself only weakly: the pending fetch keeps it alive, not a cycle.
    *next = [this, projectId, moves, tally, refresh, weak = std::weak_ptr(next)](int i) {
        if (i >= moves.size()) {
            if (!moves.isEmpty())
                refresh();
            return;
        }
        const TreeChangesDialog::Choice &c = moves.at(i);
        const qint64 from = c.change.taxon.inatId;
        const qint64 to = c.moveTo.inatId;
        withTaxonKnown(to, c.moveTo.name, tr("Tree Changes on iNaturalist"),
                       [this, projectId, from, to, tally, next = weak.lock(), i] {
            taxonomy::TaxonomyStore &store = m_app.taxonomyStore();
            // The new name into the tree, with whatever of its ancestors isn't there yet.
            const QList<qint64> memberList = store.projectTaxonInatIds(projectId);
            const QSet<qint64> members(memberList.cbegin(), memberList.cend());
            if (!members.contains(to)) {
                const QHash<qint64, taxonomy::Taxon> self = store.taxaByInatIds({to});
                QList<taxonomy::Taxon> ancestors;   // nearest first, until one in the tree
                for (qint64 up = self.value(to).parentInatId.value_or(0); up > 0 && !members.contains(up);) {
                    const QHash<qint64, taxonomy::Taxon> t = store.taxaByInatIds({up});
                    if (!t.contains(up))
                        break;
                    ancestors.prepend(t.value(up));
                    up = t.value(up).parentInatId.value_or(0);
                }
                store.clearProjectExclusion(projectId, to);
                store.addTaxonWithAncestors(projectId, ancestors, self.value(to));
            }
            const int moved = store.moveTaxonReferences(from, to);
            if (moved >= 0) {
                tally->photos += moved;
                ++tally->renamed;
                store.pruneTaxonFromProject(projectId, from);
            }
            (*next)(i + 1);
        });
    };
    (*next)(0);
}

void MainWindow::confirmIdentified(qint64 captureId, const taxonomy::Taxon &taxon)
{
    if (captureId <= 0 || !ensureCanEdit())
        return;
    withTaxonKnown(taxon.inatId, taxon.name, tr("Identify with iNaturalist"), [this, captureId, taxon] {
        match::MatchReviewer reviewer(m_app.database().connectionName());
        if (!reviewer.confirm(captureId, taxon.inatId, false)) {
            statusBar()->showMessage(tr("Couldn't set the species."), 6000);
            return;
        }
        reloadAfterMatching();
        statusBar()->showMessage(tr("Set to %1, from iNaturalist's suggestion.")
                                     .arg(taxon.commonName.isEmpty() ? taxon.name : taxon.commonName),
                                 8000);
    });
}

void MainWindow::missingPhotos(const QList<int> &only, MissingStart start)
{
    if (!ensureCanEdit())
        return;
    if (m_app.scanService().isRunning()) {
        notReady(tr("Missing Photos waits for the scan under way to finish."));
        return;
    }

    scan::CatalogueMaintenance maint(m_app.database().connectionName());
    QApplication::setOverrideCursor(Qt::WaitCursor);
    // Photos kept online only (photo sync) aren't missing.
    QList<scan::CatalogueMaintenance::MissingCapture> missing =
        maint.capturesWithMissingFiles(CaptureDelegate::onlineOnly());
    QApplication::restoreOverrideCursor();
    if (!only.isEmpty()) {
        const QSet<int> wanted(only.cbegin(), only.cend());
        missing.removeIf([&wanted](const auto &mc) { return !wanted.contains(mc.captureId); });
    }

    if (missing.isEmpty()) {
        if (!maint.error().isEmpty())
            m_app.notices().error(tr("The library couldn't be checked for missing photos: %1").arg(maint.error()));
        else if (only.isEmpty())
            m_app.notices().ok(tr("Every catalogued photo's file is still on your drive."));
        else
            m_app.notices().ok(tr("Its file is back where PhotoLife has it."));
        reloadAfterLibraryChange();   // the grids' marks follow
        return;
    }
    switch (start) {
    case MissingStart::Dialog:
        showMissingPhotos(missing, false, {});
        break;
    case MissingStart::Look:
        lookForMissingPhotos(missing);
        break;
    case MissingStart::Remove: {
        Confirm remove;
        remove.title = tr("Remove from PhotoLife");
        remove.text = tr("Remove %n photo(s) whose files are missing from PhotoLife?", nullptr, int(missing.size()));
        remove.detail = tr("Their species, best shots and iNaturalist links go with them. No file is touched. "
                           "If they were moved or renamed, Look for It\u2026 can find them instead.");
        for (const auto &mc : missing)
            remove.items << QDir::toNativeSeparators(QDir(mc.folderPath).filePath(mc.baseName));
        remove.accept = tr("Remove from PhotoLife");
        remove.risky = true;
        if (!ConfirmDialog::ask(this, remove))
            return;
        QList<int> ids;
        for (const auto &mc : missing)
            ids << mc.captureId;
        removeMissingPhotos(ids);
        break;
    }
    }
}

void MainWindow::lookForMissingPhotos(const QList<scan::CatalogueMaintenance::MissingCapture> &missing)
{
    QString start = scan::MissingPhotoFinder::startFolder(missing);
    if (start.isEmpty())
        start = QDir::homePath();
    const QString folder = QFileDialog::getExistingDirectory(this, tr("Look for the Missing Photos In"), start);
    if (!folder.isEmpty())
        searchForMissingPhotos(missing, folder);
}

void MainWindow::removeMissingPhotos(const QList<int> &ids)
{
    scan::CatalogueMaintenance maint(m_app.database().connectionName());
    const int removed = maint.forgetCaptures(ids);
    if (removed <= 0) {
        m_app.notices().error(tr("The missing photos couldn't be removed: %1").arg(maint.error()));
        return;
    }
    reloadAfterLibraryChange();
    m_app.notices().ok(tr("Removed %n photo(s) whose files were missing from PhotoLife.", nullptr, removed));
}

void MainWindow::showMissingPhotos(const QList<scan::CatalogueMaintenance::MissingCapture> &missing,
                                   bool afterSearch, const QString &searchedFolder)
{
    MissingPhotosDialog dlg(missing, this,
                            afterSearch ? MissingPhotosDialog::Round::AfterSearch : MissingPhotosDialog::Round::First,
                            searchedFolder);
    if (dlg.exec() != QDialog::Accepted || dlg.choice() == MissingPhotosDialog::Choice::Cancel)
        return;
    const QList<int> ids = dlg.ticked();
    if (ids.isEmpty())
        return;
    const QSet<int> tickedIds(ids.cbegin(), ids.cend());
    QList<scan::CatalogueMaintenance::MissingCapture> chosen;
    for (const auto &mc : missing)
        if (tickedIds.contains(mc.captureId))
            chosen << mc;

    if (dlg.choice() == MissingPhotosDialog::Choice::LookForThem)
        lookForMissingPhotos(chosen);
    else
        removeMissingPhotos(ids);
}

void MainWindow::searchForMissingPhotos(const QList<scan::CatalogueMaintenance::MissingCapture> &missing,
                                        const QString &folder)
{
    using Finder = scan::MissingPhotoFinder;
    auto cancel = std::make_shared<std::atomic_bool>(false);
    beginTaskProgress(tr("Looking for Missing Photos"), [this, cancel] {
        *cancel = true;
        showTaskCancelling(tr("Stopping; the photos found so far are kept…"));
    });
    const QString where = QDir::toNativeSeparators(folder);
    updateTaskProgress(tr("Looking in %1…").arg(where), 0, 0);

    auto *watcher = new QFutureWatcher<Finder::SearchResult>(this);
    connect(watcher, &QFutureWatcher<Finder::SearchResult>::finished, this, [this, watcher, missing, folder, where] {
        const Finder::SearchResult result = watcher->result();
        watcher->deleteLater();
        endTaskProgress();

        const Finder::RelinkResult relinked = Finder::relink(m_app.database().connectionName(), missing,
                                                             result.found, m_app.settings().watchedRoots());
        if (!relinked.error.isEmpty()) {
            m_app.notices().error(tr("The photos found couldn't be re-linked: %1").arg(relinked.error));
            return;
        }
        if (relinked.photos > 0)
            reloadAfterLibraryChange();

        QString text = relinked.photos > 0
                           ? tr("Found %n photo(s) and re-linked them; they keep their species, best shots and "
                                "iNaturalist links.",
                                nullptr, relinked.photos)
                           : tr("None of the missing photos were in %1.").arg(where);
        if (relinked.alreadyCatalogued > 0)
            text += QLatin1Char(' ')
                    + tr("%n were already in PhotoLife at their new place, so their old entries can go.", nullptr,
                         relinked.alreadyCatalogued);
        if (result.cancelled) {
            m_app.notices().muted(tr("Stopped looking.") + QLatin1Char(' ') + text);
            return;   // not "couldn't be found": the search didn't finish
        }
        if (relinked.photos > 0)
            m_app.notices().ok(text);
        else
            m_app.notices().muted(text);

        if (relinked.stillMissing.isEmpty())
            return;
        const QSet<int> still(relinked.stillMissing.cbegin(), relinked.stillMissing.cend());
        QList<scan::CatalogueMaintenance::MissingCapture> left;
        for (const auto &mc : missing)
            if (still.contains(mc.captureId))
                left << mc;
        // After the notice has shown, not over it.
        QTimer::singleShot(0, this, [this, left, folder] { showMissingPhotos(left, true, folder); });
    });

    // The watcher lives until the search has returned, and a queued call to it
    // after that is dropped with it.
    QObject *progressTo = watcher;
    watcher->setFuture(QtConcurrent::run([missing, folder, cancel, progressTo] {
        QElapsedTimer since;
        since.start();
        return Finder::search(missing, folder, cancel.get(), [&since, progressTo](int folders, int, int found) {
            if (since.elapsed() < 150)
                return;
            since.restart();
            QMetaObject::invokeMethod(
                progressTo,
                [progressTo, folders, found] {
                    if (auto *window = qobject_cast<MainWindow *>(progressTo->parent()))
                        window->updateTaskProgress(
                            tr("Looked through %n folder(s); found %1 so far…", nullptr, folders).arg(found), 0, 0);
                },
                Qt::QueuedConnection);
        });
    }));
}

void MainWindow::reloadAfterLibraryChange()
{
    m_model->reload();
    m_taxonModel->reload();
    m_bestShotModel->reload();
    m_reviewPane->reload();
    updateEmptyState();
    refreshCoverage();
    updateReviewTabText();
    updateBestShotsTabText();
}

void MainWindow::fixRawGeolocation()
{
    if (!ensureCanEdit())
        return;
    if (m_app.scanService().isRunning()) {
        notReady(tr("Fix RAW Photo Locations waits for the scan under way to finish."));
        return;
    }
    Confirm fix;
    fix.title = tr("Fix RAW Photo Locations");
    fix.text = tr("Re-read the location of every RAW photo from its file, and correct it in the catalogue?");
    fix.detail = tr("Some RAW photos may have an incorrect GPS location due to a bug that has since been fixed "
                    "(their hemisphere sign was sometimes lost, e.g. a Victoria photo ending up near Japan).");
    fix.accept = tr("Fix Locations");
    if (!ConfirmDialog::ask(this, fix))
        return;

    QApplication::setOverrideCursor(Qt::WaitCursor);
    scan::CatalogueMaintenance maint(m_app.database().connectionName());
    const int updated = maint.backfillRawGeolocation();
    QApplication::restoreOverrideCursor();

    if (!maint.error().isEmpty()) {
        statusBar()->showMessage(
            tr("Fix RAW Photo Locations failed: %1").arg(maint.error()), 8000);
        return;
    }

    m_model->reload();
    m_taxonModel->reload();
    m_bestShotModel->reload();
    reloadLifeList();
    statusBar()->showMessage(
        tr("Updated GPS location for %n RAW photo(s).", nullptr, updated), 6000);
}

void MainWindow::fetchPhotoLocalities()
{
    if (!ensureCanEdit())
        return;
    if (m_localityFetcher->isRunning())
        return;

    m_fetchLocalitiesAction->setEnabled(false);
    statusBar()->showMessage(tr("Fetching photo localities from OpenStreetMap…"));
    m_localityFetcher->start();
}

void MainWindow::buildCentralWidget()
{
    m_grid = makeCaptureGrid(m_model);
    m_grid->setObjectName(QStringLiteral("libraryGrid"));
    m_grid->setItemDelegate(new CaptureDelegate(m_grid));
    connect(m_grid, &QAbstractItemView::doubleClicked, this,
            [this](const QModelIndex &i) { openViewer(m_model, i); });

    // ---- No photos on show: a card saying why, and what to do (updateEmptyState).
    auto *emptyPage = new QWidget(this);
    auto *card = new QFrame(emptyPage);
    card->setObjectName(QStringLiteral("libraryEmpty"));   // views.qss
    card->setMaximumWidth(560);
    m_emptyTitle = new QLabel(card);
    {
        QFont f = m_emptyTitle->font();
        f.setBold(true);
        f.setPointSizeF(f.pointSizeF() * 1.35);
        m_emptyTitle->setFont(f);
    }
    m_emptyHint = new QLabel(card);
    m_emptyHint->setWordWrap(true);
    const auto cardButton = [this, card](const QString &text, auto slot) {
        auto *b = new QPushButton(text, card);
        b->setAutoDefault(false);
        connect(b, &QPushButton::clicked, this, slot);
        return b;
    };
    m_emptyAddButton = cardButton(tr("Add Folder to Library…"), [this] { m_addFolderAction->trigger(); });
    // New to PhotoLife: the guide, right where there's nothing yet.
    m_emptyGuideButton = cardButton(tr("Getting Started Guide"), [this] { showGuide(); });
    m_emptyGuideButton->setToolTip(tr("Step-by-step help setting up PhotoLife"));
    m_emptyRescanButton = cardButton(tr("Rescan Library"), [this] { m_scanAction->trigger(); });
    m_emptyStopButton = cardButton(tr("Stop Scan"), [this] { m_cancelAction->trigger(); });
    m_emptyClearButton = cardButton(tr("Clear Filters"), [this] {
        // Everything that can hide photos here: the search (and a place in it),
        // the Show filter and the To do chips.
        m_librarySearch->clear();
        m_filterCombo->setCurrentIndex(0);
        m_libraryTodo->clear();
    });
    auto *cardButtons = new QHBoxLayout;
    for (QPushButton *b : {m_emptyAddButton, m_emptyRescanButton, m_emptyStopButton, m_emptyClearButton,
                           m_emptyGuideButton}) {
        b->hide();   // updateEmptyState shows the ones for why (all five would widen the window)
        cardButtons->addWidget(b);
    }
    cardButtons->addStretch(1);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setSpacing(10);
    cardLayout->addWidget(m_emptyTitle);
    cardLayout->addWidget(m_emptyHint);
    cardLayout->addSpacing(4);
    cardLayout->addLayout(cardButtons);
    auto *centred = new QGridLayout(emptyPage);
    centred->setRowStretch(0, 1);
    centred->setRowStretch(2, 3);
    centred->setColumnStretch(0, 1);
    centred->setColumnStretch(2, 1);
    centred->addWidget(card, 1, 1);

    m_photoStack = new QStackedWidget(this);
    m_photoStack->addWidget(emptyPage);     // index 0
    m_photoStack->addWidget(m_grid);        // index 1

    // All Library Photos: the To do chips above the grid.
    m_libraryTodo = new TodoFilterBar(true, this);
    m_libraryTodo->setObjectName(QStringLiteral("libraryTodo"));
    connect(m_libraryTodo, &TodoFilterBar::flagsChanged, this, [this](int flags) {
        m_model->setTodoFilter(flags);
    });
    // Filters and searches reload in the background: the page (grid, or
    // "nothing matches") follows once the rows are in.
    connect(m_model, &QAbstractItemModel::modelReset, this, &MainWindow::updateEmptyState);
    m_libraryPage = new QWidget(this);
    auto *libraryLayout = new QVBoxLayout(m_libraryPage);
    libraryLayout->setContentsMargins(4, 4, 4, 0);
    m_libraryGridPage = wrapGrid(m_grid, m_model, QStringLiteral("library"), m_photoStack);
    m_libraryGridPage->addToStrip(m_libraryTodo, 1);   // the To do chips, beside the size
    libraryLayout->addWidget(m_libraryGridPage, 1);

    m_reviewPane = new ReviewPane(m_app.database(), m_app.thumbnails(), m_app.inat(),
                                  m_app.photoCache(), this);
    connect(m_reviewPane, &ReviewPane::inatMatchRequested, this, &MainWindow::matchReviewPhotosWithInat);
    connect(m_reviewPane, &ReviewPane::suggestNamesRequested, this, &MainWindow::suggestNames);
    m_reviewPane->setLibraryRoots([this] { return m_app.settings().watchedRoots(); });
    connect(m_reviewPane, &ReviewPane::refreshRequested, this, &MainWindow::refreshReview);
    connect(m_reviewPane, &ReviewPane::countChanged, this, &MainWindow::updateReviewTabText);
    connect(m_reviewPane, &ReviewPane::lookForGoneRequested, this,
            [this](const QList<int> &ids) { missingPhotos(ids, MissingStart::Look); });
    connect(m_reviewPane, &ReviewPane::removeGoneRequested, this,
            [this](const QList<int> &ids) { missingPhotos(ids, MissingStart::Remove); });
    // Nothing left to review: bring more in, match it, or organise new photos.
    m_reviewPane->setNextStepActions({m_scanAction, m_matchAction, m_viewOrganiseAction});
    m_reviewPane->setNoticeCenter(&m_app.notices());
    connect(m_reviewPane, &ReviewPane::organiseFolderRequested, this, [this](const QString &folder) {
        if (!QFileInfo(folder).isDir()) {
            statusBar()->showMessage(tr("\"%1\" isn't there any more.").arg(QDir::toNativeSeparators(folder)), 8000);
            return;
        }
        m_viewOrganiseAction->setChecked(true);
        if (QDir::cleanPath(m_organiseView->folder()) != QDir::cleanPath(folder))
            m_organiseView->openFolder(folder);
    });
    m_reviewPane->setIdentify([this] { return new IdentifyPanel(m_app); },
                              [this](const taxonomy::Taxon &taxon, std::function<void()> then) {
                                  withTaxonKnown(taxon.inatId, taxon.name, tr("Identify with iNaturalist"),
                                                 then);
                              });
    connect(m_reviewPane, &ReviewPane::queueChanged, this, [this] {
        m_model->reload();
        if (m_bestShotModel)
            m_bestShotModel->reload();
        updateEmptyState();
        refreshCoverage();
        updateReviewTabText();
        updateBestShotsTabText();
    });

    m_inatView = new InatToolsView(m_app, this);
    m_inatView->setPanelShown(m_app.settings().gridPanelShown());
    connect(m_inatView, &InatToolsView::panelShownChanged, this, &MainWindow::setAllPanelsShown);
    connect(m_inatView, &InatToolsView::currentToolChanged, this, &MainWindow::refreshKeyboardShortcuts);
    m_inatView->uploadPage()->setEditGuard([this] { return ensureCanEdit(); });
    m_inatView->presencePage()->setEditGuard([this] { return ensureCanEdit(); });
    // Photos marked on iNaturalist (or not): the To upload lists follow.
    connect(m_inatView->presencePage(), &InatPresencePage::changed, this, [this] {
        m_model->reload();
        m_taxonModel->reload();
    });
    connect(m_inatView->checkIdsPage(), &InatCheckIdsPage::useInaturalistName, this,
            [this](const QList<int> &captureIds, const taxonomy::Observation &observation) {
                if (!ensureCanEdit())
                    return;
                applyInatSpecies(geotagTargets(captureIds), observation, 0, QString(), QString());
            });
    m_inatView->uploadPage()->setLocationSetter([this](const QList<int> &ids) { return setLocationOnMap(ids); });
    m_inatView->uploadPage()->setLocationPaster([this](const QList<int> &ids) { return pasteLocation(ids); });
    m_inatView->uploadPage()->setFolderAdder([this](const QString &folder, std::function<void()> done) {
        addFolderAndMatch(folder, std::move(done));
    });
    connect(m_inatView->uploadPage(), &InatUploadPage::uploaded, this, [this] { reloadAfterMatching(); });
    m_inatView->downloadPage()->setEditGuard([this] { return ensureCanEdit(); });
    connect(m_inatView->downloadPage(), &InatDownloadPage::linksChanged, this, [this] {
        m_inatView->presencePage()->reload();   // answered here, not to check there
        reloadAfterMatching();
    });
    connect(m_inatView->downloadPage(), &InatDownloadPage::statusMessage, this,
            [this](const QString &text, int timeoutMs) {
                statusBar()->showMessage(text, timeoutMs);
            });
    connect(m_inatView->downloadPage(), &InatDownloadPage::downloadRequested, this,
            &MainWindow::downloadSelectedInatPhotos);

    InatComparePage *comparePage = m_inatView->comparePage();
    connect(comparePage, &InatComparePage::statusMessage, this,
            [this](const QString &text, int timeoutMs) {
                statusBar()->showMessage(text, timeoutMs);
            });
    connect(comparePage, &InatComparePage::addToTreeRequested, this,
            [this](int projectId, qint64 inatId, const QString &name) {
                addTaxonToTree(projectId, inatId, name);
            });
    connect(comparePage, &InatComparePage::showInTreeRequested, this,
            [this](int projectId, qint64 inatId) {
                const int index = m_projectCombo->findData(projectId);
                if (index >= 0 && index != m_projectCombo->currentIndex())
                    m_projectCombo->setCurrentIndex(index);
                m_viewTreeAction->setChecked(true);
                selectTaxonInTree(inatId);
            });
    connect(comparePage, &InatComparePage::downloadTaxonRequested, this,
            [this](qint64 inatId, const QString &label) {
                m_inatView->downloadPage()->limitToTaxon(inatId, label);
                m_inatView->showDownloadPage();
            });

    m_tabs = new QTabWidget(this);
    m_tabs->setObjectName(QStringLiteral("treeTabs"));   // main.cpp's --screenshot finds it by name
    connect(m_tabs, &QTabWidget::currentChanged, this, &MainWindow::refreshKeyboardShortcuts);   // grid keys or not
    // Tabs that don't fit (a narrow window, a large text size) scroll.
    m_tabs->setUsesScrollButtons(true);
    m_tabs->setElideMode(Qt::ElideNone);
    // "Photos of Tree Selection" must stay tab 0: several call sites jump to
    // it via m_tabs->widget(0) rather than by name/index lookup.
    // Short names, so all the tabs fit; the full name and what each holds
    // are in its tooltip (labelTreeTab()).
    // What the tabs' empty cards offer, besides New Reference Tree and Review.
    m_chooseTreeAction = new QAction(tr("Choose a Reference Tree…"), this);
    m_chooseTreeAction->setToolTip(tr("Pick one of your reference trees, at the top of the Reference Trees panel."));
    connect(m_chooseTreeAction, &QAction::triggered, this, [this] {
        if (!m_treePanelHeader)
            return;
        m_treeDock->show();
        m_treePanelHeader->showMenu();
    });
    // Enabled once there's a tree to choose (buildReferenceTreeDock).
    m_clearTakenWhereAction = new QAction(tr("Clear Taken and Where"), this);
    m_clearTakenWhereAction->setToolTip(tr("Count every photo again, from any time and place."));
    connect(m_clearTakenWhereAction, &QAction::triggered, this, [this] { setPhotoFilter({}); });

    QWidget *browsePage = buildBrowsePage();
    m_tabs->addTab(browsePage, QString());
    labelTreeTab(browsePage, tr("Photos"), tr("Photos of Tree Selection: the photos of the taxon chosen in the tree"));
    QWidget *mapPage = buildMapPage();
    m_tabs->addTab(mapPage, QString());
    labelTreeTab(mapPage, tr("Map"), tr("Map: where the photos of the tree selection were taken"));
    QWidget *bestPage = buildBestShotsPage();
    m_tabs->addTab(bestPage, QString());
    labelTreeTab(bestPage, tr("Best"), tr("My Best Shots: the photos you've starred as a species' best"));
    m_tabs->addTab(buildMissingPage(), QString());
    labelTreeTab(m_missingPage, tr("Missing"), tr("Unphotographed Taxa: the tree's taxa you haven't photographed yet"));
    m_tabs->addTab(buildLifeListPage(), QString());
    labelTreeTab(m_lifeListTab, tr("Life List"),
                 tr("Photographic Life List: every species, by the date of its first photo"));
    m_statisticsPage = new StatisticsPage(m_app, this);
    m_statisticsPage->setCardActions(m_chooseTreeAction, m_newTreeAction, m_clearTakenWhereAction,
                                     m_viewReviewAction);
    connect(m_statisticsPage, &StatisticsPage::periodChosen, this, &MainWindow::choosePeriod);
    connect(m_statisticsPage, &StatisticsPage::placeChosen, this, &MainWindow::choosePlace);
    connect(m_statisticsPage, &StatisticsPage::noPlaceChosen, this, &MainWindow::showPhotosWithNoPlace);
    m_tabs->addTab(m_statisticsPage, QString());
    labelTreeTab(m_statisticsPage, tr("Tree Stats"), tr("Tree Statistics: this tree's photos by year, month, trip and place"));
    m_targetsPage = new TargetsPage(m_app, this);
    connect(m_targetsPage, &TargetsPage::showTaxon, this, [this](qint64 inatId) { selectTaxonInTree(inatId); });
    m_targetsTab = wrapTaxonList(m_targetsPage, m_targetsPage->header(), true);
    m_targetsTab->addList(m_targetsPage->list(), TargetsPage::kInatIdRole, TargetsPage::kNameColumn);
    // The panel tells of a target from iNaturalist's answer: it needn't be in a tree.
    m_targetsTab->setInfoSource([this](qint64 inatId) { return m_targetsPage->info(inatId); });
    if (m_targetsTab->panel())
    {
        m_targetsTab->panel()->addSection(m_targetsPage->monthBars(), tr("Records nearby, by month"));
        m_targetsTab->panel()->addSection(m_targetsPage->ebirdReports());
    }
    m_targetsPage->setInOpenTree([this](qint64 inatId) { return m_coverage.byTaxon.contains(inatId); });
    m_planView = new PlanView(m_app, m_targetsPage, m_targetsTab, this);
    m_targetsTab->setPanelSuppressed(m_targetsPage->isCardShown());
    connect(m_targetsPage, &TargetsPage::cardShown, m_targetsTab, &TaxonListPage::setPanelSuppressed);
    connect(m_planView, &PlanView::tripsChanged, this, &MainWindow::fillTakenCombo);
    // Review: the unmatched queue, and the photos matched to taxa no tree lists.
    m_untreedPage = buildUntreedPage();
    m_reviewTabs = new QTabWidget(this);
    m_reviewTabs->setObjectName(QStringLiteral("reviewTabs"));
    m_reviewTabs->setDocumentMode(true);
    m_reviewTabs->addTab(m_reviewPane, tr("Unmatched"));
    m_reviewTabs->setTabToolTip(0, tr("Review Unmatched: the photos PhotoLife couldn't name, or wasn't sure of"));
    m_reviewTabs->addTab(m_untreedPage, QString());
    labelTreeTab(m_untreedPage, tr("Not in a Tree"),
                 tr("Not in Any Tree: photographed taxa that aren't in any of your reference trees"));
    connect(m_reviewTabs, &QTabWidget::currentChanged, this, [this] { refreshKeyboardShortcuts(); });
    m_tabs->addTab(buildReferencePhotosPage(), QString());
    labelTreeTab(m_refPhotoPage, tr("Reference"),
                 tr("Reference Photos: iNaturalist photos of the tree's taxa, to compare with yours"));

    m_centralStack = new QStackedWidget(this);
    m_centralStack->addWidget(m_tabs);        // Reference Tree mode
    m_centralStack->addWidget(m_libraryPage);  // All Library Photos mode
    m_centralStack->addWidget(m_reviewTabs);  // Review mode
    m_centralStack->addWidget(m_inatView);    // iNaturalist mode
    m_centralStack->addWidget(m_planView);    // Trip Planner mode
    m_statsPage = new StatsPage(m_app, this);
    m_statsPage->setCardActions(m_addFolderAction, m_viewInatAction);
    m_statsPage->setCanEdit([this] { return ensureCanEdit(); });
    connect(m_statsPage, &StatsPage::showTaxon, this, &MainWindow::showSpeciesFromStats);
    m_centralStack->addWidget(m_statsPage);   // Stats mode
    m_organiseView = new OrganiseView(m_app, this);
    connect(m_organiseView, &OrganiseView::statusMessage, this,
            [this](const QString &text, int ms) { statusBar()->showMessage(text, ms); });
    connect(m_organiseView, &OrganiseView::organised, this, [this](const QString &folder) {
        m_app.settings().setGuideOrganised(true);
        scheduleGuideRefresh();
        catalogueOrganisedFolder(folder);
    });
    connect(m_organiseView, &OrganiseView::addToLibraryRequested, this, &MainWindow::catalogueOrganisedFolder);
    m_organiseView->setBeforeFileChange([this] { stopScanForFileChange(); });
    connect(m_organiseView, &OrganiseView::cardImportFinished, this, &MainWindow::showImportReady);
    connect(m_organiseView, &OrganiseView::keysRequested, this, &MainWindow::showKeyboardShortcuts);
    m_centralStack->addWidget(m_organiseView);   // Organise mode
    // Each view needs only its own minimum width, not the widest view's --
    // so showing the Reference Trees panel (F9) doesn't widen the window.
    sizeStackToCurrentPage(m_centralStack);
    sizeStackToCurrentPage(m_tabs);
    sizeStackToCurrentPage(m_photoStack);
    // Results and problems show in a strip above the views, not in message boxes.
    auto *central = new QWidget(this);
    auto *centralLayout = new QVBoxLayout(central);
    centralLayout->setContentsMargins(0, 0, 0, 0);
    centralLayout->setSpacing(0);
    m_noticeBar = new NoticeBar(central);
    centralLayout->addWidget(m_noticeBar);
    centralLayout->addWidget(m_centralStack, 1);
    connect(&m_app.notices(), &NoticeCenter::posted, m_noticeBar, &NoticeBar::show);
    setCentralWidget(central);

    const auto showView = [this](QAction *action, QWidget *page) {
        connect(action, &QAction::toggled, this, [this, page](bool on) {
            if (!on)
                return;
            m_centralStack->setCurrentWidget(page);
            applyTreePanelForView();
            updateToolBarForView();
            if (m_startViewChosen)   // not the placeholder while the window is built
                m_app.settings().setLastView(currentViewKey());
        });
    };
    showView(m_viewTreeAction, m_tabs);
    showView(m_viewLibraryAction, m_libraryPage);
    showView(m_viewReviewAction, m_reviewTabs);
    showView(m_viewInatAction, m_inatView);
    showView(m_viewPlanAction, m_planView);
    showView(m_viewStatsAction, m_statsPage);
    // What you've photographed may have changed since: counted again.
    connect(m_viewPlanAction, &QAction::toggled, this, [this](bool on) {
        if (on)
            m_targetsPage->refreshPhotographed();
        // Exporting: the plan stays on show until it's saved (or stopped), else
        // the export would be lost. Back to it, whatever asked for another view.
        else if (m_targetsPage->isExporting())
            QTimer::singleShot(0, this, [this] {
                if (m_targetsPage->isExporting() && !m_viewPlanAction->isChecked()) {
                    m_viewPlanAction->setChecked(true);
                    m_app.notices().warn(tr("The plan is still being exported: wait for it, or press Stop."),
                                         QStringLiteral("plan-exporting"));
                }
            });
    });
    // While it exports, the other views can't be chosen.
    connect(m_targetsPage, &TargetsPage::exportingChanged, this, [this](bool exporting) {
        for (QAction *a : m_viewModeGroup->actions())
            if (a != m_viewPlanAction)
                a->setEnabled(!exporting);
        m_viewNotInTreeAction->setEnabled(!exporting);
    });
    showView(m_viewOrganiseAction, m_organiseView);
    m_viewLibraryAction->setChecked(true);   // for now: the last view is opened once all is built

    updateReviewTabText();
    updateBestShotsTabText();
    updateReferencePhotoStatus();

    // Filling in missing reference photos is a network round-trip, so only do
    // it when the user actually opens the tab.
    connect(m_tabs, &QTabWidget::currentChanged, this, [this](int i) {
        updateToolBarForView();   // the Show filter is for the Photos tab
        if (m_refPhotoPage && m_tabs->widget(i) == m_refPhotoPage)
            maybeFetchReferencePhotos();
        // Cheap (a few ms), and catches anything that changed it unannounced.
        if (m_lifeListTab && m_tabs->widget(i) == m_lifeListTab)
            reloadLifeList();
        if (m_statisticsPage && m_tabs->widget(i) == m_statisticsPage)
            m_statisticsPage->reload(currentProjectId(), m_photoFilter);
    });

    m_statusLabel = new QLabel(this);
    statusBar()->addPermanentWidget(m_statusLabel);

    // Scans and imports run in the background: their progress is here, not
    // in a window that would come to the front.
    m_scanTask = new StatusTaskWidget(this);
    connect(m_scanTask, &StatusTaskWidget::stopRequested, this, [this] {
        m_app.scanService().cancel();
        m_scanTask->setStopping();
    });
    statusBar()->addPermanentWidget(m_scanTask);
    m_importTask = new StatusTaskWidget(this);
    statusBar()->addPermanentWidget(m_importTask);
    if (CardImportJob *job = m_organiseView ? m_organiseView->cardImportJob() : nullptr) {
        connect(m_importTask, &StatusTaskWidget::stopRequested, this, [this, job] {
            job->stop();
            m_importTask->setStopping();
        });
        connect(job, &CardImportJob::started, this, [this] {
            m_importReady->hide();
            m_importTask->start(tr("Importing from the card…"));
        });
        connect(job, &CardImportJob::progress, this, [this](int done, int total) {
            m_importTask->setText(tr("Importing from the card — %L1 of %L2").arg(done).arg(total));
            m_importTask->setProgress(done, total);
        });
    }
    m_importReady = new QPushButton(this);
    m_importReady->setFlat(true);
    m_importReady->setCursor(Qt::PointingHandCursor);
    m_importReady->hide();
    connect(m_importReady, &QPushButton::clicked, this, [this] {
        m_importReady->hide();
        if (!m_importFailures.isEmpty()) {
            m_app.notices().problems(tr("%n file(s) couldn't be copied, and are still only on the card.", nullptr,
                                        int(m_importFailures.size())),
                                     tr("Import from Card"), m_importFailures);
            m_importFailures.clear();
        }
        m_viewOrganiseAction->setChecked(true);
    });
    statusBar()->addPermanentWidget(m_importReady);

    // Photos the folder watcher brought in that haven't been matched yet.
    m_unmatchedHint = new QPushButton(this);
    m_unmatchedHint->setFlat(true);
    m_unmatchedHint->setCursor(Qt::PointingHandCursor);
    m_unmatchedHint->setToolTip(tr("Photos new to the library (copied in, say, with a file manager) haven't been "
                                   "matched to their species yet. Match Now matches just those."));
    m_unmatchedHint->hide();
    connect(m_unmatchedHint, &QPushButton::clicked, this, &MainWindow::matchNewPhotos);
    statusBar()->addPermanentWidget(m_unmatchedHint);
    QTimer::singleShot(0, this, &MainWindow::updateUnmatchedHint);   // any left from last time
}

QList<qint64> MainWindow::neverMatchedCaptures() const
{
    QList<qint64> ids;
    if (!m_app.database().isOpen())
        return ids;
    QSqlQuery q(QSqlDatabase::database(m_app.database().connectionName(), false));
    q.setForwardOnly(true);
    // Not rejects: hidden, so not "new photos" to match either.
    if (q.exec(QStringLiteral("SELECT c.id FROM capture c "
                              "WHERE NOT EXISTS (SELECT 1 FROM capture_match m WHERE m.capture_id = c.id) AND ")
               + catalogue::RejectStore::notRejectedClause(QStringLiteral("c.id"))))
        while (q.next())
            ids << q.value(0).toLongLong();
    return ids;
}

QList<qint64> MainWindow::renamedSinceMatched() const
{
    // In Review, matched under a name or folder they no longer have.
    QList<qint64> ids;
    QSqlQuery q(QSqlDatabase::database(m_app.database().connectionName(), false));
    if (q.exec(QStringLiteral(
            "SELECT DISTINCT c.id FROM capture c JOIN folder f ON f.id = c.folder_id "
            "JOIN capture_match m ON m.capture_id = c.id "
            "WHERE m.decided_by = 'engine' AND m.status = 'pending' AND m.decided_name_text IS NOT NULL "
            "  AND m.decided_name_text <> COALESCE(c.name_text, '') || '|' || f.path")))
        while (q.next())
            ids << q.value(0).toLongLong();
    return ids;
}

void MainWindow::refreshReview()
{
    const QList<qint64> before = m_reviewPane->queueIds();
    m_reviewPane->setRefreshing(true);
    // Last: the files, then what's changed since.
    const auto finish = [this, before] {
        m_reviewPane->reload();
        m_reviewPane->checkFiles([this, before](int) {
            m_reviewPane->setRefreshing(false);
            updateReviewTabText();
            const QList<qint64> now = m_reviewPane->queueIds(), all = m_reviewPane->queueIds(true);
            const QSet<qint64> was(before.cbegin(), before.cend()), here(now.cbegin(), now.cend()),
                known(all.cbegin(), all.cend());
            int gone = 0;
            QStringList left;
            for (qint64 id : was) {
                if (known.contains(id) && !here.contains(id))
                    ++gone;
                else if (!here.contains(id))
                    left << QString::number(id);
            }
            int settled = 0;
            QSqlQuery q(QSqlDatabase::database(m_app.database().connectionName(), false));
            if (!left.isEmpty()
                && q.exec(QStringLiteral("SELECT COUNT(DISTINCT capture_id) FROM capture_match "
                                         "WHERE taxon_id IS NOT NULL AND status NOT IN ('pending', 'rejected') "
                                         "AND capture_id IN (%1)").arg(left.join(QLatin1Char(','))))
                && q.next())
                settled = q.value(0).toInt();
            const int others = int(left.size()) - settled;
            const int added = int((QSet<qint64>(here) - was).size());
            QStringList parts;
            if (settled > 0)
                parts << (settled == 1 ? tr("1 photo now has a name") : tr("%1 photos now have a name").arg(settled));
            if (gone > 0)
                parts << (gone == 1 ? tr("1 photo isn't where it was") : tr("%1 photos aren't where they were").arg(gone));
            if (others > 0)
                parts << (others == 1 ? tr("1 other photo left") : tr("%1 other photos left").arg(others));
            if (added > 0)
                parts << (added == 1 ? tr("1 photo was added") : tr("%1 photos were added").arg(added));
            m_app.notices().ok(parts.isEmpty() ? tr("Review is up to date: nothing has changed.")
                                               : tr("Review is up to date: %1.").arg(parts.join(QStringLiteral(", "))),
                               QStringLiteral("review-refresh"));
        });
    };
    // A shared catalogue this computer isn't editing: only its files are looked at.
    if (!m_app.catalogueEditable() || m_app.settings().watchedRoots().isEmpty()) {
        finish();
        return;
    }
    requestScan([this, finish] {
        // Once the scan has reported itself done (and its own match, for any renamed).
        QTimer::singleShot(0, this, [this, finish] {
            auto &matcher = m_app.matchService();
            if (matcher.isRunning()) {
                connect(&matcher, &match::MatchService::finished, this,
                        [finish](const match::MatchEngine::Stats &) { finish(); }, Qt::SingleShotConnection);
                return;
            }
            const QList<qint64> ids = m_reviewPane->queueIds();
            if (ids.isEmpty() || !m_lastScanCompleted || m_matchAfterScanPending) {
                finish();
                return;
            }
            connect(&matcher, &match::MatchService::finished, this,
                    [finish](const match::MatchEngine::Stats &) { finish(); }, Qt::SingleShotConnection);
            m_groupMatchName.clear();
            m_matchingDownload = false;
            matcher.startForCaptures(ids);
        });
    });
}

void MainWindow::updateUnmatchedHint()
{
    if (!m_unmatchedHint)
        return;
    // Not while matching (or about to): the run takes them.
    const int n = m_app.matchService().isRunning() || m_matchAfterScanPending || !m_app.catalogueEditable()
                      ? 0
                      : int(neverMatchedCaptures().size());
    m_unmatchedHint->setText(tr("%n new photo(s) not matched yet — Match Now", nullptr, n));
    m_unmatchedHint->setVisible(n > 0);
}

void MainWindow::matchNewPhotos()
{
    if (!ensureCanEdit() || m_app.matchService().isRunning() || m_matchAfterScanPending)
        return;
    const QList<qint64> ids = neverMatchedCaptures();
    if (ids.isEmpty()) {
        updateUnmatchedHint();
        return;
    }
    m_unmatchedHint->hide();
    beginMatchProgress(tr("Matching the New Photos"));
    updateTaskProgress(tr("Matching the new photos…"), 0, 0);
    m_groupMatchName.clear();
    m_matchingDownload = false;
    m_app.matchService().startForCaptures(ids);
}

QWidget *MainWindow::buildBrowsePage()
{
    m_taxonModel = new model::CaptureListModel(m_app.database(), m_app.thumbnails(), this);

    m_taxonRepImage = new QLabel(this);
    m_taxonRepImage->setFixedSize(120, 120);
    m_taxonRepImage->setAlignment(Qt::AlignCenter);
    m_taxonRepImage->setFrameShape(QFrame::StyledPanel);

    m_taxonInfo = new QLabel(this);
    m_taxonInfo->setTextFormat(Qt::RichText);
    m_taxonInfo->setWordWrap(true);
    m_taxonInfo->setAlignment(Qt::AlignTop | Qt::AlignLeft);

    auto *reassignButton = new QPushButton(tr("Reassign to Taxon…"), this);
    reassignButton->setToolTip(
        tr("Move the selected photos (or, with nothing selected, every photo shown here) "
           "to a different taxon."));
    connect(reassignButton, &QPushButton::clicked, this,
            [this] { reassignPhotos(m_taxonGrid, m_taxonModel); });

    // Only the photos with a location (a GEO pill), or only those still
    // without one -- e.g. to give them one with Paste Location.
    auto *gpsFilter = new QComboBox(this);
    gpsFilter->addItem(tr("Any location"), int(model::CaptureListModel::GpsFilter::Any));
    gpsFilter->addItem(tr("With a location (GEO)"), int(model::CaptureListModel::GpsFilter::With));
    gpsFilter->addItem(tr("Without a location"), int(model::CaptureListModel::GpsFilter::Without));
    gpsFilter->setToolTip(tr("Show only the photos that have a location (a GEO pill), or only those that "
                             "don't yet. The Map tab follows it too."));
    connect(gpsFilter, &QComboBox::currentIndexChanged, this, [this, gpsFilter](int i) {
        m_taxonModel->setGpsFilter(model::CaptureListModel::GpsFilter(gpsFilter->itemData(i).toInt()));
    });
    auto *actions = new QVBoxLayout;
    actions->addWidget(reassignButton);
    actions->addWidget(gpsFilter);
    actions->addStretch(1);

    auto *header = new QHBoxLayout;
    header->addWidget(m_taxonRepImage);
    header->addWidget(m_taxonInfo, 1);
    header->addLayout(actions);

    m_taxonGrid = makeCaptureGrid(m_taxonModel);
    m_taxonGrid->setItemDelegate(new CaptureDelegate(m_taxonGrid));
    connect(m_taxonGrid, &QAbstractItemView::doubleClicked, this,
            [this](const QModelIndex &i) { openViewer(m_taxonModel, i); });

    // To do chips: within the tree selection, so no "Not in a tree".
    auto *todo = new TodoFilterBar(false, this);
    connect(todo, &TodoFilterBar::flagsChanged, this, [this](int flags) { m_taxonModel->setTodoFilter(flags); });
    connect(todo, &TodoFilterBar::areaChipCleared, this, [this] { setMapArea(std::nullopt, QString()); });
    m_treeTodo = todo;

    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->addLayout(header);
    CaptureGridPage *gridPage = wrapGrid(m_taxonGrid, m_taxonModel, QStringLiteral("taxon"));
    gridPage->addToStrip(todo, 1);
    layout->addWidget(gridPage, 1);
    return page;
}

QWidget *MainWindow::buildMapPage()
{
    m_mapView = new MapView(*m_taxonModel, m_app.tileCache(), m_app.satelliteTileCache(), this);
    m_mapView->setSatellite(m_app.settings().mapSatellite());
    connect(m_mapView, &MapView::satelliteChanged, this,
            [this](bool on) { m_app.settings().setMapSatellite(on); });
    m_mapView->setShowLocality(m_app.settings().showMapLocality());
    connect(m_mapView, &MapView::captureActivated, this,
            [this](const QModelIndex &i) { openViewer(m_taxonModel, i); });
    // Shift-drag an area: the map and Photos of Tree Selection narrow to it.
    connect(m_mapView, &MapView::areaChosen, this, [this](double s, double w, double n, double e) {
        setMapArea(geo::GeoBox{s, w, n, e}, QString());
    });
    connect(m_mapView, &MapView::areaCleared, this, [this] { setMapArea(std::nullopt, QString()); });
    m_mapView->setPlacesMenu([this](QMenu *menu) { fillPlacesMenu(menu); });

    // The header above the map, and the tree selection's panel beside it.
    auto *content = new QWidget(this);
    auto *layout = new QVBoxLayout(content);
    layout->addWidget(m_mapView->header());
    layout->addWidget(m_mapView, 1);
    m_mapTab = wrapTaxonList(content, m_mapView->header(), true);
    m_mapTab->addSource(m_mapView, [this] { return m_selectedTaxon; });
    m_mapTab->panel()->setEmptyText(tr("Select a taxon in the tree"));
    m_mapTab->panel()->setFilterKey(false);
    // The panel's photo count follows the photos.
    connect(m_taxonModel, &QAbstractItemModel::modelReset, m_mapTab, [this] {
        QTimer::singleShot(0, m_mapTab, &TaxonListPage::refreshPanel);
    });
    return m_mapTab;
}

QList<geo::SavedPlace> MainWindow::savedPlaces() const
{
    return geo::parseSavedPlaces(m_app.settings().savedPlaces());
}

void MainWindow::setMapArea(std::optional<geo::GeoBox> area, const QString &name)
{
    m_mapAreaName = area ? name : QString();
    m_taxonModel->setAreaFilter(area);
    m_mapView->setArea(area);
    m_treeTodo->setAreaChip(!area ? QString()
                            : name.isEmpty() ? tr("Map area")
                                             : tr("Map area: %1").arg(name));
    if (area)
        statusBar()->showMessage(tr("Showing only the photos in the area, here and in Photos of Tree Selection. "
                                    "Esc on the map, or the Map area chip, shows them all again."),
                                 10000);
}

void MainWindow::fillPlacesMenu(QMenu *menu)
{
    const QList<geo::SavedPlace> places = savedPlaces();
    for (const geo::SavedPlace &p : places) {
        menu->addAction(p.name, this, [this, p] {
            setMapArea(p.box, p.name);
            m_mapView->fitTo(p.box.swLng, p.box.swLat, p.box.neLng, p.box.neLat);
        });
    }
    if (!places.isEmpty())
        menu->addSeparator();
    QAction *save = menu->addAction(tr("Save Area as Place…"), this, &MainWindow::saveMapAreaAsPlace);
    save->setEnabled(m_mapView->area().has_value());
    QAction *clear = menu->addAction(tr("Clear Area") + QStringLiteral("\tEsc"), this,
                                     [this] { setMapArea(std::nullopt, QString()); });
    clear->setEnabled(m_mapView->area().has_value());
    if (!places.isEmpty()) {
        QMenu *remove = menu->addMenu(tr("Delete Place"));
        for (const geo::SavedPlace &p : places) {
            remove->addAction(p.name, this, [this, name = p.name] {
                Confirm c;
                c.title = tr("Delete Place");
                c.text = tr("Delete the saved place \u201c%1\u201d?").arg(name);
                c.detail = tr("Trips using it go back to matching place names.");
                c.accept = tr("Delete");
                c.risky = true;
                if (!ConfirmDialog::ask(this, c))
                    return;
                QList<geo::SavedPlace> kept = savedPlaces();
                kept.removeIf([&](const geo::SavedPlace &q) { return q.name == name; });
                m_app.settings().setSavedPlaces(geo::formatSavedPlaces(kept));
                if (m_mapAreaName == name)
                    setMapArea(m_mapView->area(), QString());
            });
        }
    }
    menu->addSeparator();
    menu->addAction(tr("Shift-drag on the map to choose an area"))->setEnabled(false);
}

void MainWindow::saveMapAreaAsPlace()
{
    const std::optional<geo::GeoBox> area = m_mapView->area();
    if (!area)
        return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Save Area as Place"),
                                               tr("A name for this area, e.g. Anakie Gorge. Search for it with "
                                                  "place:Name, or use it as a trip's place."),
                                               QLineEdit::Normal, m_mapAreaName, &ok)
                             .simplified()
                             .remove(QLatin1Char('"'));
    if (!ok || name.isEmpty())
        return;
    const QList<geo::SavedPlace> places = savedPlaces();
    if (const auto existing = geo::findSavedPlace(places, name);
        existing && existing->name.compare(m_mapAreaName, Qt::CaseInsensitive) != 0) {
        Confirm c;
        c.title = tr("Save Area as Place");
        c.text = tr("There's already a place called \u201c%1\u201d. Replace it with this area?").arg(existing->name);
        c.accept = tr("Replace");
        c.risky = true;
        if (!ConfirmDialog::ask(this, c))
            return;
    }
    m_app.settings().setSavedPlaces(geo::formatSavedPlaces(geo::withSavedPlace(places, {name, *area})));
    setMapArea(area, name);
    statusBar()->showMessage(tr("Saved \u201c%1\u201d. Search the library for place:%1, or use it as a trip's place.")
                                 .arg(name),
                             10000);
}

QWidget *MainWindow::buildBestShotsPage()
{
    m_bestShotModel = new model::CaptureListModel(m_app.database(), m_app.thumbnails(), this);
    m_bestShotModel->setBestShotOnly(true);
    // setScope() (driven by tree clicks) reloads asynchronously, so the many
    // explicit updateBestShotsTabText() calls after a sync reload() aren't
    // enough on their own -- this catches every reset, sync or async.
    connect(m_bestShotModel, &QAbstractItemModel::modelReset, this,
            &MainWindow::updateBestShotsTabText);

    m_bestShotHeader = new QLabel(this);
    m_bestShotHeader->setWordWrap(true);
    m_bestShotHeader->setText(
        tr("Photos you've starred as a best shot of their species. Right-click a "
           "photo in any grid to add or remove it."));

    m_bestShotGrid = makeCaptureGrid(m_bestShotModel);
    m_bestShotGrid->setItemDelegate(new CaptureDelegate(m_bestShotGrid));
    connect(m_bestShotGrid, &QAbstractItemView::doubleClicked, this,
            [this](const QModelIndex &i) { openViewer(m_bestShotModel, i); });

    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->addWidget(m_bestShotHeader);
    layout->addWidget(wrapGrid(m_bestShotGrid, m_bestShotModel, QStringLiteral("best")), 1);
    return page;
}

QWidget *MainWindow::buildMissingPage()
{
    m_missingHeader = new TabHeader(tr("Filter by common or scientific name…"), this);
    m_missingSearch = m_missingHeader->filter();
    connect(m_missingSearch, &QLineEdit::textChanged, this, &MainWindow::updateMissingList);

    m_missingInfra = m_missingHeader->addToggle(
        tr("Subspecies"),
        tr("Also list subspecies, varieties, forms and hybrids you haven't photographed, under their species or "
           "genus. Off: species only."),
        m_app.settings().missingShowsInfraspecific());
    connect(m_missingInfra, &QAbstractButton::toggled, this, [this](bool on) {
        m_app.settings().setMissingShowsInfraspecific(on);
        updateMissingList();
    });
    m_missingAsGrid = m_missingHeader->addToggle(
        tr("Photo grid"),
        tr("Show these taxa as a grid of their iNaturalist reference photos (Fetch Reference Photos, on the "
           "Reference Photos tab, downloads any missing)."),
        m_app.settings().missingAsGrid());

    m_missingList = new QTreeWidget(this);
    m_missingList->setHeaderHidden(true);
    m_missingList->setAlternatingRowColors(true);
    connect(m_missingList, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) {
        selectTaxonInTree(item->data(0, Qt::UserRole).toLongLong());
        switchToTreeTab(m_tabs->widget(0));   // Browse
    });
    m_missingList->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_missingList, &QWidget::customContextMenuRequested, this,
            &MainWindow::showMissingListContextMenu);

    // The grid: the reference photos of the same taxa, small.
    m_missingPhotoModel = new model::ReferencePhotoModel(m_app.database(), m_app.photoCache(), this);
    m_missingGrid = new QListView(this);
    m_missingGrid->setModel(m_missingPhotoModel);
    m_missingGrid->setViewMode(QListView::IconMode);
    m_missingGrid->setResizeMode(QListView::Adjust);
    m_missingGrid->setMovement(QListView::Static);
    m_missingGrid->setUniformItemSizes(true);
    m_missingGrid->setSelectionMode(QAbstractItemView::SingleSelection);
    m_missingGrid->setEditTriggers(QAbstractItemView::NoEditTriggers);
    // Framed cards: the photo, then its names a line each (see ReferencePhotoDelegate).
    m_missingGrid->setItemDelegate(new ReferencePhotoDelegate(120, m_missingGrid));
    m_missingGrid->setSpacing(0);
    m_missingGrid->setMouseTracking(true);   // a card's frame lights up under the pointer
    connect(m_missingGrid, &QAbstractItemView::activated, this, [this](const QModelIndex &idx) {
        selectTaxonInTree(idx.data(model::ReferencePhotoModel::InatIdRole).toLongLong());
        switchToTreeTab(m_tabs->widget(0));   // Browse
    });
    m_missingGrid->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_missingGrid, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        const QModelIndex idx = m_missingGrid->indexAt(pos);
        if (!idx.isValid())
            return;
        m_missingGrid->setCurrentIndex(idx);
        const qint64 inatId = idx.data(model::ReferencePhotoModel::InatIdRole).toLongLong();
        QMenu menu(this);
        QAction *larger = menu.addAction(tr("View Larger Image"), this, [this, idx] { viewLargeReferencePhoto(idx); });
        larger->setEnabled(!idx.data(model::ReferencePhotoModel::PhotoUrlRole).toString().isEmpty());
        menu.setDefaultAction(larger);
        menu.addAction(tr("Show in Tree"), this, [this, inatId] {
            selectTaxonInTree(inatId);
            switchToTreeTab(m_tabs->widget(0));   // Browse
        });
        menu.addAction(tr("Open on iNaturalist"), this, [inatId] {
            QDesktopServices::openUrl(QUrl(QStringLiteral("https://www.inaturalist.org/taxa/%1").arg(inatId)));
        });
        menu.exec(m_missingGrid->viewport()->mapToGlobal(pos));
    });

    // Taxa without a reference photo to show: how to get them.
    m_missingGridNote = new QLabel(this);
    m_missingGridNote->setObjectName(QStringLiteral("muted"));
    m_missingGridNote->setWordWrap(true);
    m_missingGridNote->hide();
    connect(m_missingPhotoModel, &QAbstractItemModel::modelReset, this, [this] {
        const int without = m_missingPhotoModel->speciesCount() - m_missingPhotoModel->withPhotoCount();
        m_missingGridNote->setText(
            without == 1 ? tr("1 of these has no reference photo yet: Fetch Reference Photos, on the Reference "
                              "Photos tab, gets it.")
                         : tr("%1 of these have no reference photo yet: Fetch Reference Photos, on the Reference "
                              "Photos tab, gets them.").arg(without));
        m_missingGridNote->setVisible(without > 0 && m_missingAsGrid->isChecked());
    });

    m_missingStack = new QStackedWidget(this);
    m_missingStack->addWidget(m_missingList);
    m_missingStack->addWidget(m_missingGrid);
    m_missingStack->setCurrentWidget(m_missingAsGrid->isChecked() ? static_cast<QWidget *>(m_missingGrid)
                                                                  : m_missingList);
    connect(m_missingAsGrid, &QAbstractButton::toggled, this, [this](bool grid) {
        m_app.settings().setMissingAsGrid(grid);
        m_missingStack->setCurrentWidget(grid ? static_cast<QWidget *>(m_missingGrid) : m_missingList);
        if (!grid)
            m_missingGridNote->hide();
        updateMissingList();
    });

    // With nothing to list: why, and the next step.
    m_missingCard = new EmptyCard(this);
    m_missingChooseTree = m_missingCard->addButton(m_chooseTreeAction);
    m_missingNewTree = m_missingCard->addButton(m_newTreeAction);
    m_missingShowBelow = m_missingCard->addButton(tr("Show Subspecies"));
    connect(m_missingShowBelow, &QPushButton::clicked, this, [this] { m_missingInfra->setChecked(true); });
    m_missingClearFilter = m_missingCard->addButton(tr("Clear Filter"));
    connect(m_missingClearFilter, &QPushButton::clicked, m_missingSearch, &QLineEdit::clear);
    m_missingBody = new QStackedWidget(this);
    m_missingBody->addWidget(m_missingStack);
    m_missingBody->addWidget(m_missingCard);

    auto *content = new QWidget(this);
    auto *layout = new QVBoxLayout(content);
    layout->addWidget(m_missingHeader);
    layout->addWidget(m_missingGridNote);
    layout->addWidget(m_missingBody, 1);

    TaxonListPage *page = wrapTaxonList(content, m_missingHeader, true);
    page->addList(m_missingList, Qt::UserRole);
    page->addList(m_missingGrid, model::ReferencePhotoModel::InatIdRole);
    m_missingPage = page;
    return m_missingPage;
}

QWidget *MainWindow::buildLifeListPage()
{
    LifeListPage::Hooks hooks;
    hooks.onlineOnlyRenditions = [this](const QList<int> &ids) { return onlineOnlyRenditions(ids); };
    hooks.fetchPhotos = [this](const QStringList &paths, std::function<void()> then) { fetchPhotos(paths, std::move(then)); };
    hooks.requestScan = [this](std::function<void()> then) { requestScan(std::move(then)); };
    hooks.showInViewer = [this](const QVector<ImageViewer::Item> &items, int start) { showInViewer(items, start); };
    m_lifeListPage = new LifeListPage(m_app, std::move(hooks), this);
    connect(m_lifeListPage, &LifeListPage::statusMessage, this, [this](const QString &text, int timeoutMs) {
        if (text.isEmpty())
            statusBar()->clearMessage();
        else
            statusBar()->showMessage(text, timeoutMs);
    });
    connect(m_lifeListPage, &LifeListPage::showTaxonPhotos, this, [this](qint64 inatId) {
        selectTaxonInTree(inatId);
        switchToTreeTab(m_tabs->widget(0));   // Photos of Tree Selection
    });
    connect(m_lifeListPage, &LifeListPage::countChanged, this, [this](int shown) {
        labelTreeTab(m_lifeListTab, tr("Life List"),
                     tr("Photographic Life List: every species, by the date of its first photo"), shown);
    });
    m_lifeListPage->setCardActions(m_chooseTreeAction, m_newTreeAction, m_clearTakenWhereAction,
                                   m_viewReviewAction);
    m_lifeListTab = wrapTaxonList(m_lifeListPage, m_lifeListPage->header(), true);
    m_lifeListTab->addList(m_lifeListPage->view(), model::LifeListModel::InatIdRole);
    m_lifeListTab->setPanelSuppressed(m_lifeListPage->isCardShown());
    connect(m_lifeListPage, &LifeListPage::cardShown, m_lifeListTab, &TaxonListPage::setPanelSuppressed);
    return m_lifeListTab;
}

void MainWindow::reloadLifeList()
{
    if (m_lifeListPage)
        m_lifeListPage->reload(currentProjectId(), m_projectCombo ? m_projectCombo->currentText() : QString(),
                               m_photoFilter);
    // The other pages that follow the life list, when they're what's shown.
    if (m_statisticsPage && m_tabs && m_tabs->currentWidget() == m_statisticsPage)
        m_statisticsPage->reload(currentProjectId(), m_photoFilter);
}

namespace {

// Rows of the "Not in Any Tree" tab's Show combo (m_untreedMode).
enum UntreedMode {
    UntreedNotInAnyTree = 0,
    UntreedNotInSelectedTree = 1,
    UntreedAboveSpecies = 2,
};

} // namespace

QWidget *MainWindow::buildUntreedPage()
{
    m_untreedHeader = new QLabel(this);
    m_untreedHeader->setWordWrap(true);
    m_untreedHeader->setProperty("keyHint", true);   // muted, under the header

    m_untreedTabHeader = new TabHeader(tr("Filter by common or scientific name…"), this);
    m_untreedSearch = m_untreedTabHeader->filter();
    connect(m_untreedSearch, &QLineEdit::textChanged, this, &MainWindow::updateUntreedList);

    m_untreedMode = new QComboBox(this);
    m_untreedMode->addItem(tr("Taxa not in any tree"));             // UntreedNotInAnyTree
    m_untreedMode->addItem(tr("Taxa not in the selected tree"));    // UntreedNotInSelectedTree
    m_untreedMode->addItem(tr("Identified only to genus or higher"));   // UntreedAboveSpecies
    connect(m_untreedMode, &QComboBox::currentIndexChanged, this, &MainWindow::reloadUntreedTaxa);

    m_untreedTabHeader->addWidget(m_untreedMode);

    m_untreedList = new QTreeWidget(this);
    m_untreedList->setColumnCount(3);
    m_untreedList->setHeaderLabels({tr("Taxon"), tr("Rank"), tr("Photos")});
    m_untreedList->setRootIsDecorated(false);
    m_untreedList->setAlternatingRowColors(true);
    m_untreedList->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_untreedList->setSortingEnabled(true);
    m_untreedList->sortByColumn(0, Qt::AscendingOrder);
    // Taxon and Rank are user-draggable (a Stretch/ResizeToContents section
    // can't be resized by hand); Photos, the last column, takes up the slack.
    m_untreedList->header()->setSectionResizeMode(QHeaderView::Interactive);
    m_untreedList->header()->setStretchLastSection(true);
    m_untreedList->header()->resizeSection(0, 240);
    m_untreedList->header()->resizeSection(1, 85);
    m_untreedList->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_untreedList, &QWidget::customContextMenuRequested, this,
            &MainWindow::showUntreedListContextMenu);
    connect(m_untreedList, &QTreeWidget::itemSelectionChanged, this,
            &MainWindow::updateUntreedGridScope);

    // Text/tooltip set per mode by reloadUntreedTaxa(): "Add to Selected Tree",
    // or "Reassign to Taxon…" when listing genus-or-higher identifications.
    m_untreedAddButton = new QPushButton(this);
    connect(m_untreedAddButton, &QPushButton::clicked, this, [this] {
        if (m_untreedMode->currentIndex() == UntreedAboveSpecies) {
            reassignPhotos(m_untreedGrid, m_untreedModel);
            return;
        }
        const QList<QTreeWidgetItem *> selected = m_untreedList->selectedItems();
        if (selected.size() == 1)
            addUntreedTaxonToTree(selected.first(), currentProjectId());
    });

    // Every taxon listed into one tree: the trees they fit in offered first.
    m_untreedAddAllButton = new QPushButton(tr("Add All Shown to a Tree…"), this);
    m_untreedAddAllButton->setObjectName(QStringLiteral("untreedAddAll"));
    m_untreedAddAllButton->setToolTip(tr("Add every taxon listed (and its ancestors) to one reference tree."));
    connect(m_untreedAddAllButton, &QPushButton::clicked, this, &MainWindow::addAllUntreedToTree);

    auto *listPanel = new QWidget(this);
    auto *listLayout = new QVBoxLayout(listPanel);
    listLayout->setContentsMargins(0, 0, 0, 0);
    listLayout->addWidget(m_untreedList, 1);
    auto *buttonRow = new QHBoxLayout;
    buttonRow->addWidget(m_untreedAddButton);
    buttonRow->addWidget(m_untreedAddAllButton);
    listLayout->addLayout(buttonRow);

    m_untreedModel = new model::CaptureListModel(m_app.database(), m_app.thumbnails(), this);
    m_untreedModel->setStatusFilter(QStringLiteral("confirmedOrAuto"));
    m_untreedGrid = makeCaptureGrid(m_untreedModel);
    m_untreedGrid->setItemDelegate(new CaptureDelegate(m_untreedGrid));
    connect(m_untreedGrid, &QAbstractItemView::doubleClicked, this,
            [this](const QModelIndex &i) { openViewer(m_untreedModel, i); });

    auto *split = new QSplitter(Qt::Horizontal, this);
    split->addWidget(listPanel);
    split->addWidget(wrapGrid(m_untreedGrid, m_untreedModel, QStringLiteral("untreed")));
    split->setStretchFactor(0, 2);
    split->setStretchFactor(1, 3);

    // With nothing to list: why, and the next step.
    m_untreedCard = new EmptyCard(this);
    m_untreedChooseTree = m_untreedCard->addButton(m_chooseTreeAction);
    m_untreedNewTree = m_untreedCard->addButton(m_newTreeAction);
    m_untreedClearFilter = m_untreedCard->addButton(tr("Clear Filter"));
    connect(m_untreedClearFilter, &QPushButton::clicked, m_untreedSearch, &QLineEdit::clear);
    m_untreedBody = new QStackedWidget(this);
    m_untreedBody->addWidget(split);
    m_untreedBody->addWidget(m_untreedCard);

    auto *content = new QWidget(this);
    auto *layout = new QVBoxLayout(content);
    layout->addWidget(m_untreedTabHeader);
    layout->addWidget(m_untreedHeader);
    layout->addWidget(m_untreedBody, 1);
    // The names' keys, without a species panel: the photos have theirs.
    TaxonListPage *page = wrapTaxonList(content, m_untreedTabHeader, false);
    page->addList(m_untreedList, Qt::UserRole);
    return page;   // populated by refreshCoverage() -> reloadUntreedTaxa()
}

void MainWindow::updateUntreedCard()
{
    if (!m_untreedCard)
        return;
    const int mode = m_untreedMode->currentIndex();
    const QString filter = m_untreedSearch->text().trimmed();
    bool card = true;
    if (mode == UntreedNotInSelectedTree && currentProjectId() <= 0) {
        const bool any = m_untreedCard->anyTrees(m_untreedChooseTree);
        m_untreedCard->setMessage(EmptyCard::noTreeTitle(any),
                                  tr("This lists the photographed taxa that a reference tree doesn't have.")
                                      + QLatin1Char(' ') + EmptyCard::noTreeEnding(any),
                                  {m_untreedChooseTree, m_untreedNewTree});
    } else if (m_untreedTaxa.isEmpty()) {
        switch (mode) {
        case UntreedNotInSelectedTree:
            m_untreedCard->setMessage(tr("Everything's in this tree"),
                                      tr("Every taxon you've photographed is in the selected reference tree."));
            break;
        case UntreedAboveSpecies:
            m_untreedCard->setMessage(tr("Every photo is identified to species"),
                                      tr("None of your photos is identified only to a genus, family or higher."));
            break;
        default:
            m_untreedCard->setMessage(tr("Every photo is in a tree"),
                                      tr("Every taxon you've photographed is in one of your reference trees."));
            break;
        }
    } else if (m_untreedList->topLevelItemCount() == 0 && !filter.isEmpty()) {
        m_untreedCard->setMessage(tr("No taxa match \u201C%1\u201D").arg(filter), {}, {m_untreedClearFilter});
    } else {
        card = false;
        m_untreedCard->clear();
    }
    m_untreedBody->setCurrentWidget(card ? m_untreedCard : m_untreedBody->widget(0));
    m_untreedHeader->setVisible(!card);
    const int shown = m_untreedList->topLevelItemCount();
    m_untreedTabHeader->setCount(shown == 0 ? tr("No taxa") : tr("%n taxa", nullptr, shown),
                                 shown < m_untreedTaxa.size()
                                     ? tr("\u00B7 %1 hidden").arg(m_untreedTaxa.size() - shown)
                                     : QString());
}

void MainWindow::reloadUntreedTaxa()
{
    if (!m_untreedList)
        return;

    const int pid = currentProjectId();
    const int mode = m_untreedMode->currentIndex();
    m_untreedTaxa.clear();
    if (m_app.database().isOpen()) {
        catalogue::UntreedMatchStore store(m_app.database().connectionName());
        if (mode == UntreedAboveSpecies)
            m_untreedTaxa = store.aboveSpeciesTaxa();
        else if (mode == UntreedNotInSelectedTree && pid > 0)
            m_untreedTaxa = store.untreedTaxa(pid);
        else if (mode == UntreedNotInAnyTree)
            m_untreedTaxa = store.untreedTaxa();
        // Which trees each would fit in: suggested first when adding it.
        m_untreedFits.clear();
        if (mode != UntreedAboveSpecies) {
            QList<qint64> ids;
            for (const catalogue::UntreedTaxon &t : std::as_const(m_untreedTaxa))
                ids << t.inatId;
            for (const auto &[id, trees] : store.fittingTrees(ids).asKeyValueRange()) {
                QList<QPair<int, QString>> fits;
                for (const auto &t : trees)
                    if (mode != UntreedNotInSelectedTree || t.id != pid)
                        fits << qMakePair(t.id, t.name);
                if (!fits.isEmpty())
                    m_untreedFits.insert(id, fits);
            }
        }
        // (UntreedNotInSelectedTree with no tree selected: nothing to compare against.)
        if (!store.error().isEmpty())
            statusBar()->showMessage(tr("Could not list matched taxa: %1").arg(store.error()), 8000);
    }

    QString base, shortBase;
    switch (mode) {
    case UntreedNotInSelectedTree:
        base = tr("Not in This Tree");
        shortBase = tr("Not in This Tree");
        m_untreedHeader->setText(
            tr("Photos matched to a taxon that isn't in the selected reference tree (other "
               "trees may have it). Select taxa to see their photos; right-click one to add "
               "it to a tree."));
        break;
    case UntreedAboveSpecies:
        base = tr("Genus or Higher");
        shortBase = tr("Genus+");
        m_untreedHeader->setText(
            tr("Photos identified only to genus (or family, order…), not to a species — "
               "whether or not the taxon is in a tree. Select taxa to see their photos, then "
               "use Reassign to narrow photos you've since identified down to a species."));
        break;
    default:
        base = tr("Not in Any Tree");
        shortBase = tr("Not in a Tree");
        m_untreedHeader->setText(
            tr("Photos matched to a taxon that isn't in any of your reference trees — "
               "for example a subspecies or variety a tree doesn't list, or a species "
               "outside every tree's scope. Select taxa to see their photos; right-click "
               "one to add it to a tree."));
        break;
    }

    if (mode == UntreedAboveSpecies) {
        m_untreedAddButton->setText(tr("Reassign to Taxon…"));
        m_untreedAddButton->setToolTip(
            tr("Reassign the photos selected in the grid (or, with none selected, every "
               "photo shown) to a different taxon."));
    } else {
        m_untreedAddButton->setText(tr("Add to Selected Tree"));
        m_untreedAddButton->setToolTip(
            tr("Add the highlighted taxon (and its ancestors) to the reference tree selected "
               "on the left. Right-click a taxon to add it to a different tree."));
    }

    labelTreeTab(m_untreedPage, shortBase, base, int(m_untreedTaxa.size()));

    updateUntreedList();
}

void MainWindow::updateUntreedList()
{
    if (!m_untreedList)
        return;

    QSet<qint64> previouslySelected;
    for (QTreeWidgetItem *item : m_untreedList->selectedItems())
        previouslySelected.insert(item->data(0, Qt::UserRole).toLongLong());

    const QString filter = m_untreedSearch->text().trimmed();

    {
        // One grid reload for the whole rebuild, not one per cleared/restored row.
        QSignalBlocker block(m_untreedList);
        m_untreedList->setSortingEnabled(false);
        m_untreedList->clear();
        for (const catalogue::UntreedTaxon &t : m_untreedTaxa) {
            if (!filter.isEmpty() && !t.name.contains(filter, Qt::CaseInsensitive)
                && !t.commonName.contains(filter, Qt::CaseInsensitive))
                continue;

            auto *item = new QTreeWidgetItem(m_untreedList);
            item->setText(0, !t.commonName.isEmpty() && t.commonName != t.name
                                 ? QStringLiteral("%1  ·  %2").arg(t.name, t.commonName)
                                 : t.name);
            {
                QStringList fits;
                for (const auto &f : m_untreedFits.value(t.inatId))
                    fits << f.second;
                item->setToolTip(0, fits.isEmpty() ? item->text(0)
                                                   : item->text(0) + QLatin1Char('\n')
                                                         + tr("Fits: %1").arg(fits.join(QStringLiteral(", "))));
            }
            item->setData(0, Qt::UserRole, t.inatId);
            item->setData(0, Qt::UserRole + 1, t.name);
            item->setText(1, t.rank);
            item->setData(2, Qt::DisplayRole, t.photoCount);
            item->setToolTip(2, tr("%1 confirmed, %2 auto-applied")
                                    .arg(t.confirmedCount)
                                    .arg(t.photoCount - t.confirmedCount));
            if (previouslySelected.contains(t.inatId))
                item->setSelected(true);
        }
        m_untreedList->setSortingEnabled(true);
    }
    updateUntreedGridScope();
    updateUntreedCard();
}

void MainWindow::updateUntreedGridScope()
{
    if (!m_untreedModel)
        return;

    // No selection shows every listed taxon's photos at once.
    QList<QTreeWidgetItem *> items = m_untreedList->selectedItems();
    if (items.isEmpty()) {
        for (int i = 0; i < m_untreedList->topLevelItemCount(); ++i)
            items << m_untreedList->topLevelItem(i);
    }
    m_untreedAddAllButton->setVisible(m_untreedMode->currentIndex() != UntreedAboveSpecies);
    m_untreedAddAllButton->setEnabled(m_untreedList->topLevelItemCount() > 0 && m_projectCombo->count() > 0);
    m_untreedAddButton->setEnabled(
        m_untreedMode->currentIndex() == UntreedAboveSpecies
            ? !items.isEmpty()
            : m_untreedList->selectedItems().size() == 1 && currentProjectId() > 0);

    // An empty taxon set means "no narrowing" to CaptureListModel (the whole
    // library), so hide the grid instead when nothing is listed.
    m_untreedGrid->setVisible(!items.isEmpty());
    if (items.isEmpty())
        return;

    QList<qint64> ids;
    ids.reserve(items.size());
    for (QTreeWidgetItem *item : items)
        ids << item->data(0, Qt::UserRole).toLongLong();
    std::sort(ids.begin(), ids.end());   // stable order, so an unchanged set doesn't reload
    m_untreedModel->setTaxonSetScope(0, ids);
}

void MainWindow::showUntreedListContextMenu(const QPoint &pos)
{
    QTreeWidgetItem *item = m_untreedList->itemAt(pos);
    if (!item)
        return;
    const qint64 inatId = item->data(0, Qt::UserRole).toLongLong();

    QMenu menu(this);
    // The trees it fits in (its root is one of its ancestors), straight there.
    QSet<int> fitting;
    for (const auto &[pid, name] : m_untreedFits.value(inatId)) {
        fitting.insert(pid);
        connect(menu.addAction(tr("Add to \u201c%1\u201d").arg(name)), &QAction::triggered, this,
                [this, item, pid] { addUntreedTaxonToTree(item, pid); });
    }
    QMenu *addMenu = menu.addMenu(fitting.isEmpty() ? tr("Add to Reference Tree") : tr("Add to Another Tree"));
    const int current = currentProjectId();
    // Current tree first, then the rest in the combo's (alphabetical) order.
    QList<int> order;
    if (m_projectCombo->findData(current) >= 0)
        order << m_projectCombo->findData(current);
    for (int i = 0; i < m_projectCombo->count(); ++i) {
        if (!order.contains(i))
            order << i;
    }
    for (int i : order) {
        const int pid = m_projectCombo->itemData(i).toInt();
        QString label = m_projectCombo->itemText(i);
        if (pid == current)
            label = tr("%1 (selected)").arg(label);
        if (fitting.contains(pid))
            label = tr("%1 (fits)").arg(label);
        QAction *add = addMenu->addAction(label);
        connect(add, &QAction::triggered, this,
                [this, item, pid] { addUntreedTaxonToTree(item, pid); });
        if (i == order.first() && pid == current && order.size() > 1)
            addMenu->addSeparator();
    }
    addMenu->setEnabled(!order.isEmpty());

    QAction *viewPhoto = menu.addAction(tr("View Reference Photo"));
    connect(viewPhoto, &QAction::triggered, this, [this, inatId] { viewReferencePhoto(inatId); });
    menu.exec(m_untreedList->viewport()->mapToGlobal(pos));
}

void MainWindow::addAllUntreedToTree()
{
    QList<QPair<qint64, QString>> taxa;
    QHash<int, int> fitCount;   // tree -> how many of them fit it
    for (int i = 0; i < m_untreedList->topLevelItemCount(); ++i) {
        const QTreeWidgetItem *item = m_untreedList->topLevelItem(i);
        const qint64 id = item->data(0, Qt::UserRole).toLongLong();
        taxa << qMakePair(id, item->data(0, Qt::UserRole + 1).toString());
        for (const auto &f : m_untreedFits.value(id))
            ++fitCount[f.first];
    }
    if (taxa.isEmpty() || m_projectCombo->count() == 0)
        return;
    QMenu menu(this);
    QList<int> order;
    for (int i = 0; i < m_projectCombo->count(); ++i)
        order << i;
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        return fitCount.value(m_projectCombo->itemData(a).toInt()) > fitCount.value(m_projectCombo->itemData(b).toInt());
    });
    for (int i : order) {
        const int pid = m_projectCombo->itemData(i).toInt();
        const int fits = fitCount.value(pid);
        const QString label = fits > 0 ? tr("%1 (%2 fit)").arg(m_projectCombo->itemText(i)).arg(fits)
                                       : m_projectCombo->itemText(i);
        connect(menu.addAction(label), &QAction::triggered, this, [this, pid, taxa, i] {
            Confirm c;
            c.title = tr("Add to Reference Tree");
            c.text = tr("Add %n taxa to \u201c%1\u201d?", nullptr, int(taxa.size())).arg(m_projectCombo->itemText(i));
            c.detail = tr("Each is fetched from iNaturalist with its ancestors, one after another.");
            for (const auto &t : taxa)
                c.items << t.second;
            c.accept = tr("Add %n Taxa", nullptr, int(taxa.size()));
            if (!ConfirmDialog::ask(this, c) || !ensureCanEdit() || !ensureCatalogueReachable())
                return;
            addTaxaToTree(pid, taxa);
        });
    }
    menu.exec(m_untreedAddAllButton->mapToGlobal(QPoint(0, m_untreedAddAllButton->height())));
}

void MainWindow::addUntreedTaxonToTree(QTreeWidgetItem *item, int projectId)
{
    if (!ensureCanEdit())
        return;
    if (!item || projectId <= 0)
        return;
    const qint64 inatId = item->data(0, Qt::UserRole).toLongLong();
    const QString name = item->data(0, Qt::UserRole + 1).toString();
    if (!ensureCatalogueReachable())
        return;
    addTaxonToTree(projectId, inatId, name);
}

QWidget *MainWindow::buildReferencePhotosPage()
{
    m_refPhotoModel = new model::ReferencePhotoModel(m_app.database(), m_app.photoCache(), this);
    // The filter: by either name (both are in the card's text).
    m_refPhotoFilter = new QSortFilterProxyModel(this);
    m_refPhotoFilter->setSourceModel(m_refPhotoModel);
    m_refPhotoFilter->setFilterCaseSensitivity(Qt::CaseInsensitive);

    m_refPhotoHeader = new TabHeader(tr("Filter by common or scientific name…"), this);
    connect(m_refPhotoHeader->filter(), &QLineEdit::textChanged, this, [this](const QString &text) {
        m_refPhotoFilter->setFilterFixedString(text.trimmed());
        updateReferencePhotoStatus();
    });

    m_refPhotoExportButton = new QToolButton(this);
    m_refPhotoExportButton->setText(tr("Export Contact Sheet…"));
    m_refPhotoExportButton->setToolTip(
        tr("Save these reference photos as a printable PDF contact sheet: a grid of "
           "thumbnails with their names."));
    m_refPhotoExportButton->setFocusPolicy(Qt::TabFocus);
    m_refPhotoExportButton->setEnabled(false);
    connect(m_refPhotoExportButton, &QToolButton::clicked, this, &MainWindow::exportReferenceContactSheet);
    m_refPhotoHeader->addWidget(m_refPhotoExportButton);

    auto *fetchButton = new QToolButton(this);
    fetchButton->setText(tr("Fetch Reference Photos"));
    fetchButton->setToolTip(
        tr("Download a representative photo for each species in this reference tree "
           "from iNaturalist."));
    fetchButton->setFocusPolicy(Qt::TabFocus);
    connect(fetchButton, &QToolButton::clicked, this, &MainWindow::fetchReferencePhotos);
    m_refPhotoHeader->addWidget(fetchButton);

    m_refPhotoGrid = new QListView(this);
    m_refPhotoGrid->setModel(m_refPhotoFilter);
    m_refPhotoGrid->setViewMode(QListView::IconMode);
    m_refPhotoGrid->setResizeMode(QListView::Adjust);
    m_refPhotoGrid->setMovement(QListView::Static);
    m_refPhotoGrid->setUniformItemSizes(true);
    m_refPhotoGrid->setSelectionMode(QAbstractItemView::SingleSelection);
    m_refPhotoGrid->setEditTriggers(QAbstractItemView::NoEditTriggers);
    // Framed cards, as Missing's grid: the photo, then its names.
    m_refPhotoGrid->setItemDelegate(new ReferencePhotoDelegate(160, m_refPhotoGrid));
    m_refPhotoGrid->setSpacing(0);
    m_refPhotoGrid->setMouseTracking(true);   // a card's frame lights up under the pointer
    connect(m_refPhotoGrid, &QAbstractItemView::doubleClicked, this, [](const QModelIndex &idx) {
        const qint64 inatId = idx.data(model::ReferencePhotoModel::InatIdRole).toLongLong();
        if (inatId > 0)
            QDesktopServices::openUrl(
                QUrl(QStringLiteral("https://www.inaturalist.org/taxa/%1").arg(inatId)));
    });
    m_refPhotoGrid->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_refPhotoGrid, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        const QModelIndex idx = m_refPhotoGrid->indexAt(pos);
        if (!idx.isValid())
            return;
        m_refPhotoGrid->setCurrentIndex(idx);
        QMenu menu(this);
        QAction *larger = menu.addAction(tr("View Larger Image"), this,
                                         [this, idx] { viewLargeReferencePhoto(idx); });
        larger->setEnabled(!idx.data(model::ReferencePhotoModel::PhotoUrlRole).toString().isEmpty());
        menu.setDefaultAction(larger);
        const qint64 inatId = idx.data(model::ReferencePhotoModel::InatIdRole).toLongLong();
        menu.addAction(tr("Show in Tree"), this, [this, inatId] {
            selectTaxonInTree(inatId);
            switchToTreeTab(m_tabs->widget(0));   // Photos of Tree Selection
        });
        menu.addAction(tr("Open on iNaturalist"), this, [inatId] {
            QDesktopServices::openUrl(QUrl(QStringLiteral("https://www.inaturalist.org/taxa/%1").arg(inatId)));
        })->setEnabled(inatId > 0);
        menu.exec(m_refPhotoGrid->viewport()->mapToGlobal(pos));
    });
    connect(m_refPhotoModel, &QAbstractItemModel::modelReset, this,
            &MainWindow::updateReferencePhotoStatus);

    // With nothing to show: why, and the next step.
    m_refPhotoCard = new EmptyCard(this);
    m_refPhotoChooseTree = m_refPhotoCard->addButton(m_chooseTreeAction);
    m_refPhotoNewTree = m_refPhotoCard->addButton(m_newTreeAction);
    m_refPhotoClearFilter = m_refPhotoCard->addButton(tr("Clear Filter"));
    connect(m_refPhotoClearFilter, &QPushButton::clicked, m_refPhotoHeader->filter(), &QLineEdit::clear);
    m_refPhotoBody = new QStackedWidget(this);
    m_refPhotoBody->addWidget(m_refPhotoGrid);
    m_refPhotoBody->addWidget(m_refPhotoCard);

    auto *content = new QWidget(this);
    auto *layout = new QVBoxLayout(content);
    layout->addWidget(m_refPhotoHeader);
    layout->addWidget(m_refPhotoBody, 1);

    TaxonListPage *page = wrapTaxonList(content, m_refPhotoHeader, true);
    page->addList(m_refPhotoGrid, model::ReferencePhotoModel::InatIdRole);
    m_refPhotoPage = page;
    return m_refPhotoPage;   // brought up to date when a tree is chosen (the model resets)
}

void MainWindow::updateReferencePhotoStatus()
{
    if (!m_refPhotoHeader || !m_refPhotoModel)
        return;

    const int total = m_refPhotoModel->speciesCount();
    const int withPhoto = m_refPhotoModel->withPhotoCount();
    const int shown = m_refPhotoFilter->rowCount();
    const QString filter = m_refPhotoHeader->filter()->text().trimmed();
    m_refPhotoExportButton->setEnabled(total > 0);
    const QString species = total == 1 ? tr("1 species") : tr("%1 species").arg(total);
    if (total == 0)
        m_refPhotoHeader->setCount(tr("No species"));
    else if (!filter.isEmpty())
        m_refPhotoHeader->setCount(tr("%1 of %2").arg(shown).arg(species));
    else
        m_refPhotoHeader->setCount(species, tr("· %1 with a reference photo").arg(withPhoto));

    bool card = true;
    if (!m_projectCombo || currentProjectId() <= 0) {   // (called once before the panel is built)
        const bool any = m_refPhotoCard->anyTrees(m_refPhotoChooseTree);
        m_refPhotoCard->setMessage(EmptyCard::noTreeTitle(any),
                                   tr("Reference shows an iNaturalist photo of each species in a reference tree, "
                                      "to compare with yours.") + QLatin1Char(' ') + EmptyCard::noTreeEnding(any),
                                   {m_refPhotoChooseTree, m_refPhotoNewTree});
    } else if (total == 0) {
        m_refPhotoCard->setMessage(tr("No species here"),
                                   tr("This tree, or the taxon chosen in it, has no species yet. Build or refresh "
                                      "the tree from iNaturalist, from the Reference Tree menu."));
    } else if (shown == 0) {
        m_refPhotoCard->setMessage(tr("No species match \u201C%1\u201D").arg(filter), {}, {m_refPhotoClearFilter});
    } else {
        card = false;
        m_refPhotoCard->clear();
    }
    m_refPhotoBody->setCurrentWidget(card ? static_cast<QWidget *>(m_refPhotoCard) : m_refPhotoGrid);
    if (auto *page = qobject_cast<TaxonListPage *>(m_refPhotoPage))
        page->setPanelSuppressed(card);

    labelTreeTab(m_refPhotoPage, tr("Reference"),
                 tr("Reference Photos: iNaturalist photos of the tree's taxa, to compare with yours"), total);
}

void MainWindow::maybeFetchReferencePhotos()
{
    const int pid = currentProjectId();
    if (pid <= 0 || !m_refPhotoFetcher || m_refPhotoFetcher->isRunning())
        return;
    if (m_app.taxonomyStore().projectLeafTaxaMissingPhoto(pid).isEmpty())
        return;

    if (m_fetchRefPhotosAction)
        m_gate.setBusy(m_fetchRefPhotosAction, true);
    statusBar()->showMessage(tr("Fetching reference photos from iNaturalist…"));
    m_refPhotoFetcher->start(pid);
}

void MainWindow::fetchReferencePhotos()
{
    if (!ensureCanEdit())
        return;
    if (m_refPhotoFetcher && m_refPhotoFetcher->isRunning())
        return;

    const int pid = currentProjectId();
    if (pid <= 0) {
        notReady(tr("Fetch Reference Photos needs a reference tree: choose one first."));
        return;
    }
    if (!ensureCatalogueReachable())
        return;
    if (m_app.taxonomyStore().projectLeafTaxaMissingPhoto(pid).isEmpty()) {
        m_app.notices().muted(tr("Every species in \"%1\" already has a reference photo.")
                                  .arg(m_projectCombo->currentText()));
        return;
    }

    switchToTreeTab(m_refPhotoPage);
    if (m_fetchRefPhotosAction)
        m_gate.setBusy(m_fetchRefPhotosAction, true);
    statusBar()->showMessage(tr("Fetching reference photos from iNaturalist…"));
    beginTaskProgress(tr("Fetching Reference Photos"), [this] { m_refPhotoFetcher->cancel(); });
    m_refPhotoFetcher->start(pid);
}

void MainWindow::updateCommonNames(bool interactive)
{
    if (!m_commonNameFetcher || m_commonNameFetcher->isRunning())
        return;
    if (!m_app.catalogueEditable()) {
        if (interactive)
            ensureCanEdit();
        return;   // a read-only shared copy: its editor keeps these current
    }
    if (interactive && !ensureCanEdit())
        return;
    using Scope = taxonomy::CommonNameFetcher::Scope;
    // From the menu: the taxa photos are matched to, with progress (a few
    // minutes), then a match; everything else carries on in the background.
    const int photoTaxa = interactive ? int(m_commonNameFetcher->due(Scope::PhotoTaxa).size()) : 0;
    if (photoTaxa == 0) {
        const int rest = int(m_commonNameFetcher->due(Scope::All).size());
        if (interactive) {
            m_app.notices().ok(rest == 0 ? tr("Every taxon in your reference trees has had its common names "
                                              "fetched in the last %Ln day(s).",
                                              nullptr, taxonomy::CommonNameFetcher::kRefreshDays)
                                         : tr("Your photos' taxa already have their common names. The other "
                                              "%Ln taxa of your trees are being fetched in the background.",
                                              nullptr, rest));
        }
        if (rest > 0) {
            m_commonNamesInteractive = false;
            m_commonNameFetcher->start(Scope::All);
        }
        return;
    }
    m_commonNamesInteractive = true;
    if (m_updateCommonNamesAction)
        m_updateCommonNamesAction->setEnabled(false);
    beginTaskProgress(tr("Updating Common Names"), [this] {
        m_commonNameFetcher->cancel();
        showTaskCancelling(tr("Stopping…"));
    });
    updateTaskProgress(tr("Fetching the common names of your photos' %Ln taxa from iNaturalist…",
                          nullptr, photoTaxa),
                       0, 0);
    m_commonNameFetcher->start(Scope::PhotoTaxa);
}

void MainWindow::viewLargeReferencePhoto(const QModelIndex &index)
{
    using Model = model::ReferencePhotoModel;
    const QString url = index.data(Model::PhotoUrlRole).toString();
    const QString name = index.data(Model::NameRole).toString();
    const QString common = index.data(Model::CommonNameRole).toString();
    const QString credit = index.data(Model::AttributionRole).toString();
    if (url.isEmpty()) {
        statusBar()->showMessage(tr("%1 has no reference photo yet.").arg(name), 6000);
        return;
    }
    statusBar()->showMessage(tr("Downloading a larger copy of the %1 photo…").arg(name));
    QApplication::setOverrideCursor(Qt::BusyCursor);
    m_app.photoCache().fetchLarge(url, [this, name, common, credit](const QString &path,
                                                                    const QString &error) {
        QApplication::restoreOverrideCursor();
        if (path.isEmpty()) {
            statusBar()->showMessage(tr("Couldn't get a larger copy: %1").arg(error), 8000);
            return;
        }
        statusBar()->clearMessage();
        ImageViewer::Item item;
        item.path = path;
        item.title = common.isEmpty() ? name : QStringLiteral("%1 · %2").arg(common, name);
        // The photographer's credit goes with it: iNaturalist's licences ask for it.
        item.caption = item.title + QStringLiteral(" — iNaturalist reference photo")
                       + (credit.isEmpty() ? QString() : QStringLiteral("\n") + credit);
        item.species = name;
        item.commonName = common;
        item.credit = credit.isEmpty() ? tr("iNaturalist reference photo")
                                       : tr("iNaturalist reference photo, %1").arg(credit);
        item.showFile = false;   // a downloaded copy, not one of yours
        if (!m_refViewer)
            m_refViewer = new ImageViewer(this);
        m_refViewer->show();   // before setItems(): see openViewer()
        m_refViewer->raise();
        m_refViewer->activateWindow();
        m_refViewer->setItems({item}, 0);
    });
}

void MainWindow::exportReferenceContactSheet()
{
    const QString dialogTitle = tr("Export Contact Sheet");
    if (currentProjectId() <= 0) {
        notReady(tr("Export Contact Sheet needs a reference tree: choose one first."));
        return;
    }
    if (!m_refPhotoModel || m_refPhotoModel->speciesCount() == 0) {
        m_app.notices().muted(tr("There are no reference photos to put on a contact sheet for this selection."));
        return;
    }
    if (m_refPhotoModel->withPhotoCount() == 0) {
        m_app.notices().muted(tr("None of these species has a reference photo yet: use Fetch Reference Photos "
                                  "first."));
        return;
    }

    // A snapshot of exactly what the Reference Photos tab lists now.
    const QList<model::ReferencePhotoModel::Row> rows = m_refPhotoModel->rows();

    const QString treeName = m_projectCombo->currentData(kProjectNameRole).toString();
    collection::ContactSheetOptions options = m_app.settings().contactSheetOptions();
    options.title = treeName;
    const QModelIndex taxonIndex = m_treeView->currentIndex();
    if (m_selectedTaxon > 0 && taxonIndex.isValid())
        options.subtitle = taxonIndex.data(model::TaxonomyTreeModel::NameRole).toString();

    QString folder = m_app.settings().contactSheetFolder();
    if (folder.isEmpty() || !QFileInfo(folder).isDir())
        folder = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString baseName = util::sanitizeFilenameComponent(
        options.subtitle.isEmpty() ? tr("%1 contact sheet").arg(treeName)
                                   : tr("%1 - %2 contact sheet").arg(treeName, options.subtitle));
    const QString initialPath = QDir(folder).filePath(baseName + QStringLiteral(".pdf"));

    ContactSheetDialog dialog(options, initialPath, m_refPhotoModel->speciesCount(),
                              m_refPhotoModel->withPhotoCount(), this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    options = dialog.options();
    const QString path = dialog.outputPath();
    m_app.settings().setContactSheetOptions(options);
    m_app.settings().setContactSheetFolder(QFileInfo(path).absolutePath());

    // Gather every photo, downloading any not yet cached. ready() fires for
    // failures too, so the wait always ends.
    net::PhotoCache &cache = m_app.photoCache();
    QSet<QString> pending;
    for (const auto &row : rows) {
        if (!row.photoUrl.isEmpty() && cache.photo(row.photoUrl).isNull()
            && !cache.hasFailed(row.photoUrl))
            pending.insert(row.photoUrl);
    }
    if (!pending.isEmpty()) {
        QProgressDialog progress(tr("Downloading reference photos…"), tr("Cancel"), 0,
                                 int(pending.size()), this);
        progress.setWindowTitle(dialogTitle);
        progress.setWindowModality(Qt::WindowModal);
        progress.setMinimumDuration(0);
        progress.setValue(0);
        QEventLoop loop;
        int done = 0;
        const auto readyConnection =
            connect(&cache, &net::PhotoCache::ready, &loop, [&](const QString &url) {
                if (!pending.remove(url))
                    return;
                progress.setValue(++done);
                if (pending.isEmpty())
                    loop.quit();
            });
        connect(&progress, &QProgressDialog::canceled, &loop, &QEventLoop::quit);
        loop.exec();
        disconnect(readyConnection);
        if (!pending.isEmpty())
            return;   // cancelled
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);
    QHash<qint64, QString> groups;
    if (!options.groupRank.isEmpty()) {
        QList<qint64> ids;
        ids.reserve(rows.size());
        for (const auto &row : rows)
            ids.append(row.inatId);
        groups = taxonomy::TaxonomyStore(m_app.database().connectionName())
                     .ancestorNamesAtRank(ids, options.groupRank);
    }

    QList<collection::ContactSheetEntry> entries;
    entries.reserve(rows.size());
    for (const auto &row : rows) {
        collection::ContactSheetEntry entry;
        entry.name = row.name;
        entry.commonName = row.commonName;
        entry.attribution = row.attribution;
        entry.group = groups.value(row.inatId);
        if (!row.photoUrl.isEmpty())
            entry.photo = cache.photo(row.photoUrl).toImage();
        entries.append(std::move(entry));
    }

    QString error;
    int pages = 0;
    const bool ok = collection::writeContactSheet(path, entries, options, &error, &pages);
    QApplication::restoreOverrideCursor();
    if (!ok) {
        m_app.notices().error(tr("Couldn't save the contact sheet: %1").arg(error));
        return;
    }

    Notice saved;
    saved.text = tr("Saved the contact sheet (%n page(s)) to %1.", nullptr, pages).arg(QDir::toNativeSeparators(path));
    saved.actions = {{tr("Open PDF"), [path] { QDesktopServices::openUrl(QUrl::fromLocalFile(path)); }},
                     {tr("Show Folder"),
                      [path] { QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath())); }}};
    saved.timeoutMs = 15000;
    m_app.notices().post(saved);
}

void MainWindow::exportReferenceTreePhotos()
{
    if (m_app.exportService().isRunning())
        return;

    const int pid = currentProjectId();
    if (pid <= 0) {
        notReady(tr("Export Photo Collection needs a reference tree: choose one first."));
        return;
    }
    if (!ensureCatalogueReachable())
        return;

    ExportDialog dialog(m_app.database(), m_app.thumbnails(), pid, m_projectCombo->currentText(),
                       m_treeModel->visibleTaxonIds(), m_treeModel->photographedOnly(),
                       m_app.settings().exportDestFolder(),
                       m_app.settings().exportCollectionFolder(),
                       m_app.settings().exportIncludeRaw(),
                       m_app.settings().exportThumbnailsOnly(), this);
    dialog.setFileNaming(m_app.settings().exportRenameFiles(),
                         m_app.settings().exportFileNamePattern(),
                         m_app.settings().exportAuthorName());
    if (dialog.exec() != QDialog::Accepted)
        return;
    collection::ExportOptions options = dialog.options();
    m_app.settings().setExportIncludeRaw(options.includeRaw);
    // The naming pattern is kept even when an update used its collection's
    // own, so the next new collection starts from the user's choice.
    m_app.settings().setExportRenameFiles(dialog.renamesFiles());
    m_app.settings().setExportFileNamePattern(dialog.fileNamePattern());
    m_app.settings().setExportAuthorName(dialog.authorName());
    // Update mode fixes this to the collection's own choice, so only a new
    // collection's choice is remembered.
    if (!dialog.updatesExistingCollection())
        m_app.settings().setExportThumbnailsOnly(options.thumbnailPx > 0);
    options.thumbnailCacheDir = m_app.thumbnails().cacheDir();
    m_exportThumbnails = options.thumbnailPx > 0;

    const QString destRoot = dialog.destRoot();
    if (dialog.updatesExistingCollection()) {
        m_app.settings().setExportCollectionFolder(destRoot);
    } else {
        if (!QDir().mkpath(destRoot)) {
            m_app.notices().error(tr("Couldn't make the folder %1.").arg(QDir::toNativeSeparators(destRoot)));
            return;
        }
        m_app.settings().setExportDestFolder(destRoot);
    }

    auto start = [this, pid, destRoot, options] {
        m_gate.setBusy(m_exportTreePhotosAction, true);
        m_exportCancelling = false;
        statusBar()->showMessage(tr("Exporting photos…"));
        beginTaskProgress(tr("Exporting Photo Collection"), [this] {
            m_exportCancelling = true;
            m_app.exportService().cancel();
            showTaskCancelling(tr("Cancelling — finishing the file currently being copied…"));
        });
        updateTaskProgress(tr("Checking the destination folder…"), 0, 0);
        m_app.exportService().start(pid, destRoot, options);
    };
    // Photos only online have to come down first.
    if (const QStringList online = onlineOnlyRenditionsOfTree(pid); !online.isEmpty()) {
        Confirm c;
        c.title = tr("Export Photo Collection");
        c.text = tr("%Ln of this tree's photo files are kept online, not on this computer. Download them before "
                    "exporting?",
                    nullptr, int(online.size()));
        c.detail = tr("Otherwise the export leaves them out.");
        c.accept = tr("Download, Then Export");
        c.extra = {tr("Export Without Them")};
        const int answer = ConfirmDialog::choose(this, c);
        if (answer < 0)
            return;
        if (answer == 0) {
            fetchPhotos(online, start);
            return;
        }
    }
    start();
}

void MainWindow::downloadSelectedInatPhotos(const QList<inat::ImportItem> &items)
{
    if (!ensureCanEdit())
        return;
    if (m_inatImportService->isRunning() || items.isEmpty())
        return;

    // Trying again those that didn't arrive: into the same folder.
    const bool again = std::all_of(items.cbegin(), items.cend(), [this](const inat::ImportItem &i) {
        return m_inatRetryPhotos.contains(i.photoId);
    });
    InatDownloadDialog dialog(items, m_app.settings(), &m_app.photoCache(),
                              again && QDir(m_inatRetryFolder).exists() ? m_inatRetryFolder : QString(), this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const QString destFolder = dialog.folder();
    if (!InatDownloadDialog::isInLibrary(destFolder, m_app.settings().watchedRoots())
        && !agreedOutsideServerFolder(destFolder))
        return;

    // The folders are made as the first photo for each arrives.
    m_inatPendingDestFolder = destFolder;
    m_inatPendingItems = dialog.items();
    m_inatView->downloadPage()->setDownloadEnabled(false);
    m_inatView->downloadPage()->setChecksHeld(true);   // until finishInatPipeline()
    statusBar()->showMessage(tr("Downloading %n photo(s)…", nullptr, items.size()));

    // Locks the rest of the app until the whole pipeline -- download, add to
    // the library, match -- is done; anything else touching the library
    // meanwhile could interrupt it.
    m_inatPipelineActive = true;
    m_inatPipelineCancelled = false;
    beginTaskProgress(tr("Downloading from iNaturalist"), [this] { cancelInatPipeline(); });
    updateTaskProgress(tr("Downloading photo 1 of %1…").arg(items.size()), 0, int(items.size()));
    m_inatImportService->start(m_inatPendingItems);
}

void MainWindow::onInatImportFinished(bool ok, const QString &error, QList<inat::SavedFile> saved)
{
    m_inatView->downloadPage()->setDownloadEnabled(true);
    const bool cancelled = !ok && error == QLatin1String("cancelled");

    // Leave whatever didn't arrive (skipped after retries, or never reached)
    // selected, so trying again is just Download Selected… once more.
    QSet<qint64> savedPhotoIds;
    for (const inat::SavedFile &s : std::as_const(saved))
        savedPhotoIds.insert(s.photoId);
    QSet<qint64> notDownloaded;
    for (const inat::ImportItem &item : std::as_const(m_inatPendingItems)) {
        if (!savedPhotoIds.contains(item.photoId))
            notDownloaded.insert(item.photoId);
    }
    m_inatView->downloadPage()->selectPhotos(notDownloaded);
    m_inatRetryPhotos = notDownloaded;
    m_inatRetryFolder = m_inatPendingDestFolder;

    const QList<inat::FailedDownload> failures = m_inatImportService->failures();
    if (!cancelled && !notDownloaded.isEmpty()) {
        QStringList details;
        for (const inat::FailedDownload &f : failures)
            details << QStringLiteral("%1 (photo %2): %3")
                           .arg(f.item.taxonName)
                           .arg(f.item.photoId)
                           .arg(f.error);
        QString text = ok ? tr("%n photo(s) couldn't be downloaded, even after retrying.", nullptr,
                               int(failures.size()))
                          : tr("Downloading stopped: %1 photos in a row couldn't be downloaded, so the "
                               "connection may be down (%2).")
                                .arg(inat::InatImportService::kMaxConsecutiveFailures)
                                .arg(error);
        text += QLatin1Char(' ')
                + tr("They're still selected on Download My Observations: Download Selected… tries them again.");
        if (!saved.isEmpty())
            text += QLatin1Char(' ')
                    + tr("The %n that did download are being added to your library.", nullptr, int(saved.size()));
        m_app.notices().problems(text, tr("Download from iNaturalist"), details, QString(),
                                 ok ? QStringLiteral("warn") : QStringLiteral("error"));
    }

    if (saved.isEmpty()) {
        finishInatPipeline(cancelled ? tr("Download cancelled — no photos were downloaded.")
                           : ok && failures.isEmpty()
                               ? tr("Nothing was downloaded.")
                               : tr("No photos could be downloaded from iNaturalist."));
        return;
    }

    statusBar()->showMessage(
        tr("Downloaded %n photo(s) — adding \"%1\" to the library…", nullptr, saved.size())
            .arg(m_inatPendingDestFolder),
        6000);
    updateTaskProgress(tr("Adding %n downloaded photo(s) to your library…", nullptr,
                          int(saved.size())),
                       0, 0);

    // Reuses addWatchedFolder()'s own tail: register the new folder, then
    // scan it so its files become real capture rows.
    QStringList roots = m_app.settings().watchedRoots();
    const QString clean = QDir::cleanPath(m_inatPendingDestFolder);
    if (!InatDownloadDialog::isInLibrary(clean, roots)) {
        roots.append(clean);
        m_app.settings().setWatchedRoots(roots);
        updateActionAvailability();
        m_app.libraryWatcher().setRoots(roots);
    }
    updateEmptyState();

    // Provenance can only be stamped once a scan has created the capture rows
    // for these new files. requestScan() guarantees a scan that starts after
    // the last download landed -- the folder watcher has usually kicked one
    // off mid-download already, which would miss the final files.
    const QString connectionName = m_app.database().connectionName();
    const int count = int(saved.size());
    m_inatSaved = saved;
    requestScan([this, connectionName, saved, count] {
        inat::InatImportService::stampProvenance(connectionName, saved);

        if (m_inatPipelineCancelled) {
            finishInatPipeline(
                tr("Cancelled — %n downloaded photo(s) added to the library but not matched. "
                   "Run Match Library to match them.",
                   nullptr, count));
            return;
        }

        // Match just the downloaded photos, not the whole library.
        const QList<qint64> captureIds =
            inat::InatImportService::captureIdsFor(connectionName, saved);
        if (captureIds.isEmpty()) {
            finishInatPipeline(tr("%n photo(s) from iNaturalist added to the library.", nullptr,
                                  count));
            return;
        }
        if (m_app.matchService().isRunning()) {
            finishInatPipeline(
                tr("%n photo(s) from iNaturalist added to the library. Match Library is "
                   "already running — run it again afterwards to match them.",
                   nullptr, count));
            return;
        }
        updateTaskProgress(tr("Matching the downloaded photos…"), 0, 0);
        m_groupMatchName.clear();
        m_matchingDownload = true;
        m_app.matchService().startForCaptures(captureIds);
    });
}

int MainWindow::nameDownloadedPhotos()
{
    const QString connection = m_app.database().connectionName();
    const QHash<qint64, QList<qint64>> unnamed =
        inat::InatImportService::withoutSpecies(connection, m_inatSaved, m_inatPendingItems);
    int named = 0;
    for (auto it = unnamed.cbegin(); it != unnamed.cend(); ++it) {
        const qint64 taxon = it.key();
        const QList<qint64> captures = it.value();
        // Nothing learned from the names: they don't say the species.
        const auto apply = [connection, taxon, captures] {
            match::MatchReviewer reviewer(connection);
            int done = 0;
            for (qint64 id : captures)
                done += reviewer.confirm(id, taxon, false) ? 1 : 0;
            return done;
        };
        if (m_app.taxonomyStore().taxonLocalId(taxon)) {
            named += apply();
            continue;
        }
        QString name;
        for (const inat::ImportItem &i : std::as_const(m_inatPendingItems))
            if (i.taxonInatId == taxon)
                name = i.taxonName;
        withTaxonKnown(taxon, name, tr("Download from iNaturalist"), [this, apply] {
            if (apply() > 0)
                reloadAfterMatching();
        });
    }
    if (named > 0)
        reloadAfterMatching();
    return named;
}

void MainWindow::cancelInatPipeline()
{
    if (!m_inatPipelineActive || m_inatPipelineCancelled)
        return;
    m_inatPipelineCancelled = true;

    if (m_inatImportService->isRunning()) {
        m_inatImportService->cancel();
        showTaskCancelling(tr("Cancelling — finishing the photo currently downloading, then "
                              "adding what's already downloaded to your library…"));
    } else if (m_matchingDownload && m_app.matchService().isRunning()) {
        m_app.matchService().cancel();
        showTaskCancelling(tr("Cancelling matching…"));
    } else if (m_app.scanService().isRunning()) {
        m_app.scanService().cancel();
        showTaskCancelling(tr("Cancelling the library scan…"));
    }
}

void MainWindow::finishInatPipeline(const QString &message)
{
    scheduleGuideRefresh();
    if (m_inatPipelineActive) {
        m_inatPipelineActive = false;
        m_inatPipelineCancelled = false;
        endTaskProgress();
    }
    // However far it got: what was downloaded is labelled In library.
    m_inatView->downloadPage()->setChecksHeld(false);
    statusBar()->showMessage(message, 10000);
}

void MainWindow::selectTaxonInTree(qint64 inatId)
{
    QModelIndex idx = m_treeModel->indexForTaxon(inatId);
    if (!idx.isValid() && m_photographedOnly->isChecked()) {
        // A missing (unphotographed) taxon is hidden by the filter — lift it,
        // keeping the tree's position, then try again.
        m_photographedOnly->setChecked(false);
        idx = m_treeModel->indexForTaxon(inatId);
    }
    if (!idx.isValid())
        return;
    m_treeView->setCurrentIndex(idx);
    m_treeView->scrollTo(idx, QAbstractItemView::PositionAtCenter);
}

void MainWindow::showSpeciesFromStats(qint64 inatId)
{
    if (!m_coverage.byTaxon.contains(inatId)) {
        m_app.notices().muted(currentProjectId() > 0
                                  ? tr("That species isn't in the open reference tree. Choose a tree that has it, then try "
                                       "again.")
                                  : tr("Choose a reference tree that has that species, then try again."),
                              QStringLiteral("stats-taxon"));
        return;
    }
    m_viewTreeAction->setChecked(true);
    selectTaxonInTree(inatId);
}

void MainWindow::onTreeSearchChanged(const QString &text)
{
    m_treeSearchHits = m_treeModel->findTaxa(text);
    m_treeSearchPos = 0;
    if (!m_treeSearchHits.isEmpty())
        selectTaxonInTree(m_treeSearchHits.first());
}

void MainWindow::onTreeSearchNext()
{
    if (m_treeSearchHits.isEmpty())
        return;
    m_treeSearchPos = (m_treeSearchPos + 1) % m_treeSearchHits.size();
    selectTaxonInTree(m_treeSearchHits.at(m_treeSearchPos));
}

void MainWindow::updateEmptyState()
{
    QStackedWidget *stack = m_photoStack;
    if (!stack)
        return;

    const int count = m_model->captureCount();
    const bool filtered = !m_model->statusFilter().isEmpty() || !m_model->search().isEmpty()
                          || m_model->todoFilter() != 0 || m_model->areaFilter().has_value();
    if (m_libraryGridPage)
        m_libraryGridPage->setPanelSuppressed(count == 0);
    if (count > 0) {
        stack->setCurrentIndex(1);
    } else {
        // Why there's nothing, and the buttons for it.
        const bool haveRoots = !m_app.settings().watchedRoots().isEmpty();
        const bool scanning = m_cancelAction->isEnabled();
        enum class Why { NoFolders, Scanning, NotScanned, Filtered } why =
            filtered      ? Why::Filtered
            : !haveRoots  ? Why::NoFolders
            : scanning    ? Why::Scanning
                          : Why::NotScanned;
        switch (why) {
        case Why::NoFolders:
            m_emptyTitle->setText(tr("Start your library"));
            m_emptyHint->setText(tr("Add a folder of photos to start building your library \u2014 or let the "
                                    "guide take you through setting PhotoLife up."));
            break;
        case Why::Scanning:
            m_emptyTitle->setText(tr("Scanning your library\u2026"));
            m_emptyHint->setText(tr("The photos show here as they're catalogued."));
            break;
        case Why::NotScanned:
            m_emptyTitle->setText(tr("No photos catalogued yet"));
            m_emptyHint->setText(tr("Rescan the library to bring in the photos in its folders."));
            break;
        case Why::Filtered:
            m_emptyTitle->setText(tr("No photos match"));
            m_emptyHint->setText(
                !m_model->search().isEmpty()
                    ? tr("Nothing matches \u201c%1\u201d%2.")
                          .arg(m_model->search(), m_model->statusFilter().isEmpty() ? QString()
                                                                                    : tr(" with the Show filter"))
                : m_model->todoFilter() != 0 && m_model->statusFilter().isEmpty()
                    ? tr("Nothing to do here: no photos need that.")
                    : tr("No photos match the Show filter."));
            break;
        }
        m_emptyAddButton->setVisible(why == Why::NoFolders);
        m_emptyGuideButton->setVisible(why == Why::NoFolders);
        m_emptyStopButton->setVisible(why == Why::Scanning);
        m_emptyRescanButton->setVisible(why == Why::NotScanned);
        m_emptyClearButton->setVisible(why == Why::Filtered);
        stack->setCurrentIndex(0);
    }

    m_statusLabel->setText(count > 0
                               ? tr("%n capture(s)%1", nullptr, count)
                                     .arg(!m_model->search().isEmpty()
                                              ? tr(" matching \u201c%1\u201d").arg(m_model->search())
                                              : filtered ? tr(" (filtered)") : QString())
                               : QString());
    scheduleGuideRefresh();
}

void MainWindow::suggestNames(const QList<qint64> &captureIds)
{
    if (captureIds.isEmpty() || !ensureCanEdit())
        return;
    if (m_suggester && m_suggester->isRunning())
        return;
    const QString token = m_app.settings().inatApiToken();
    if (!InatTokenGetter::isUsable(token)) {
        Notice n;
        n.tone = QStringLiteral("muted");
        n.key = QStringLiteral("inat-token");
        n.timeoutMs = 0;
        n.text = token.isEmpty() ? tr("Suggest Names needs your iNaturalist token. Get one — it lasts a day.")
                                 : tr("Your iNaturalist token has expired. Get a fresh one, then Suggest Names again.");
        n.actions = {{tr("Get Token…"), [this] { InatTokenGetter::start(m_app); }}};
        m_app.notices().post(n);
        return;
    }
    m_app.inat().setAccessToken(token);
    if (!m_suggester) {
        m_suggester = new inat::RunSuggester(m_app.inat(), m_app.photoIdentifier(), m_app.database().connectionName(),
                                             this);
        connect(m_suggester, &inat::RunSuggester::progress, this, [this](int done, int total) {
            updateTaskProgress(tr("Asking iNaturalist about run %1 of %2…").arg(qMin(done + 1, total)).arg(total),
                               done, total);
        });
        connect(m_suggester, &inat::RunSuggester::finished, this, [this](const inat::RunSuggester::Result &r) {
            endTaskProgress();
            m_reviewPane->setSuggesting(false);
            m_reviewPane->reload();
            updateReviewTabText();
            QString text = r.photos > 0
                               ? tr("%n photo(s) have a suggested name and are now under To Confirm.", nullptr, r.photos)
                               : tr("No names were suggested.");
            if (r.noSuggestion > 0)
                text += QLatin1Char(' ') + tr("iNaturalist had no suggestion for %n run(s).", nullptr, r.noSuggestion);
            if (r.failed > 0)
                text += QLatin1Char(' ') + tr("%n run(s) couldn't be identified: %1", nullptr, r.failed).arg(r.error);
            if (r.status == 401) {
                Notice n;
                n.tone = QStringLiteral("warn");
                n.key = QStringLiteral("inat-token");
                n.text = text + QLatin1Char(' ')
                         + tr("iNaturalist didn't accept the token — it has probably expired. Get a fresh one, "
                              "then Suggest Names again for the rest.");
                n.actions = {{tr("Get Token…"), [this] { InatTokenGetter::start(m_app); }}};
                m_app.notices().post(n);
                return;
            }
            if (r.status == 403 || r.status == 429)
                text += QLatin1Char(' ') + tr("iNaturalist refused or is busy (it may be limiting requests); "
                                              "try the rest later.");
            else if (r.cancelled)
                text += QLatin1Char(' ') + tr("Stopped.");
            statusBar()->showMessage(text, 15000);
        });
    }
    m_reviewPane->setSuggesting(true);
    beginTaskProgress(tr("Suggest Names"), [this] { m_suggester->cancel(); });
    m_suggester->start(captureIds);
}

void MainWindow::addWatchedFolder()
{
    if (!ensureCanEdit())
        return;
    const QString dir = QFileDialog::getExistingDirectory(
        this, tr("Add Folder to Library"),
        QDir::homePath(), QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
    if (dir.isEmpty())
        return;
    // Its new photos get their species straight away, as Match Library
    // would give them, without re-matching the rest of the library.
    addFolderAndMatch(dir, {});
}

bool MainWindow::agreedOutsideServerFolder(const QString &clean)
{
    // A server catalogue's photos must be in its shared library folder, or
    // collaborators can't open them.
    if (m_app.settings().syncEnabled()) {
        const QString root = QDir::cleanPath(m_app.settings().libraryRoot());
        bool outside = false;
        sync::PathMapping(root).toServer(clean, &outside);
        if (outside) {
            Confirm c;
            c.title = tr("Add Folder to Library");
            c.text = tr("\u201c%1\u201d isn't inside this catalogue's photo library folder (%2), so your "
                        "collaborators won't be able to open its photos. Add it anyway?")
                         .arg(QDir::toNativeSeparators(clean), QDir::toNativeSeparators(root));
            c.accept = tr("Add Anyway");
            c.risky = true;
            if (!ConfirmDialog::ask(this, c))
                return false;
        }
    }
    return true;
}

void MainWindow::addFolderToLibrary(const QString &dir, std::function<void()> afterScan)
{
    if (!ensureCanEdit())
        return;
    QStringList roots = m_app.settings().watchedRoots();
    const QString clean = QDir::cleanPath(dir);
    // Already inside a library folder: a rescan picks its photos up, filed
    // in their place in the folder tree (scanning it alone wouldn't).
    if (InatDownloadDialog::isInLibrary(clean, roots)) {
        requestScan(std::move(afterScan));
        return;
    }

    if (!agreedOutsideServerFolder(clean))
        return;
    roots.append(clean);
    m_app.settings().setWatchedRoots(roots);
    updateActionAvailability();
    m_app.libraryWatcher().setRoots(roots);
    updateEmptyState();

    // Only this folder needs scanning -- CatalogueWriter::sync() never
    // deletes or prunes anything outside the roots it's given, so this
    // can't affect captures already catalogued under the other watched
    // roots. Scanning the whole library here (the way startScan()/"Rescan
    // Library" does) would make adding one small folder wait on a full
    // re-walk of everything else for no benefit.
    if (m_app.scanService().isRunning()) {
        // The one running may not include it: rescan once it's done.
        requestScan(std::move(afterScan));
        return;
    }
    if (afterScan)
        connect(&m_app.scanService(), &scan::ScanService::finished, this,
                [afterScan](const scan::ScanSummary &) { afterScan(); }, Qt::SingleShotConnection);
    m_app.scanService().start({clean});
    beginScanProgress(tr("Adding \"%1\" to the Library").arg(QFileInfo(clean).fileName()));
}

void MainWindow::addFolderAndMatch(const QString &dir, std::function<void()> done)
{
    if (!done)
        done = [] {};
    const QString folder = QDir::cleanPath(dir);
    addFolderToLibrary(folder, [this, folder, done = std::move(done)] {
        // Its photos that have never been matched: new ones, usually. Any
        // decision already made on the others stays as it is.
        QList<qint64> ids;
        if (m_lastScanCompleted) {
            const QString under = folder.endsWith(QLatin1Char('/')) ? folder : folder + QLatin1Char('/');
            QSqlQuery q(QSqlDatabase::database(m_app.database().connectionName(), false));
            q.prepare(QStringLiteral(
                "SELECT c.id FROM capture c JOIN folder f ON f.id = c.folder_id "
                "WHERE (f.path = ? OR substr(f.path, 1, ?) = ?) "
                "  AND NOT EXISTS (SELECT 1 FROM capture_match m WHERE m.capture_id = c.id)"));
            q.addBindValue(folder);
            q.addBindValue(int(under.size()));
            q.addBindValue(under);
            if (q.exec())
                while (q.next())
                    ids << q.value(0).toLongLong();
        }
        if (ids.isEmpty() || m_app.matchService().isRunning()) {
            if (!ids.isEmpty())
                statusBar()->showMessage(tr("Match Library is already running — run it again afterwards to "
                                            "give the new photos their species."),
                                         10000);
            done();
            return;
        }
        connect(&m_app.matchService(), &match::MatchService::finished, this,
                [done](const match::MatchEngine::Stats &) { done(); }, Qt::SingleShotConnection);
        beginMatchProgress(tr("Matching \"%1\"").arg(QFileInfo(folder).fileName()));
        updateTaskProgress(tr("Matching the new photos…"), 0, 0);
        m_groupMatchName.clear();
        m_matchingDownload = false;
        m_app.matchService().startForCaptures(ids);
    });
}

void MainWindow::manageLibraryFolders()
{
    if (!ensureCanEdit())
        return;

    LibraryFoldersDialog dialog(m_app, this);
    // A scan running (or started from here) is shown on its folders, and
    // nothing that changes the library is offered until it's done.
    scan::ScanService &scanner = m_app.scanService();
    if (scanner.isRunning())
        dialog.setScanning(scanner.roots());
    connect(&scanner, &scan::ScanService::started, &dialog, [&dialog, &scanner] { dialog.setScanning(scanner.roots()); });
    connect(&scanner, &scan::ScanService::finished, &dialog, [&dialog] { dialog.setScanning({}); });
    connect(&dialog, &LibraryFoldersDialog::addFolderRequested, this, [this, &dialog] {
        addWatchedFolder();
        dialog.reload();
    });
    connect(&dialog, &LibraryFoldersDialog::rescanRequested, this, [this](const QString &root) {
        if (m_app.scanService().isRunning())
            return;
        m_app.scanService().start({root});
        beginScanProgress(tr("Rescanning %1").arg(QDir::toNativeSeparators(root)));
    });
    // Sorted: everything there is catalogued and matched again, once the
    // dialog is closed.
    QStringList sorted;
    connect(&dialog, &LibraryFoldersDialog::folderSorted, this, [&sorted](const QString &folder) { sorted << folder; });
    connect(&dialog, &LibraryFoldersDialog::librariesChanged, this, [this] {
        m_app.libraryWatcher().refresh();
        m_model->reload();
        m_taxonModel->reload();
        m_bestShotModel->reload();
        m_reviewPane->reload();
        updateEmptyState();
        refreshCoverage();
        updateReviewTabText();
        updateBestShotsTabText();
        statusBar()->showMessage(tr("Library folders updated."), 6000);
    });
    dialog.exec();
    for (const QString &folder : std::as_const(sorted))
        addFolderAndMatch(folder, {});
}

void MainWindow::startScan()
{
    if (!ensureCanEdit())
        return;
    const QStringList roots = m_app.settings().watchedRoots();
    if (roots.isEmpty()) {
        notReady(tr("Rescan Library needs a folder: add one with Library \u2192 Add Folder to Library\u2026"));
        return;
    }
    if (m_app.scanService().isRunning())
        return;

    m_app.scanService().start(roots);
    beginScanProgress(tr("Rescanning the Library"));
}

void MainWindow::beginScanProgress(const QString &title)
{
    // In the status bar, never a window: a scan often starts by itself (the
    // folder watcher), and a window would come to the front over whatever
    // you're doing, here or in another program.
    m_scanProgressActive = true;
    m_scanTask->start(title + QStringLiteral(" — ") + tr("looking for photos…"));
    m_scanTitle = title;
}

void MainWindow::stopScanForFileChange()
{
    scan::ScanService &scanner = m_app.scanService();
    if (!scanner.isRunning())
        return;
    m_rescanQueued = false;   // not mid-change: one runs afterwards
    QEventLoop loop;
    connect(&scanner, &scan::ScanService::finished, &loop, &QEventLoop::quit);
    scanner.cancel();
    m_scanTask->setStopping();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    loop.exec(QEventLoop::ExcludeUserInputEvents);   // a moment: it stops after the photo it's on
    QApplication::restoreOverrideCursor();
    // Once the change is made (it's synchronous, so after it): the library again.
    QTimer::singleShot(0, this, [this] { requestScan(); });
}

void MainWindow::catalogueOrganisedFolder(const QString &folder)
{
    // Inside the library: catalogue the new folders and match their
    // photos (their names give the species), so they show in the tree.
    if (!m_app.catalogueEditable())
        return;   // a read-only shared copy: nothing to catalogue into
    const QString clean = QDir::cleanPath(folder);
    for (const QString &root : m_app.settings().watchedRoots()) {
        const QString r = QDir::cleanPath(root);
        if (clean == r || clean.startsWith(r + QLatin1Char('/'))) {
            addFolderAndMatch(clean, {});
            break;
        }
    }
}

void MainWindow::showImportReady(const organise::CardImporter::Result &result, bool opened)
{
    m_importTask->finish();
    m_importFailures = result.failures;
    QString text = result.cancelled ? tr("Import stopped: %n file(s) copied", nullptr, result.copied)
                                    : tr("Imported %n file(s) from the card", nullptr, result.copied);
    if (!result.failures.isEmpty())
        text += QStringLiteral(", ") + tr("%n couldn't be", nullptr, int(result.failures.size()));
    const bool anything = !result.folders.isEmpty() || !result.failures.isEmpty();
    m_importReady->setText(text + (anything ? QStringLiteral(" — ") + tr("Review in Organise") : QString()));
    m_importReady->setToolTip(
        opened ? tr("Opened in Organise: %1").arg(QDir::toNativeSeparators(result.folders.first()))
        : result.folders.isEmpty()
            ? QString()
            : tr("In %n day folder(s), beside each other in %1. Organise has another folder open, so they're "
                 "waiting for you: open them from there.",
                 nullptr, int(result.folders.size()))
                  .arg(QDir::toNativeSeparators(QFileInfo(result.folders.first()).absolutePath())));
    m_importReady->show();
    // Only the taskbar entry is highlighted when PhotoLife isn't in front:
    // nothing comes forward.
    if (QGuiApplication::applicationState() != Qt::ApplicationActive)
        QApplication::alert(this);
}

void MainWindow::requestScan(std::function<void()> afterScan)
{
    if (!m_app.catalogueEditable())
        return;   // e.g. the folder watcher, on a read-only shared copy
    if (m_app.settings().watchedRoots().isEmpty())
        return;   // nothing to scan, and nothing to say about it: it wasn't asked for
    if (afterScan)
        m_afterQueuedScan.append(std::move(afterScan));
    if (m_app.scanService().isRunning()) {
        m_rescanQueued = true;   // picked up by onScanFinished()
        return;
    }
    runQueuedScan();
}

void MainWindow::runQueuedScan()
{
    const QList<std::function<void()>> callbacks = std::exchange(m_afterQueuedScan, {});
    if (!callbacks.isEmpty()) {
        connect(&m_app.scanService(), &scan::ScanService::finished, this,
                [callbacks](const scan::ScanSummary &) {
                    for (const auto &callback : callbacks)
                        callback();
                },
                Qt::SingleShotConnection);
    }
    startScan();
}

void MainWindow::setScanUiRunning(bool running)
{
    m_addFolderAction->setEnabled(!running);
    m_manageFoldersAction->setEnabled(!running);
    m_gate.setBusy(m_scanAction, running);
    m_cancelAction->setEnabled(running);
    updateEmptyState();   // the empty card: "Scanning..." or not
    updateActionAvailability();
}

void MainWindow::updateActionAvailability()
{
    ActionConditions now;
    now.treeChosen = currentProjectId() > 0;
    now.scanRunning = m_app.scanService().isRunning();
    const bool hasFolder = !m_app.settings().watchedRoots().isEmpty();
    now.hasLibrary = hasFolder || (m_model && m_model->captureCount() > 0);

    const QString noTree = whyNot(Needs::Tree, now);
    for (QAction *a : {m_deleteTreeAction, m_refreshTreeAction, m_addTaxonAction, m_fetchInfraAction,
                       m_importChecklistAction, m_fetchRefPhotosAction, m_exportTreePhotosAction,
                       m_importLightroomAction, m_exportTreeAction, m_contactSheetAction})
        m_gate.require(a, noTree);
    const QString scanning = whyNot(Needs::NoScan, now);
    m_gate.require(m_fixRawAction, scanning);
    m_gate.require(m_removeMissingAction, scanning);
    m_gate.require(m_matchAction, whyNot(Needs::Library, now));
    ActionConditions folders = now;
    folders.hasLibrary = hasFolder;   // a rescan needs a folder to look in
    m_gate.require(m_scanAction, whyNot(Needs::Library, folders));
}

void MainWindow::notReady(const QString &text)
{
    m_app.notices().muted(text, QStringLiteral("not-ready"));
}

void MainWindow::onScanProgress(const scan::ScanProgress &progress)
{
    if (m_inatPipelineActive && !m_inatPipelineCancelled)
        updateTaskProgress(tr("Adding the downloaded photos to your library — scanning "
                              "(%1 photos checked)…")
                               .arg(progress.filesSeen),
                           0, 0);
    if (m_matchProgressActive && !m_matchCancelled)
        updateTaskProgress(tr("Checking the library for changes — %1 photos checked…")
                               .arg(progress.filesSeen),
                           0, 0);
    // Finding files first, then writing them into the catalogue. The
    // counts are running totals for the whole scan (every root), not the
    // folder it's passing through.
    if (m_scanProgressActive) {
        m_scanTask->setText(m_scanTitle + QStringLiteral(" — ")
                            + (progress.capturesSeen > 0
                                   ? tr("%L1 of %L2 photos catalogued").arg(progress.capturesSeen).arg(progress.filesSeen)
                                   : tr("%L1 folders, %L2 photos found").arg(progress.foldersSeen).arg(progress.filesSeen)));
        m_scanTask->setToolTip(QDir::toNativeSeparators(progress.currentDir));
    }
}

void MainWindow::onScanFinished(const scan::ScanSummary &summary)
{
    setScanUiRunning(false);
    if (std::exchange(m_scanProgressActive, false))
        m_scanTask->finish();
    scheduleChangesCount();
    m_lastScanCompleted = summary.ok() && !summary.cancelled;
    // A scan runs in the background while you browse: the grid is only
    // reloaded (losing its place) when it found something.
    const bool changed = summary.capturesAdded + summary.capturesUpdated + summary.renditionsAdded
                             + summary.renditionsUpdated + summary.filesHashed + summary.rejectsLeftOut
                         > 0;
    if (changed)
        m_model->reload();
    // A file added, renamed or moved (here or in a file manager): every grid
    // showing it, and what counts it, takes the new name -- not just All
    // Library Photos -- so a photo opens straight away from wherever it is.
    if (summary.capturesAdded + summary.renditionsAdded + summary.renditionsUpdated + summary.rejectsLeftOut > 0) {
        m_taxonModel->reload();
        m_bestShotModel->reload();
        if (m_untreedModel)
            m_untreedModel->reload();
        refreshCoverage();
    }
    m_reviewPane->reload();   // keeps its place, and looks for its files again
    updateReviewTabText();
    // Photos in Review renamed or moved since they were matched: again, by
    // their new names, unless a match that takes them is about to run.
    if (summary.ok() && !summary.cancelled && m_app.catalogueEditable()) {
        QTimer::singleShot(0, this, [this] {
            if (m_app.scanService().isRunning() || m_app.matchService().isRunning() || m_matchAfterScanPending
                || m_inatPipelineActive)
                return;
            if (const QList<qint64> renamed = renamedSinceMatched(); !renamed.isEmpty()) {
                m_groupMatchName.clear();
                m_matchingDownload = false;
                m_app.matchService().startForCaptures(renamed);
            }
        });
    }
    updateEmptyState();
    m_app.libraryWatcher().refresh();

    if (!summary.ok()) {
        statusBar()->showMessage(tr("Scan failed: %1").arg(summary.error), 10000);
    } else if (summary.cancelled) {
        statusBar()->showMessage(tr("Scan stopped."), 5000);
    } else {
        if (summary.rejectsLeftOut > 0)
            m_app.notices().muted(tr("Left %n reject(s) out of the library: they're in a Rejects folder or "
                                     "named \u201cREJECT - \u2026\u201d. Their files are untouched.",
                                     nullptr, summary.rejectsLeftOut));
        statusBar()->showMessage(
            tr("Scan complete — %1 new, %2 updated, %3 unchanged")
                .arg(summary.capturesAdded)
                .arg(summary.capturesUpdated + summary.renditionsUpdated)
                .arg(summary.renditionsUnchanged),
            8000);
    }

    if (m_rescanQueued) {
        m_rescanQueued = false;
        // Deferred: the scan service only reports itself idle once this
        // finished signal has been fully delivered.
        QTimer::singleShot(0, this, &MainWindow::runQueuedScan);
    }
    // After whatever runs next on this scan (Add Folder's match) has started.
    QTimer::singleShot(0, this, &MainWindow::updateUnmatchedHint);
}

void MainWindow::restoreLayout()
{
    const QByteArray geometry = m_app.settings().mainWindowGeometry();
    if (geometry.isEmpty()) {
        // First run: most of the screen, so the side panels -- the Getting
        // Started guide among them -- have room beside the photos.
        const QScreen *screen = QGuiApplication::primaryScreen();
        const QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 1280, 800);
        resize(std::max(1100, avail.width() * 9 / 10), std::max(760, avail.height() * 9 / 10));
    } else {
        restoreGeometry(geometry);
    }

    const QByteArray state = m_app.settings().mainWindowState();
    if (!state.isEmpty())
        restoreState(state);
    // The saved layout has the panel as it was at the last close; the view
    // starting now decides.
    applyTreePanelForView();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    // Exporting a plan: quitting loses it.
    if (m_targetsPage && m_targetsPage->isExporting() && !m_closeConfirmed) {
        Confirm c;
        c.title = tr("Export Plan");
        c.text = tr("The plan is still being exported.");
        c.detail = tr("Quit anyway? The checklist isn't saved yet. Or keep exporting, and press Stop to save it with "
                      "what's been found so far.");
        c.accept = tr("Quit Without Saving");
        c.cancel = tr("Keep Exporting");
        c.risky = true;
        if (!ConfirmDialog::ask(this, c)) {
            event->ignore();
            return;
        }
    }
    // Copying from a card: say so first.
    if (CardImportJob *job = m_organiseView->cardImportJob(); job->isRunning() && !m_closeConfirmed) {
        Confirm c;
        c.title = tr("Import from Card");
        c.text = tr("Photos are still being copied from the card (%L1 of %L2).").arg(job->done()).arg(job->total());
        c.detail = tr("Stop and quit? What's copied so far stays, and importing again carries on from there.");
        c.accept = tr("Stop and Quit");
        c.cancel = tr("Keep Importing");
        c.risky = true;
        if (!ConfirmDialog::ask(this, c)) {
            event->ignore();
            return;
        }
    }
    // Editing a shared catalogue: offer to send the changes and hand the
    // edit lock back before going.
    if (m_app.settings().syncEnabled() && m_app.settings().syncEditing() && !m_closeConfirmed) {
        if (m_closeAfterSync) {   // already finishing; wait for it
            event->ignore();
            return;
        }
        const int pending = m_app.syncService().pendingChanges(m_app.database().connectionName());
        Confirm c;
        c.title = tr("Finish Editing?");
        c.text = pending > 0 ? tr("You have %n change(s) not yet sent to the shared catalogue.", nullptr, pending)
                             : tr("You're still editing the shared catalogue, so nobody else can edit it.");
        c.detail = tr("Finish Editing sends your changes and lets others edit.");
        c.accept = tr("Finish Editing");
        c.extra = {tr("Keep Editing Later")};
        const int choice = ConfirmDialog::choose(this, c);
        if (choice == 0) {
            m_closeAfterSync = true;
            runSync(sync::SyncService::Op::FinishEditing, true);
            event->ignore();
            return;
        }
        if (choice != 1) {
            event->ignore();
            return;
        }
    }
    m_app.scanService().cancel();
    if (CardImportJob *job = m_organiseView->cardImportJob(); job->isRunning()) {
        job->stop();
        job->waitForFinished();   // lets go of the card; the file it was on is removed
    }
    m_app.settings().setMainWindowGeometry(saveGeometry());
    m_app.settings().setMainWindowState(saveState());
    QMainWindow::closeEvent(event);
}

void MainWindow::showHelp()
{
    showHelpAt({});
}

void MainWindow::showHelpAt(const QString &anchor)
{
    if (!m_helpWindow)
        m_helpWindow = new HelpWindow(this);
    m_helpWindow->showPage(anchor);
}

// --- Getting Started guide ----------------------------------------------------

void MainWindow::buildGuideDock()
{
    m_guide = new GettingStartedPanel(this);
    m_guideDock = new QDockWidget(tr("Getting Started"), this);
    m_guideDock->setObjectName(QStringLiteral("gettingStartedDock"));   // saved with the layout
    m_guideDock->setWidget(m_guide);
    m_guideDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    addDockWidget(Qt::RightDockWidgetArea, m_guideDock);
    m_guideDock->hide();
    // Opened and closed from the rail's foot too.
    m_guideDock->toggleViewAction()->setToolTip(tr("Show or hide the Getting Started guide"));
    m_navRail->addFootToggle(m_guideDock->toggleViewAction(), icons::Id::Guide, tr("Guide"));
    m_guide->setShowAtStartup(m_app.settings().guideShowAtStartup());

    m_guideRefresh = new QTimer(this);
    m_guideRefresh->setSingleShot(true);
    m_guideRefresh->setInterval(250);
    connect(m_guideRefresh, &QTimer::timeout, this, [this] {
        if (m_guideDock->isVisible())
            m_guide->setState(guideState());
    });
    connect(m_guideDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (!visible)
            return;
        scheduleGuideRefresh();
        // Wide enough for its pictures, once it's really on screen (a resize
        // asked for before then is lost).
        QTimer::singleShot(0, this, [this] {
            if (m_guideDock->isVisible() && !m_guideDock->isFloating() && m_guideDock->width() < 380)
                resizeDocks({m_guideDock}, {420}, Qt::Horizontal);
        });
    });
    connect(m_guide, &GettingStartedPanel::actionRequested, this, &MainWindow::onGuideAction);
    connect(m_guide, &GettingStartedPanel::helpRequested, this, &MainWindow::showHelpAt);
    connect(m_guide, &GettingStartedPanel::showAtStartupChanged, this,
            [this](bool on) {
                m_app.settings().setGuideShowAtStartup(on);
                if (m_settingsDialog)
                    m_settingsDialog->sync(m_advancedFeatures);
            });
    connect(m_guide, &GettingStartedPanel::hideRequested, m_guideDock, &QWidget::hide);
    connect(m_guide, &GettingStartedPanel::featureModeRequested, this, [this](bool on) { setFeatureMode(on, true); });
}

void MainWindow::showGuide()
{
    if (!m_guideDock)
        return;
    m_guideDock->show();
    m_guideDock->raise();
    m_guide->setState(guideState());
}

void MainWindow::scheduleGuideRefresh()
{
    if (m_guideRefresh)
        m_guideRefresh->start();
}

GuideState MainWindow::guideState()
{
    GuideState s;
    auto &settings = m_app.settings();
    s.folders = int(settings.watchedRoots().size());
    if (m_app.database().isOpen()) {
        QSqlQuery q(QSqlDatabase::database(m_app.database().connectionName(), false));
        auto count = [&q](const char *sql) {
            return q.exec(QLatin1String(sql)) && q.next() ? q.value(0).toInt() : 0;
        };
        s.photos = count("SELECT COUNT(*) FROM capture");
        s.matched = count("SELECT COUNT(DISTINCT capture_id) FROM capture_match WHERE taxon_id IS NOT NULL");
        s.inatPhotos = count("SELECT COUNT(*) FROM capture WHERE inat_observation_id IS NOT NULL");
        if (q.exec(QStringLiteral("SELECT name FROM project ORDER BY name"))) {
            while (q.next())
                s.treeNames << q.value(0).toString();
        }
    }
    s.trees = int(s.treeNames.size());
    s.toReview = m_reviewPane ? m_reviewPane->queueCount() : 0;
    s.exploredCoverage = settings.guideExploredCoverage();
    s.inatUser = settings.inatUsername();
    s.organised = settings.guideOrganised();
    s.server = settings.syncEnabled();
    s.editable = m_app.catalogueEditable();
    return s;
}

// A guide button: the same thing as the menu item it stands for.
void MainWindow::onGuideAction(int step, int which)
{
    using G = GettingStartedPanel;
    switch (step) {
    case G::Library:
        addWatchedFolder();
        break;
    case G::Tree:
        if (which == 1)
            importReferenceTree();
        else
            newReferenceTree();
        break;
    case G::Match:
        startMatch();
        break;
    case G::Review:
        m_viewReviewAction->setChecked(true);
        break;
    case G::Explore:
        m_viewTreeAction->setChecked(true);
        m_app.settings().setGuideExploredCoverage(true);
        if (m_projectCombo->count() > 0 && m_projectCombo->currentIndex() < 0)
            m_projectCombo->setCurrentIndex(0);
        statusBar()->showMessage(tr("Pick a tree in the Reference Trees panel on the left, then a taxon in "
                                    "it, to see your photos and what's still to find."),
                                 10000);
        break;
    case G::Inat:
        m_viewInatAction->setChecked(true);
        m_inatView->showDownloadPage();
        if (m_app.settings().inatUsername().isEmpty())
            m_inatView->accountBar()->focusUsername();
        break;
    case G::Organise:
        m_viewOrganiseAction->setChecked(true);
        m_organiseView->chooseFolder();
        break;
    default:
        break;
    }
    scheduleGuideRefresh();
}

void MainWindow::showAbout()
{
    AboutDialog dialog(this);
    dialog.exec();
}

void MainWindow::showStorageUsage()
{
    showSettings(int(SettingsDialog::Page::Catalogues));
    if (m_settingsDialog && m_cataloguesPage && m_cataloguesPage->storage()) {
        m_cataloguesPage->storage()->measure();
        m_settingsDialog->reveal(m_cataloguesPage->storage());
    }
}

void MainWindow::showCatalogueSettings()
{
    showSettings(int(SettingsDialog::Page::Catalogues));
}

void MainWindow::askForMissingServerPassword()
{
    Settings &settings = m_app.settings();
    Settings::CatalogueProfile profile = settings.activeProfile();
    if (!profile.server || !profile.pg.pgPassword.isEmpty())
        return;
    bool ok = false;
    const QString password = QInputDialog::getText(
        this, tr("Server Password"),
        tr("The password for \u201c%1\u201d isn't on this computer yet. Passwords are kept in the system "
           "keychain, so a configuration copied from another computer comes without them.\n\nPassword for %2 "
           "on %3:")
            .arg(profile.name, profile.pg.pgUser, profile.pg.pgHost),
        QLineEdit::Password, QString(), &ok);
    if (!ok || password.isEmpty())
        return;
    profile.pg.pgPassword = password;
    settings.saveServerProfile(profile);
    m_app.configureSync();
}

void MainWindow::showSecretsNotice()
{
    Settings &settings = m_app.settings();
    if (m_app.secretsMoved() > 0) {
        statusBar()->showMessage(tr("Your passwords and tokens are now kept in the system keychain. A copy of "
                                    "your settings as they were is kept as %1.")
                                     .arg(QDir::toNativeSeparators(m_app.secretsBackup())),
                                 15000);
        return;
    }
    // Built with the keychain, but it couldn't be reached: say so, once.
    SecretStore *store = m_app.secretStore();
    if (!store || settings.keychainNoteShown() || !settings.secretsInFile() || store->available())
        return;
    settings.setKeychainNoteShown(true);
    Notice n;
    n.tone = QStringLiteral("muted");
    n.timeoutMs = 0;   // said once: it stays until closed
    n.text = tr("PhotoLife couldn't reach the system keychain, so your passwords and tokens stay in its settings "
                "file, which only you can read. Once a keychain is available (GNOME Keyring or KWallet, "
                "unlocked), they're moved into it the next time PhotoLife starts.");
    m_app.notices().post(n);
}

void MainWindow::checkSecretsAtStart()
{
    Settings &settings = m_app.settings();
    if (m_app.secretsMoved() > 0)
        statusBar()->showMessage(tr("Your passwords and tokens are now kept in the system keychain. A copy of "
                                    "your settings as they were is kept as %1.")
                                     .arg(QDir::toNativeSeparators(m_app.secretsBackup())),
                                 15000);
    // No keychain to keep them in: they stay in the settings file -- said once.
    SecretStore *store = m_app.secretStore();
    if (store && !store->available() && settings.secretsInFile() && !settings.keychainNoteShown()) {
        settings.setKeychainNoteShown(true);
        Notice n;
        n.tone = QStringLiteral("muted");
        n.timeoutMs = 0;   // said once: it stays until closed
        n.text = tr("PhotoLife couldn't reach the system keychain, so your passwords and tokens stay in its "
                    "settings file, which only you can read. They'll move to the keychain by themselves once "
                    "it's available.");
        m_app.notices().post(n);
    }
    // A server catalogue whose password isn't on this computer (a settings
    // file copied from another): ask for it now, before anything connects.
    if (settings.syncEnabled() && settings.activeProfile().pg.pgPassword.isEmpty()) {
        Confirm c;
        c.title = tr("Server Password");
        c.text = tr("The password for the shared catalogue \u201c%1\u201d isn't on this computer yet. Enter it "
                    "to connect.")
                     .arg(settings.activeProfile().name);
        c.detail = tr("Passwords are kept in each computer's own keychain.");
        c.accept = tr("Enter Password…");
        c.cancel = tr("Not Now");
        if (ConfirmDialog::ask(this, c))
            editServerSettings();
    }
}

void MainWindow::editServerSettings()
{
    auto &settings = m_app.settings();
    if (!settings.syncEnabled())
        return;
    const Settings::CatalogueProfile before = settings.activeProfile();
    CatalogueSettingsDialog dialog(before, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const Settings::CatalogueProfile after = dialog.profile();
    if (settings.syncEditing()
        && (after.pg.pgHost != before.pg.pgHost || after.pg.pgDbName != before.pg.pgDbName)) {
        m_app.notices().warn(tr("Finish Editing before pointing this catalogue at another server."));
        return;
    }
    settings.saveServerProfile(after);
    applyServerSettings(before);
}

// After the open server catalogue's settings were saved -- from Server
// Settings or Manage Catalogues: use them now, and offer the first photo sync.
void MainWindow::applyServerSettings(const Settings::CatalogueProfile &before)
{
    auto &settings = m_app.settings();
    const Settings::CatalogueProfile after = settings.activeProfile();
    m_app.configureSync();
    const bool photoStoreChanged =
        after.syncsPhotos()
        && (!before.syncsPhotos() || after.photoStore != before.photoStore
            || after.s3.endpoint != before.s3.endpoint || after.s3.bucket != before.s3.bucket
            || after.s3.prefix != before.s3.prefix || after.libraryRoot != before.libraryRoot
            || after.drive.folderId != before.drive.folderId
            || after.drive.refreshToken != before.drive.refreshToken);
    if (photoStoreChanged) {
        m_serverView.photosPlan.reset();
        m_serverView.photosError.clear();
    }
    updatePhotoStatus();
    const CatalogueDescriptor server = settings.syncServerDescriptor();
    m_serverView.server = tr("%1 on %2").arg(server.pgDbName, server.pgHost);
    m_serverView.me = m_app.syncService().config().identity;
    updateSyncStatus();
    updateCatalogueTile();
    statusBar()->showMessage(tr("Server settings saved."), 6000);
    // A new photo storage: the first sync starts (with progress and Stop) -- no question first.
    if (photoStoreChanged) {
        m_app.notices().muted(tr("Syncing the photos with the new photo storage. The first sync checks every photo "
                                 "in the library folder, so a big library takes a while; photos already in both "
                                 "places aren't sent again."),
                              QStringLiteral("photo-sync"));
        runPhotoSync(libsync::PhotoSyncService::Mode::Both, true);
    }
}

void MainWindow::buildNavRail()
{
    m_navRail = new NavRail(this);
    addToolBar(Qt::LeftToolBarArea, m_navRail);
    m_navRail->addView(m_viewTreeAction, icons::Id::Tree, tr("Tree"));
    m_navRail->addView(m_viewLibraryAction, icons::Id::Library, tr("Library"));
    m_navRail->addView(m_viewReviewAction, icons::Id::Review, tr("Review"));
    m_navRail->addView(m_viewInatAction, icons::Id::Inat, tr("iNat"));
    m_navRail->addView(m_viewPlanAction, icons::Id::Plan, tr("Plan"));
    m_navRail->addView(m_viewStatsAction, icons::Id::Stats, tr("Stats"));
    m_navRail->addView(m_viewOrganiseAction, icons::Id::Organise, tr("Organise"));
    m_navRail->setCatalogueVisible(false);   // until buildCatalogueTile() and setFeatureMode()
}

void MainWindow::buildCatalogueTile()
{
    CatalogueTile *tile = m_navRail->catalogueTile();
    auto *menu = new QMenu(tile);
    connect(menu, &QMenu::aboutToShow, this, [this, menu] {
        menu->clear();
        const QString active = m_app.settings().activeProfile().id;
        for (const Settings::CatalogueProfile &p : m_app.settings().profiles()) {
            QAction *a = menu->addAction(p.server ? tr("Server: %1").arg(p.name) : p.name);
            a->setCheckable(true);
            a->setChecked(p.id == active);
            connect(a, &QAction::triggered, this, [this, id = p.id] { switchToCatalogue(id); });
        }
        menu->addSeparator();
        menu->addAction(tr("Manage Catalogues…"), this, &MainWindow::showCatalogueSettings);
        if (m_serverBar)
            menu->addAction(tr("Server Status…"), this, &MainWindow::showServerStatus);
    });
    tile->setMenu(menu);

    if (!m_app.settings().syncEnabled())
        setWindowTitle(tr("%1 — Local catalogue").arg(QString::fromLatin1(kDisplayName)));
    updateCatalogueTile();
}

void MainWindow::updateCatalogueTile()
{
    if (!m_navRail)
        return;
    const ThemeColors &t = currentThemeColors();
    const Settings::CatalogueProfile p = m_app.settings().activeProfile();
    QColor dot = t.secondaryAccent;
    QString tooltip;
    if (p.server) {
        dot = m_serverBar ? ServerBar::modeColor(m_serverView) : t.mutedText;
        tooltip = tr("Server catalogue: %1").arg(p.name);
        if (m_serverBar)
            tooltip += QLatin1Char('\n') + ServerBar::modeText(m_serverView);
    } else {
        tooltip = tr("LOCAL CATALOGUE — your own catalogue on this computer, not shared, never synced.");
    }
    if (m_pgConnected) {
        dot = *m_pgConnected ? t.positive : t.danger;
        tooltip += QLatin1Char('\n') + (*m_pgConnected ? tr("Postgres connected to %1").arg(m_pgTarget)
                                                       : tr("Postgres: lost connection to %1").arg(m_pgTarget));
    }
    tooltip += QLatin1Char('\n') + tr("Click to switch catalogue.");
    m_navRail->catalogueTile()->setCatalogue(p.server, p.server ? p.name : tr("Local"), dot, tooltip);
}

void MainWindow::switchToCatalogue(const QString &id)
{
    auto &settings = m_app.settings();
    if (id == settings.activeProfile().id || !settings.profile(id))
        return;
    // Leaving a server catalogue you're editing: offer to finish first.
    if (settings.syncEnabled() && settings.syncEditing()) {
        const int pending = m_app.syncService().pendingChanges(m_app.database().connectionName());
        Confirm c;
        c.title = tr("Switch Catalogue");
        c.text = tr("You're editing \u201c%1\u201d.").arg(settings.activeProfile().name);
        c.detail = (
            (pending > 0 ? tr("%n change(s) haven't been sent yet. ", nullptr, pending) : QString())
            + tr("Finish Editing sends them and lets others edit; or switch now and carry on "
                 "editing when you come back (others stay read-only meanwhile)."));
        c.accept = tr("Finish Editing, Then Switch");
        c.extra = {tr("Switch, Keep Editing Later")};
        const int choice = ConfirmDialog::choose(this, c);
        if (choice == 0) {
            m_switchAfterSync = id;
            runSync(sync::SyncService::Op::FinishEditing, true);
            return;
        }
        if (choice != 1)
            return;
    }
    settings.setActiveProfile(id);
    relaunch();
}

// --- shared catalogue (sync mode) ------------------------------------------

namespace {

// A progress step with what to expect while waiting on it.
QString withWaitNote(const QString &phase, const QString &note)
{
    return note.isEmpty() ? phase : phase + QStringLiteral("\n\n") + note;
}

QString catalogueSyncNote()
{
    return QObject::tr("This usually takes 10–40 seconds: each step is a round trip to the "
                       "shared catalogue's server.");
}

QString photoSyncNote(const QString &phase)
{
    if (phase == QLatin1String("Checking photos on this computer"))
        return QObject::tr("Looking for new or changed photos. A few seconds, or longer when "
                           "many photos are new, since each new photo is read once.");
    if (phase == QLatin1String("Checking photos online"))
        return QObject::tr("Asking the photo storage what it has. This usually takes under a "
                           "minute.");
    if (phase == QLatin1String("Creating folders online"))
        return QObject::tr("Each new folder is made online once, before its photos go up: about "
                           "a second each.");
    if (phase == QLatin1String("Uploading photos") || phase == QLatin1String("Downloading photos")
        || phase == QLatin1String("Uploading thumbnails")
        || phase == QLatin1String("Downloading thumbnails"))
        return QObject::tr("Several go at once: roughly 100–200 small photos a minute. The bar "
                           "shows how far it has got.");
    return {};
}

using Op = sync::SyncService::Op;

QString describeLockTime(const QString &iso)
{
    QDateTime t = QDateTime::fromString(iso, Qt::ISODateWithMs);
    if (!t.isValid())
        t = QDateTime::fromString(iso, Qt::ISODate);
    return t.isValid() ? describeTime(t) : QString();
}

QString syncOpTitle(Op op)
{
    switch (op) {
    case Op::Check:
        return QObject::tr("Checking the shared catalogue");
    case Op::Pull:
        return QObject::tr("Getting the latest catalogue");
    case Op::StartEditing:
        return QObject::tr("Starting to edit");
    case Op::BreakLock:
        return QObject::tr("Taking over editing");
    case Op::Push:
        return QObject::tr("Sending your changes");
    case Op::FinishEditing:
        return QObject::tr("Finishing editing");
    case Op::Publish:
    case Op::PublishFromFile:
        return QObject::tr("Publishing the catalogue");
    case Op::Changes:
        return QObject::tr("Counting your changes");
    case Op::TestConnection:
        return QObject::tr("Testing the connection");
    case Op::Discard:
    case Op::DiscardAndRelease:
        return QObject::tr("Discarding your changes");
    case Op::RestoreBackup:
        return QObject::tr("Restoring a backup");
    }
    return {};
}

// The activity log's name for an operation.
QString syncOpName(Op op)
{
    switch (op) {
    case Op::Check:
        return QObject::tr("Check server");
    case Op::Pull:
        return QObject::tr("Get latest");
    case Op::StartEditing:
        return QObject::tr("Start editing");
    case Op::BreakLock:
        return QObject::tr("Take over editing");
    case Op::Push:
        return QObject::tr("Sync");
    case Op::FinishEditing:
        return QObject::tr("Finish editing");
    case Op::Publish:
        return QObject::tr("Publish");
    case Op::PublishFromFile:
        return QObject::tr("Publish a copy of the Local catalogue");
    case Op::Changes:
        return QObject::tr("Count changes");
    case Op::TestConnection:
        return QObject::tr("Test connection");
    case Op::Discard:
        return QObject::tr("Discard changes");
    case Op::DiscardAndRelease:
        return QObject::tr("Discard changes and stop editing");
    case Op::RestoreBackup:
        return QObject::tr("Restore backup");
    }
    return {};
}

bool isLocalOp(Op op)
{
    return op == Op::Changes || op == Op::Discard || op == Op::RestoreBackup;
}

} // namespace

void MainWindow::buildServerMenu(QMenu *menu)
{
    menu->setToolTipsVisible(true);
    m_serverStatusAction = menu->addAction(tr("Server &Status…"), this, &MainWindow::showServerStatus);
    menu->addSeparator();
    m_startEditingAction = menu->addAction(tr("&Start Editing"), this, [this] { startEditing(); });
    m_syncNowAction = menu->addAction(tr("S&ync Now"), this, &MainWindow::syncNow);
    m_syncNowAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S));
    m_syncPhotosAction = menu->addAction(tr("Sync &Photos"), this, [this] {
        runPhotoSync(libsync::PhotoSyncService::Mode::Both, true);
    });
    m_syncPhotosAction->setToolTip(tr("Upload the photos added or changed on this computer, and "
                                      "download the ones collaborators have added"));
    m_syncPhotosAction->setVisible(false);
    m_stopPhotosAction = menu->addAction(tr("S&top Photo Sync"), this, &MainWindow::stopPhotoSync);
    m_stopPhotosAction->setToolTip(tr("Stop uploading or downloading photos; the next sync "
                                      "carries on where this one stopped"));
    m_stopPhotosAction->setVisible(false);
    m_photosHereAction = menu->addAction(tr("Photos on This &Computer…"), this,
                                         &MainWindow::choosePhotosOnComputer);
    m_photosHereAction->setToolTip(tr("Keep every photo on this computer, or only those of some "
                                      "reference trees"));
    m_photosHereAction->setVisible(false);
    m_removeDeletedAction = menu->addAction(tr("&Remove Deleted Photos Online…"), this,
                                            &MainWindow::reviewDeletedPhotos);
    m_removeDeletedAction->setToolTip(tr("Take the photos you've deleted from the library folder "
                                         "here out of the photo storage too"));
    m_removeDeletedAction->setVisible(false);
    m_finishEditingAction = menu->addAction(tr("&Finish Editing (Send && Release)"), this,
                                            &MainWindow::finishEditing);
    m_discardAction = menu->addAction(tr("&Discard My Changes…"), this, &MainWindow::discardChanges);
    menu->addSeparator();
    m_reviewChangesAction = menu->addAction(tr("&Review Changes…"), this, &MainWindow::showReviewChanges);
    menu->addAction(tr("Activity &Log…"), this, &MainWindow::showActivityLog);
    m_testConnectionAction = menu->addAction(tr("&Test Connection"), this, &MainWindow::testConnection);
    menu->addSeparator();
    m_breakLockAction = menu->addAction(tr("Take &Over Editing…"), this, &MainWindow::offerBreakLock);
    m_restoreBackupAction = menu->addAction(tr("Restore a &Backup…"), this, &MainWindow::restoreBackup);
    menu->addSeparator();
    menu->addAction(tr("Server Se&ttings…"), this, &MainWindow::editServerSettings);
    menu->addAction(tr("Switch to &Local Catalogue"), this, &MainWindow::switchToLocalCatalogue);
    menu->addAction(tr("&Manage Catalogues…"), this, &MainWindow::showCatalogueSettings);
}

void MainWindow::setupSync()
{
    const bool enabled = m_app.settings().syncEnabled();
    m_serverMenu->menuAction()->setVisible(enabled);
    if (!enabled)
        return;

    auto &service = m_app.syncService();
    const CatalogueDescriptor server = m_app.settings().syncServerDescriptor();
    m_serverView.me = service.config().identity;
    m_serverView.server = tr("%1 on %2").arg(server.pgDbName, server.pgHost);
    m_serverView.libraryRoot = m_app.settings().libraryRoot();
    {
        QSqlQuery q(QSqlDatabase::database(m_app.database().connectionName(), false));
        if (q.exec(QStringLiteral("SELECT version FROM catalogue_sync WHERE id = 1")) && q.next())
            m_serverView.localVersion = q.value(0).toLongLong();
    }

    // Its buttons sit at the right of the tool bar; its state shows on the
    // rail's catalogue tile, so its own badge is hidden.
    m_serverBar = new ServerBar(m_serverMenu, this);
    m_serverBar->setBadgeVisible(false);
    m_mainToolBar->insertWidget(m_searchAction, m_serverBar);
    connect(m_serverBar, &ServerBar::statusRequested, this, &MainWindow::showServerStatus);
    connect(m_serverBar, &ServerBar::startEditingRequested, this, [this] { startEditing(); });
    connect(m_serverBar, &ServerBar::getLatestRequested, this, [this] { runSync(Op::Check, true); });
    connect(m_serverBar, &ServerBar::syncRequested, this, &MainWindow::syncNow);
    connect(m_serverBar, &ServerBar::finishEditingRequested, this, &MainWindow::finishEditing);
    connect(m_serverBar, &ServerBar::reviewChangesRequested, this, &MainWindow::showReviewChanges);
    connect(m_serverBar, &ServerBar::takeOverRequested, this, &MainWindow::offerBreakLock);
    connect(m_serverBar, &ServerBar::retryRequested, this, [this] { runSync(Op::Check, true); });

    connect(&service, &sync::SyncService::progress, this,
            [this](const QString &phase, int done, int total) {
                m_serverView.runningPhase = phase;
                if (m_serverBar)
                    m_serverBar->setView(m_serverView);
                updateCatalogueTile();
                if (m_syncUserInitiated)
                    updateTaskProgress(withWaitNote(phase, catalogueSyncNote()), done, total);
            });
    connect(&service, &sync::SyncService::finished, this, &MainWindow::onSyncFinished);

    // Keep an eye on the server: who's editing, whether there's a newer
    // version, whether it's reachable.
    m_syncCheckTimer = new QTimer(this);
    connect(m_syncCheckTimer, &QTimer::timeout, this, [this] {
        if (!m_app.syncService().isRunning())
            runSync(Op::Check, false);
    });
    m_syncCheckTimer->start(m_app.settings().syncEditing() ? 2 * 60 * 1000 : 5 * 60 * 1000);
    // ...and recount your changes a moment after edits (local, quick).
    m_changesTimer = new QTimer(this);
    m_changesTimer->setSingleShot(true);
    m_changesTimer->setInterval(2000);
    connect(m_changesTimer, &QTimer::timeout, this, [this] {
        if (m_app.syncService().isRunning())
            m_changesTimer->start();   // try again shortly
        else
            runSync(Op::Changes, false);
    });
    // A server catalogue opened for the first time has an empty working copy:
    // offer to download (or start) it. Otherwise just look at the server.
    // First, a configuration copied from another computer arrives without its
    // password (that stayed in the other computer's keychain): ask for it.
    if (!QFile::exists(sync::SyncService::basePath(m_app.settings().databasePath())))
        QTimer::singleShot(0, this, [this] {
            askForMissingServerPassword();
            setUpSharedCatalogue();
        });
    else
        QTimer::singleShot(0, this, [this] {
            askForMissingServerPassword();
            runSync(Op::Check, false);
        });

    connect(m_reviewPane, &ReviewPane::editRequested, this, [this] { ensureCanEdit(); });
    setupPhotoSync();
    applyEditability();
}

void MainWindow::scheduleChangesCount()
{
    if (m_changesTimer && m_app.settings().syncEditing())
        m_changesTimer->start();
}

void MainWindow::runSync(Op op, bool userInitiated)
{
    if (m_app.syncService().isRunning()) {
        // A quick change count is under way: do this straight after it.
        if (userInitiated && m_runningOp == Op::Changes) {
            m_queuedOp = op;
            return;
        }
        if (userInitiated)
            statusBar()->showMessage(tr("The server is busy with another request — try again in "
                                        "a moment."),
                                     6000);
        return;
    }
    // Photos before the catalogue that refers to them: collaborators look for
    // them as soon as they get it.
    if ((op == Op::Push || op == Op::FinishEditing) && m_app.photoSync().config().enabled()
        && !std::exchange(m_photosUploadedForOp, false)) {
        m_opAfterPhotoUpload = op;
        m_opAfterPhotoUploadUser = userInitiated;
        if (!m_app.photoSync().isRunning())
            runPhotoSync(libsync::PhotoSyncService::Mode::Upload, userInitiated);
        else if (userInitiated)
            statusBar()->showMessage(tr("Waiting for the photo sync under way to finish…"), 6000);
        return;
    }
    m_runningOp = op;
    m_syncUserInitiated = userInitiated;
    if (userInitiated && op != Op::Changes) {
        beginTaskProgress(syncOpTitle(op), {});
        if (!isLocalOp(op))
            updateTaskProgress(withWaitNote(syncOpTitle(op), catalogueSyncNote()), 0, 0);
    }
    if (op != Op::Changes) {
        m_serverView.running = true;
        m_serverView.runningPhase = syncOpTitle(op);
    }
    m_app.syncService().run(op);
    updateSyncStatus();
}

void MainWindow::onSyncFinished(const sync::SyncService::Outcome &o)
{
    if (m_syncSetupRunning)
        return;
    const bool userInitiated = std::exchange(m_syncUserInitiated, false);
    if (userInitiated && o.op != Op::Changes)
        endTaskProgress();
    m_runningOp.reset();
    // Get Latest gets the latest photos too.
    if (o.op == Op::Check && userInitiated && o.ok)
        runPhotoSync(libsync::PhotoSyncService::Mode::Download, false);
    auto &settings = m_app.settings();
    const sync::SyncIdentity me = m_app.syncService().config().identity;
    ServerView &v = m_serverView;
    const ServerView before = v;

    v.running = false;
    v.runningPhase.clear();
    if (o.state)
        v.state = o.state;
    if (!isLocalOp(o.op) && (o.ok || o.localVersion > 0))
        v.localVersion = o.localVersion;
    if (o.changes)
        v.changes = o.changes;
    else if (o.ok && (o.op == Op::Push || o.op == Op::FinishEditing || o.op == Op::Publish))
        v.changes = sync::ChangeSummary{};   // all sent
    if (o.test)
        v.lastTest = o.test;
    if (!isLocalOp(o.op)) {
        if (o.ok || !o.unreachable) {
            v.offline = false;
            v.checked = v.checked || o.ok;
            v.lastContact = o.finishedAt;
        } else {
            v.offline = true;
            v.lastError = o.error;
        }
    }
    if (o.ok && (o.op == Op::Push || o.op == Op::FinishEditing || o.op == Op::Publish
                 || o.op == Op::Pull))
        v.lastSync = o.finishedAt;

    // The activity log: the operation, and anything that changed on its own.
    if (o.op != Op::Changes && (o.op != Op::Check || userInitiated || !o.ok))
        logActivity(o);
    sync::SyncActivityLog log(QDir(QFileInfo(settings.databasePath()).absolutePath())
                                  .filePath(QStringLiteral("sync-activity.log")));
    const QDateTime now = QDateTime::currentDateTime();
    if (before.offline != v.offline && !(o.op == Op::Check && !o.ok && !before.checked))
        log.append({now, v.offline ? tr("Connection lost") : tr("Connection restored"), !v.offline,
                    v.offline ? QString() : v.server, v.offline ? v.lastError : QString(), 0});
    const QString lockBefore = before.state ? before.state->lockedBy : QString();
    const QString lockNow = v.state ? v.state->lockedBy : QString();
    if (before.state && v.state && lockBefore != lockNow && !(v.state->heldBy(me)))
        log.append({now, tr("Edit lock"), true,
                    lockNow.isEmpty() ? tr("%1 finished editing").arg(lockBefore)
                                      : tr("%1 started editing").arg(lockNow),
                    {}, 0});
    if (before.state && v.state && v.state->version > before.state->version
        && v.state->pushedBy != me.user)
        log.append({now, tr("Newer version on server"), true,
                    tr("Version %1 by %2").arg(v.state->version).arg(v.state->pushedBy), {}, 0});

    if (!o.ok) {
        if (o.op == Op::FinishEditing && !m_switchAfterSync.isEmpty()) {
            m_switchAfterSync.clear();
            m_app.notices().error(tr("Your changes couldn't be sent, so you're still in this catalogue: %1")
                                      .arg(o.error));
            updateSyncStatus();
            return;
        }
        if (m_closeAfterSync) {
            m_closeAfterSync = false;
            Confirm c;
            c.title = tr("Finish Editing");
            c.text = tr("Your changes couldn't be sent: %1").arg(o.error);
            c.detail = tr("Close anyway? They stay on this computer, and you keep the edit lock.");
            c.accept = tr("Close Anyway");
            c.cancel = tr("Don't Close");
            if (ConfirmDialog::ask(this, c)) {
                m_closeConfirmed = true;
                close();
            }
        } else if ((o.op == Op::StartEditing || o.op == Op::BreakLock) && o.state
                   && o.state->isLocked() && !o.state->heldBy(me)) {
            offerBreakLock();
        } else if (userInitiated) {
            m_app.notices().error(tr("%1: %2").arg(syncOpTitle(o.op), o.error), QStringLiteral("sync"));
        } else if (o.op != Op::Changes) {
            qInfo().noquote() << "Shared catalogue check failed:" << o.error;
        }
        updateSyncStatus();
        if (m_queuedOp)
            runSync(*std::exchange(m_queuedOp, std::nullopt), true);
        return;
    }

    // Someone broke our lock: we're no longer editing.
    if (settings.syncEditing() && o.state && !o.state->heldBy(me) && o.op != Op::FinishEditing
        && o.op != Op::DiscardAndRelease) {
        settings.setSyncEditing(false);
        applyEditability();
        m_app.notices().warn(tr("%1 has taken over editing the shared catalogue, so this computer is read-only "
                                 "now. Changes you hadn't sent can't be sent any more; use Get Latest to update.")
                                  .arg(o.state->isLocked() ? o.state->lockedBy : tr("Someone")),
                             QStringLiteral("sync"));
    }

    switch (o.op) {
    case Op::Check:
        if (userInitiated) {
            if (!v.newerAvailable()) {
                statusBar()->showMessage(tr("Your catalogue is up to date."), 6000);
                break;
            }
            QString text = tr("A newer shared catalogue is available (version %1%2). Get it now? "
                              "PhotoLife restarts to open it; a backup of your current catalogue "
                              "is kept.")
                               .arg(o.state->version)
                               .arg(o.state->pushedBy.isEmpty()
                                        ? QString()
                                        : tr(", by %1").arg(o.state->pushedBy));
            if (v.pending() > 0)
                text += QStringLiteral("\n\n")
                        + tr("%n change(s) made on this computer while not editing will be "
                             "replaced.",
                             nullptr, v.pending());
            Confirm c;
            c.title = tr("Get Latest");
            c.text = text;
            c.accept = tr("Get Latest");
            c.risky = v.pending() > 0;   // it replaces changes made here
            if (ConfirmDialog::ask(this, c))
                runSync(Op::Pull, true);
        }
        break;
    case Op::Pull:
        QMessageBox::information(this, tr("Get Latest"),
                                 tr("Got the latest shared catalogue. PhotoLife will restart to "
                                    "open it."));
        relaunch();
        return;
    case Op::StartEditing:
    case Op::BreakLock:
        settings.setSyncEditing(true);
        if (m_syncCheckTimer)
            m_syncCheckTimer->setInterval(2 * 60 * 1000);
        if (o.pulled) {
            QMessageBox::information(this, tr("Start Editing"),
                                     tr("You're editing the shared catalogue. PhotoLife will "
                                        "restart to open its latest version first."));
            relaunch();
            return;
        }
        applyEditability();
        statusBar()->showMessage(tr("You're editing the shared catalogue — others see it "
                                    "read-only until you Finish Editing."),
                                 8000);
        break;
    case Op::Push:
    case Op::FinishEditing:
    case Op::Publish: {
        if (o.op == Op::FinishEditing) {
            settings.setSyncEditing(false);
            if (m_syncCheckTimer)
                m_syncCheckTimer->setInterval(5 * 60 * 1000);
            applyEditability();
        }
        QString message = o.sent > 0 ? tr("Sent %n change(s) to the shared catalogue.", nullptr, o.sent)
                                     : tr("No changes to send.");
        if (o.op == Op::FinishEditing)
            message += QLatin1Char(' ') + tr("Others can edit now.");
        statusBar()->showMessage(message, 8000);
        if (o.outsideRoot > 0)
            m_app.notices().warn(tr("%n photo location(s) are outside your photo library folder (%1), so "
                                     "collaborators won't be able to open those photos. Move them into the "
                                     "library, or change the library folder in Server Settings.",
                                     nullptr, o.outsideRoot)
                                      .arg(QDir::toNativeSeparators(settings.libraryRoot())));
        if (m_closeAfterSync) {
            m_closeAfterSync = false;
            m_closeConfirmed = true;
            close();
            return;
        }
        if (o.op == Op::FinishEditing && !m_switchAfterSync.isEmpty()) {
            settings.setActiveProfile(std::exchange(m_switchAfterSync, QString()));
            relaunch();
            return;
        }
        break;
    }
    case Op::Changes:
        if (m_serverWindow)
            m_serverWindow->setSummary(v.changes, settings.syncEditing());
        break;
    case Op::TestConnection: {
        const auto &t = *o.test;
        Notice n;
        n.key = QStringLiteral("test-connection");
        n.timeoutMs = 15000;
        n.text = tr("Connected to %1: connecting took %2 ms, a round trip %3 ms.")
                     .arg(v.server)
                     .arg(t.connectMs)
                     .arg(QString::number(t.roundTripMs, 'f', 0));
        n.detailsTitle = tr("Test Connection");
        n.details = {tr("Server: %1").arg(t.serverVersion.section(QLatin1Char(','), 0, 0)),
                     tr("Catalogue version %1, schema %2").arg(o.state->version).arg(o.state->schemaVersion),
                     tr("Edit lock: %1")
                         .arg(o.state->isLocked() ? tr("%1 on %2 since %3")
                                                        .arg(o.state->lockedBy, o.state->lockedMachine,
                                                             describeLockTime(o.state->lockedAt))
                                                  : tr("free"))};
        m_app.notices().post(n);
        break;
    }
    case Op::Discard:
    case Op::DiscardAndRelease:
        if (o.op == Op::DiscardAndRelease)
            settings.setSyncEditing(false);
        QMessageBox::information(this, tr("Discard My Changes"),
                                 tr("PhotoLife will restart with the catalogue as it was at your "
                                    "last sync. The discarded version is kept as a backup."));
        relaunch();
        return;
    case Op::PublishFromFile:
        settings.setSyncEditing(true);
        relaunch();
        return;
    case Op::RestoreBackup:
        QMessageBox::information(this, tr("Restore a Backup"),
                                 tr("PhotoLife will restart with the restored catalogue. The one "
                                    "it replaces is kept as a backup."));
        relaunch();
        return;
    }
    if (!isLocalOp(o.op) && o.op != Op::Check)
        scheduleChangesCount();
    updateSyncStatus();
    if (m_queuedOp)
        runSync(*std::exchange(m_queuedOp, std::nullopt), true);
}

void MainWindow::logActivity(const sync::SyncService::Outcome &o)
{
    QString detail;
    if (o.ok) {
        switch (o.op) {
        case Op::Push:
        case Op::FinishEditing:
            detail = o.sent > 0 ? tr("Sent %n change(s); server now at version %1", nullptr, o.sent)
                                      .arg(o.localVersion)
                                : tr("Nothing to send");
            if (o.op == Op::FinishEditing)
                detail += tr("; edit lock released");
            break;
        case Op::Publish:
        case Op::PublishFromFile:
            detail = tr("Published %L1 rows (version %2)").arg(o.sent).arg(o.localVersion);
            break;
        case Op::Pull:
            detail = tr("Got version %1").arg(o.state ? o.state->version : 0);
            break;
        case Op::StartEditing:
        case Op::BreakLock:
            detail = o.pulled ? tr("Editing; got version %1 first").arg(o.state ? o.state->version : 0)
                              : tr("Editing");
            break;
        case Op::TestConnection:
            detail = tr("Connect %1 ms, round trip %2 ms")
                         .arg(o.test->connectMs)
                         .arg(QString::number(o.test->roundTripMs, 'f', 0));
            break;
        case Op::Check:
            detail = o.state ? tr("Server at version %1").arg(o.state->version) : QString();
            break;
        case Op::Discard:
        case Op::DiscardAndRelease:
            detail = tr("Went back to the last synced copy");
            break;
        case Op::RestoreBackup:
            detail = tr("Restored a backup");
            break;
        case Op::Changes:
            break;
        }
    }
    sync::SyncActivityLog(QDir(QFileInfo(m_app.settings().databasePath()).absolutePath())
                              .filePath(QStringLiteral("sync-activity.log")))
        .append({o.finishedAt.isValid() ? o.finishedAt : QDateTime::currentDateTime(),
                 syncOpName(o.op), o.ok, detail, o.error, o.durationMs});
}

void MainWindow::setupPhotoSync()
{
    auto &photos = m_app.photoSync();
    m_photoStatusLabel = new QLabel(this);
    m_photoStatusLabel->setToolTip(tr("The photos PhotoLife keeps in sync with the photo storage "
                                      "(Server ▸ Sync Photos)"));
    statusBar()->addPermanentWidget(m_photoStatusLabel);
    connect(&photos, &libsync::PhotoSyncService::progress, this,
            [this](const QString &phase, int done, int total) {
                m_serverView.photosPhase =
                    total > 0 ? tr("%1 (%L2 of %L3)").arg(phase).arg(done).arg(total) : phase;
                if (m_photoTaskProgress)
                    updateTaskProgress(withWaitNote(phase, photoSyncNote(phase)), done, total);
                updatePhotoStatus();
            });
    connect(&photos, &libsync::PhotoSyncService::finished, this, &MainWindow::onPhotoSyncFinished);
    const QStringList onlineOnly = libsync::PhotoSyncService::onlineOnlyPaths(photos.config());
    CaptureDelegate::setOnlineOnly(QSet<QString>(onlineOnly.cbegin(), onlineOnly.cend()));
    updatePhotoStatus();

    // Fetch what collaborators have added since last time, in the background.
    if (photos.config().enabled())
        QTimer::singleShot(3000, this,
                           [this] { runPhotoSync(libsync::PhotoSyncService::Mode::Download, false); });
}

void MainWindow::runPhotoSync(libsync::PhotoSyncService::Mode mode, bool userInitiated)
{
    using Mode = libsync::PhotoSyncService::Mode;
    auto &photos = m_app.photoSync();
    if (!photos.config().enabled())
        return;
    if (photos.isRunning()) {
        if (userInitiated)
            statusBar()->showMessage(tr("The photos are already syncing."), 6000);
        return;
    }
    m_photoSyncUserInitiated = userInitiated;
    if ((mode == Mode::Upload && m_opAfterPhotoUpload && userInitiated) || mode == Mode::FreeUp) {
        m_photoTaskProgress = true;
        beginTaskProgress(mode == Mode::FreeUp ? tr("Freeing Up Space") : tr("Uploading Photos"), [this] {
            m_app.photoSync().cancel();
            showTaskCancelling(tr("Stopping after the current photo…"));
        });
    }
    m_serverView.photosRunning = true;
    m_serverView.photosStopped = false;
    m_serverView.photosPhase.clear();
    photos.run(mode);
    updatePhotoStatus();
}

void MainWindow::onPhotoSyncFinished(const libsync::PhotoSyncService::Outcome &o)
{
    using Mode = libsync::PhotoSyncService::Mode;
    const bool userInitiated = std::exchange(m_photoSyncUserInitiated, false);
    if (std::exchange(m_photoTaskProgress, false))
        endTaskProgress();
    ServerView &v = m_serverView;
    v.photosRunning = false;
    v.photosPhase.clear();
    v.photosError = o.ok ? QString() : o.error;
    v.photosFailed = 0;

    QString detail;
    QString error = o.error;
    bool changedHere = false;
    if (o.result) {
        const libsync::LibrarySyncResult &r = *o.result;
        // What's left: whatever this sync didn't try, and whatever failed.
        libsync::LibraryPlan rest = o.mode == Mode::RemoveOnline && v.photosPlan ? *v.photosPlan : r.plan;
        if (o.mode != Mode::Download)
            rest.toUpload.clear();
        if (o.mode != Mode::Upload) {
            rest.toDownload.clear();
            rest.conflicts.clear();
        }
        v.photosPlan = r.cancelled ? std::nullopt : std::optional(rest);
        v.photosStopped = r.cancelled;
        v.photosFailed = int(r.failures.size());
        if (!r.cancelled)
            v.photosLastSync = o.finishedAt;
        changedHere = r.downloaded + r.conflicts + r.trashed > 0;

        QStringList parts;
        if (r.uploaded > 0)
            parts << tr("uploaded %Ln", nullptr, r.uploaded);
        if (r.downloaded > 0)
            parts << tr("downloaded %Ln", nullptr, r.downloaded);
        if (r.conflicts > 0)
            parts << tr("%Ln changed in both places (both copies kept)", nullptr, r.conflicts);
        if (r.trashed > 0)
            parts << tr("%Ln deleted online (moved to %1)", nullptr, r.trashed)
                         .arg(QLatin1String(libsync::LibrarySync::kTrashDir));
        if (r.freed > 0)
            parts << tr("%Ln (%1) moved to %2 (still online)", nullptr, r.freed)
                         .arg(QLocale().formattedDataSize(r.bytesFreed),
                              QLatin1String(libsync::LibrarySync::kTrashDir));
        if (r.removedOnline > 0)
            parts << tr("%Ln deleted here removed online", nullptr, r.removedOnline);
        if (!r.plan.removedHere.isEmpty())
            parts << tr("%Ln deleted here (kept online)", nullptr, int(r.plan.removedHere.size()));
        detail = parts.isEmpty() ? tr("Photos up to date") : tr("Photos: %1").arg(parts.join(QStringLiteral(", ")));
        if (r.cancelled)
            detail += tr(" — stopped");
        if (!r.failures.isEmpty())
            error = tr("%Ln photo(s) couldn't be synced: %1", nullptr, int(r.failures.size()))
                        .arg(r.failures.mid(0, 5).join(QStringLiteral("; ")));
    } else if (o.plan) {
        v.photosPlan = o.plan;
    }

    if (o.ok) {
        CaptureDelegate::setOnlineOnly(QSet<QString>(o.onlineOnly.cbegin(), o.onlineOnly.cend()));
        for (QAbstractItemView *view : {static_cast<QAbstractItemView *>(m_grid),
                                        static_cast<QAbstractItemView *>(m_taxonGrid),
                                        static_cast<QAbstractItemView *>(m_bestShotGrid),
                                        static_cast<QAbstractItemView *>(m_untreedGrid)}) {
            if (view)
                view->viewport()->update();
        }
    }
    if (o.thumbnails && o.thumbnails->downloaded > 0)
        changedHere = true;   // thumbnails to show for photos only online

    if (o.mode != Mode::Check) {
        const QString action = o.mode == Mode::Upload     ? tr("Upload Photos")
                               : o.mode == Mode::Download ? tr("Download Photos")
                               : o.mode == Mode::FreeUp   ? tr("Free Up Space")
                               : o.mode == Mode::Fetch    ? tr("Download Photos (opened)")
                               : o.mode == Mode::RemoveOnline ? tr("Remove Photos Online")
                                                          : tr("Sync Photos");
        sync::SyncActivityLog(QDir(QFileInfo(m_app.settings().databasePath()).absolutePath())
                                  .filePath(QStringLiteral("sync-activity.log")))
            .append({o.finishedAt.isValid() ? o.finishedAt : QDateTime::currentDateTime(), action,
                     o.ok && v.photosFailed == 0, detail, error, o.durationMs});
    }

    if (changedHere) {
        m_model->reload();
        m_bestShotModel->reload();
        m_reviewPane->reload();
    }

    // A catalogue send waiting on its photos goes ahead once nothing else is
    // syncing them.
    auto resumeSend = [this] {
        if (m_opAfterPhotoUpload && !m_app.photoSync().isRunning())
            runPhotoSync(libsync::PhotoSyncService::Mode::Upload, m_opAfterPhotoUploadUser);
    };
    if (o.mode == Mode::Fetch) {
        if (o.result && !o.result->failures.isEmpty())
            m_app.notices().problems(tr("%n photo(s) couldn't be downloaded.", nullptr,
                                        int(o.result->failures.size())),
                                     tr("Download Photos"), o.result->failures);
        updatePhotoStatus();
        if (const auto then = std::exchange(m_afterFetch, {}))
            then();
        resumeSend();
        return;
    }
    if (o.mode == Mode::Check && std::exchange(m_removalReview, false)) {
        updatePhotoStatus();
        if (!o.ok || !o.plan) {
            m_app.notices().error(tr("Couldn't check the photo storage: %1").arg(o.error));
        } else if (offerOnlineRemoval(*o.plan, true)) {
            return;
        }
        resumeSend();
        return;
    }
    // After an upload: offer to take what was deleted here out online too.
    if ((o.mode == Mode::Upload || o.mode == Mode::Both) && userInitiated && o.ok && o.plan
        && !(o.result && o.result->cancelled)
        && m_app.photoSync().config().whenDeletedHere
               == QLatin1String(libsync::PhotoSyncService::kDeletedHereAsk)
        && offerOnlineRemoval(*o.plan, false)) {
        updatePhotoStatus();
        return;   // its finish carries on with the catalogue send, if one waits
    }
    if (o.mode == Mode::Check && std::exchange(m_selectionFollowUp, false)) {
        updatePhotoStatus();
        if (!o.ok || !o.plan) {
            m_app.notices().error(tr("Couldn't check the photo storage: %1").arg(o.error));
            resumeSend();
            return;
        }
        const libsync::LibraryPlan &plan = *o.plan;
        Confirm freeUp;
        freeUp.title = tr("Free Up Space");
        freeUp.text = tr("%Ln photo file(s) on this computer (%1) aren't in the reference trees you keep, and are "
                         "safely online. Move these copies out of the library, into %2 in the library folder?",
                         nullptr, int(plan.freeable.size()))
                          .arg(QLocale().formattedDataSize(plan.freeableBytes),
                               QLatin1String(libsync::LibrarySync::kTrashDir));
        freeUp.detail = tr("PhotoLife never deletes them: the space is freed once you empty that folder yourself. "
                           "They stay online, and download again if you open them or tick their trees.");
        freeUp.accept = tr("Move Them");
        freeUp.cancel = tr("Keep Them");
        if (!plan.freeable.isEmpty() && ConfirmDialog::ask(this, freeUp)) {
            m_downloadAfterFreeUp = !plan.toDownload.isEmpty();
            runPhotoSync(Mode::FreeUp, true);
            return;
        }
        if (!plan.toDownload.isEmpty())
            runPhotoSync(Mode::Download, true);
        resumeSend();
        return;
    }
    if (o.mode == Mode::FreeUp && std::exchange(m_downloadAfterFreeUp, false)) {
        statusBar()->showMessage(detail, 10000);
        runPhotoSync(Mode::Download, true);
        updatePhotoStatus();
        return;
    }

    if (m_opAfterPhotoUpload) {
        if (o.mode != Mode::Upload && o.mode != Mode::Both && o.mode != Mode::RemoveOnline) {
            // A background sync was under way: now the upload the send waits on.
            runPhotoSync(Mode::Upload, m_opAfterPhotoUploadUser);
            updatePhotoStatus();
            return;
        }
        const Op op = *std::exchange(m_opAfterPhotoUpload, std::nullopt);
        const bool user = m_opAfterPhotoUploadUser;
        bool proceed = true;
        if (o.result && o.result->cancelled) {
            proceed = false;
        } else if (o.mode == Mode::RemoveOnline) {
            if (!o.ok || v.photosFailed > 0)   // the photos are up: only the removal fell short
                m_app.notices().error(detail.isEmpty() ? error : detail + QLatin1Char(' ') + error, QStringLiteral("photo-sync"));
        } else if (!o.ok || v.photosFailed > 0) {
            Confirm c;
            c.title = syncOpTitle(op);
            c.text = tr("Some photos couldn't be uploaded, so collaborators can't get them yet. Send the "
                        "catalogue anyway?");
            c.detail = error + QLatin1Char(' ') + tr("PhotoLife tries the photos again at the next sync.");
            c.accept = tr("Send Anyway");
            proceed = ConfirmDialog::ask(this, c);
        }
        if (proceed) {
            m_photosUploadedForOp = true;
            runSync(op, user);
        } else {
            m_closeAfterSync = false;
            m_switchAfterSync.clear();
        }
    } else if (userInitiated) {
        if (!o.ok || v.photosFailed > 0)
            m_app.notices().error(detail.isEmpty() ? error : detail + QLatin1Char(' ') + error, QStringLiteral("photo-sync"));
        else
            statusBar()->showMessage(detail, 10000);
    }
    updatePhotoStatus();
}

void MainWindow::updatePhotoStatus()
{
    ServerView &v = m_serverView;
    const auto &config = m_app.photoSync().config();
    v.photosEnabled = config.enabled();
    v.photosOnlineOnly = int(CaptureDelegate::onlineOnly().size());
    v.photosKept = config.allTrees ? tr("every photo")
                                   : tr("the photos of %Ln reference tree(s)", nullptr,
                                        int(config.trees.size()));
    if (m_syncPhotosAction) {
        m_syncPhotosAction->setVisible(v.photosEnabled);
        m_syncPhotosAction->setEnabled(!v.photosRunning);
    }
    if (m_stopPhotosAction) {
        m_stopPhotosAction->setVisible(v.photosEnabled);
        m_stopPhotosAction->setEnabled(v.photosRunning);
    }
    if (m_photosHereAction) {
        m_photosHereAction->setVisible(v.photosEnabled);
        m_photosHereAction->setEnabled(!v.photosRunning);
    }
    if (m_removeDeletedAction) {
        m_removeDeletedAction->setVisible(v.photosEnabled);
        m_removeDeletedAction->setEnabled(!v.photosRunning);
    }
    if (m_photoStatusLabel) {
        m_photoStatusLabel->setText(ServerBar::photosText(v));
        m_photoStatusLabel->setVisible(v.photosEnabled);
    }
    if (m_serverWindow)
        m_serverWindow->setView(v);
}

void MainWindow::stopPhotoSync()
{
    if (!m_app.photoSync().isRunning())
        return;
    m_app.photoSync().cancel();
    m_serverView.photosPhase = tr("stopping after the current photo…");
    updatePhotoStatus();
}

// Server > Photos on This Computer: a group on Settings > Catalogues.
void MainWindow::choosePhotosOnComputer()
{
    if (!m_app.settings().activeProfile().syncsPhotos())
        return;
    showSettings(int(SettingsDialog::Page::Catalogues));
    if (m_settingsDialog && m_cataloguesPage)
        m_settingsDialog->reveal(m_cataloguesPage->photosHere());
}

void MainWindow::reviewDeletedPhotos()
{
    if (m_app.photoSync().isRunning()) {
        notReady(tr("Remove Deleted Photos Online waits for the photo sync under way to finish."));
        return;
    }
    m_removalReview = true;
    statusBar()->showMessage(tr("Checking the photo storage…"));
    runPhotoSync(libsync::PhotoSyncService::Mode::Check, true);
}

bool MainWindow::offerOnlineRemoval(const libsync::LibraryPlan &plan, bool review)
{
    QList<libsync::RemoteEntry> entries = plan.deletedHere;
    if (review)
        entries += plan.keptOnline;
    const QString title = tr("Remove Deleted Photos Online");
    if (entries.isEmpty()) {
        if (review)
            m_app.notices().ok(tr("None of the photos deleted from the library folder here are still in the "
                                    "photo storage."));
        return false;
    }
    QStringList rels;
    for (const libsync::RemoteEntry &e : std::as_const(entries))
        rels << e.relPath;
    std::sort(rels.begin(), rels.end());
    const auto &config = m_app.photoSync().config();
    const QString library = QDir::toNativeSeparators(config.libraryRoot);

    if (plan.deletionsLookSuspicious) {
        const QString text = tr("%Ln photo(s) synced to this computer are no longer in the library folder %1, "
                                "more than usually get deleted at once.",
                                nullptr, int(rels.size()))
                                 .arg(library);
        const QString detail = tr("If its drive isn't connected, or the folder was moved or renamed, put it back: "
                                  "nothing has been removed online.");
        if (!review) {
            Notice n;
            n.text = text + QLatin1Char(' ') + detail;
            n.tone = QStringLiteral("warn");
            n.detailsTitle = title;
            n.details = rels;
            n.key = QStringLiteral("online-removal");
            m_app.notices().post(n);
            return false;
        }
        Confirm c;
        c.title = title;
        c.text = text;
        c.detail = detail;
        c.items = rels;
        c.accept = tr("I Deleted Them \u2014 Remove Online");
        c.risky = true;
        if (!ConfirmDialog::ask(this, c))
            return false;
    } else {
        const bool drive = config.store == QLatin1String(Settings::kPhotoStoreDrive);
        Confirm c;
        c.title = title;
        c.text = tr("%Ln photo(s) you deleted from the library folder on this computer are still in the photo "
                    "storage. Remove them there too?",
                    nullptr, int(rels.size()));
        c.detail = (
            (drive ? tr("They go to Google Drive's bin, where they're kept for 30 days.")
                   : tr("They're moved under trash/ in the storage bucket."))
            + QLatin1Char(' ')
            + tr("Collaborators' copies move to %1 in their library folders at their next sync. "
                 "Nothing on this computer is touched.")
                  .arg(QLatin1String(libsync::LibrarySync::kTrashDir)));
        c.items = rels;
        c.accept = tr("Remove Online");
        c.risky = true;
        c.extra = {tr("Keep Online")};
        c.cancel = tr("Decide Later");
        c.byDefault = 1;
        const int choice = ConfirmDialog::choose(this, c);
        if (choice == 1) {
            if (m_app.photoSync().keepOnline(rels))
                statusBar()->showMessage(
                    tr("Kept %Ln deleted photo(s) online; Server ▸ Remove Deleted Photos Online "
                       "can still remove them.",
                       nullptr, int(rels.size())),
                    10000);
            return false;
        }
        if (choice != 0)
            return false;
    }

    m_photoSyncUserInitiated = true;
    m_photoTaskProgress = true;
    beginTaskProgress(tr("Removing Photos Online"), [this] {
        m_app.photoSync().cancel();
        showTaskCancelling(tr("Stopping after the current photo…"));
    });
    m_serverView.photosRunning = true;
    if (!m_app.photoSync().removeOnline(rels)) {
        m_photoTaskProgress = false;
        m_serverView.photosRunning = false;
        endTaskProgress();
        return false;
    }
    updatePhotoStatus();
    return true;
}

void MainWindow::fetchPhotos(const QStringList &paths, std::function<void()> then)
{
    auto &photos = m_app.photoSync();
    if (paths.isEmpty()) {
        if (then)
            then();
        return;
    }
    if (photos.isRunning()) {
        notReady(tr("Download Photos waits for the photo sync under way to finish."));
        return;
    }
    m_afterFetch = std::move(then);
    m_photoTaskProgress = true;
    beginTaskProgress(tr("Downloading Photos"), [this] {
        m_app.photoSync().cancel();
        showTaskCancelling(tr("Stopping after the current photo…"));
    });
    m_serverView.photosRunning = true;
    if (!photos.fetch(paths)) {
        m_photoTaskProgress = false;
        m_serverView.photosRunning = false;
        endTaskProgress();
        m_afterFetch = {};
    }
    updatePhotoStatus();
}

QStringList MainWindow::onlineOnlyRenditions(const QList<int> &captureIds) const
{
    QStringList out;
    if (captureIds.isEmpty() || CaptureDelegate::onlineOnly().isEmpty())
        return out;
    QStringList ids;
    for (const int id : captureIds)
        ids << QString::number(id);
    QSqlQuery q(QSqlDatabase::database(m_app.database().connectionName(), false));
    if (!q.exec(QStringLiteral("SELECT path FROM rendition WHERE capture_id IN (%1)")
                    .arg(ids.join(QLatin1Char(',')))))
        return out;
    while (q.next()) {
        const QString path = q.value(0).toString();
        if (CaptureDelegate::isOnlineOnly(path))
            out << path;
    }
    return out;
}

QStringList MainWindow::onlineOnlyRenditionsOfTree(int projectId) const
{
    QStringList out;
    if (CaptureDelegate::onlineOnly().isEmpty())
        return out;
    QSqlQuery q(QSqlDatabase::database(m_app.database().connectionName(), false));
    q.prepare(QStringLiteral(
        "SELECT r.path FROM rendition r WHERE r.capture_id IN ("
        " SELECT m.capture_id FROM capture_match m"
        " JOIN project_taxon pt ON pt.taxon_id = m.taxon_id"
        " WHERE pt.project_id = ? AND m.status IN ('auto', 'confirmed'))"));
    q.addBindValue(projectId);
    if (!q.exec())
        return out;
    while (q.next()) {
        const QString path = q.value(0).toString();
        if (CaptureDelegate::isOnlineOnly(path))
            out << path;
    }
    return out;
}

bool MainWindow::confirmSend(bool finishing)
{
    if (!m_app.settings().syncConfirmSend())
        return true;
    QString error;
    const auto summary = sync::summarizeChanges(
        m_app.database().connectionName(),
        sync::SyncService::basePath(m_app.settings().databasePath()), &error);
    if (!summary || summary->isEmpty())
        return true;   // nothing to confirm; the sync says so
    m_serverView.changes = summary;
    updateSyncStatus();

    Confirm c;
    c.title = finishing ? tr("Finish Editing") : tr("Sync");
    c.text = tr("Send these changes to the shared catalogue?");
    c.detail = summary->headline() + QLatin1Char(' ')
               + (finishing ? tr("Others can edit once they're sent.") : tr("You keep editing afterwards."));
    c.accept = tr("Send");
    c.extra = {tr("Review…")};
    c.option = tr("Don't ask again");
    bool dontAsk = false;
    const int choice = ConfirmDialog::choose(this, c, &dontAsk);
    if (choice == 1) {
        showReviewChanges();
        return false;
    }
    if (choice != 0)
        return false;
    if (dontAsk)
        m_app.settings().setSyncConfirmSend(false);
    return true;
}

void MainWindow::syncNow()
{
    // Editing: send what's changed. Otherwise: see whether there's newer.
    if (m_app.settings().syncEditing()) {
        if (confirmSend(false))
            runSync(Op::Push, true);
    } else {
        runSync(Op::Check, true);
    }
}

void MainWindow::startEditing(bool breakLock)
{
    runSync(breakLock ? Op::BreakLock : Op::StartEditing, true);
}

void MainWindow::finishEditing()
{
    if (confirmSend(true))
        runSync(Op::FinishEditing, true);
}

void MainWindow::offerBreakLock()
{
    const QString who = m_serverView.state ? m_serverView.state->lockedBy : tr("Someone");
    const QString since = m_serverView.state ? describeLockTime(m_serverView.state->lockedAt) : QString();
    Confirm c;
    c.title = tr("Take Over Editing");
    c.text = since.isEmpty() ? tr("%1 is editing the shared catalogue. Take over from them?").arg(who)
                             : tr("%1 has been editing the shared catalogue since %2. Take over from them?")
                                   .arg(who, since);
    c.detail = tr("Only one person edits at a time. If %1 has finished but forgot to Finish Editing (or their "
                  "computer is off), you can take over: any changes they haven't sent yet will then be lost "
                  "to them.")
                   .arg(who);
    c.accept = tr("Take Over Editing");
    c.risky = true;
    if (ConfirmDialog::ask(this, c))
        startEditing(true);
}

bool MainWindow::ensureCanEdit()
{
    if (m_app.catalogueEditable())
        return true;
    QString text = tr("The shared catalogue is read-only on this computer until you start "
                      "editing it.");
    if (m_serverView.lockedByOther())
        text += QLatin1Char(' ') + tr("%1 is editing it at the moment.").arg(m_serverView.state->lockedBy);
    Notice n;
    n.tone = QStringLiteral("muted");
    n.key = QStringLiteral("read-only");
    n.timeoutMs = 12000;
    n.text = text;
    n.actions = {{tr("Start Editing"), [this] { startEditing(); }}};
    m_app.notices().post(n);
    return false;
}

void MainWindow::applyEditability()
{
    scheduleGuideRefresh();
    const bool editable = m_app.catalogueEditable();
    m_reviewPane->setReadOnly(!editable);
    updateSyncStatus();
    updateUnmatchedHint();
}

void MainWindow::updateSyncStatus()
{
    if (!m_serverBar)
        return;
    ServerView &v = m_serverView;
    v.editing = m_app.settings().syncEditing();
    v.backups = int(m_app.syncService().backups().size());
    v.libraryRoot = m_app.settings().libraryRoot();
    m_serverBar->setView(v);
    updateCatalogueTile();
    if (m_serverWindow)
        m_serverWindow->setView(v);

    const bool idle = !v.running;
    m_startEditingAction->setEnabled(idle && !v.editing && !v.offline);
    m_syncNowAction->setEnabled(idle && !(v.editing && v.offline));
    m_syncNowAction->setText(v.editing ? tr("S&ync Now (Send My Changes)")
                                       : tr("S&ync Now (Get Latest)"));
    m_finishEditingAction->setEnabled(idle && v.editing && !v.offline);
    m_discardAction->setEnabled(idle && v.pending() > 0);
    m_breakLockAction->setEnabled(idle && !v.editing && !v.offline && v.lockedByOther());
    m_testConnectionAction->setEnabled(idle);
    m_restoreBackupAction->setEnabled(idle && v.backups > 0);
    m_reviewChangesAction->setText(v.pending() > 0 ? tr("&Review Changes (%L1)…").arg(v.pending())
                                                   : tr("&Review Changes…"));

    setWindowTitle(QStringLiteral("%1 — %2").arg(QString::fromLatin1(kDisplayName),
                                                 v.editing ? tr("Editing shared catalogue")
                                                           : tr("Viewing shared catalogue")));
}

void MainWindow::showServerStatus()
{
    showServerWindow(int(ServerWindow::Tab::Status));
}

void MainWindow::showReviewChanges()
{
    showServerWindow(int(ServerWindow::Tab::Changes));
}

void MainWindow::showActivityLog()
{
    showServerWindow(int(ServerWindow::Tab::Activity));
}

// Server > Server Status, Review Changes and Activity Log: one window, opened
// at the matching tab.
void MainWindow::showServerWindow(int tab)
{
    if (!m_serverWindow) {
        m_serverWindow = new ServerWindow(
            QDir(QFileInfo(m_app.settings().databasePath()).absolutePath()).filePath(QStringLiteral("sync-activity.log")),
            this);
        m_serverWindow->setAttribute(Qt::WA_DeleteOnClose);
        connect(m_serverWindow, &ServerWindow::startEditingRequested, this, [this] { startEditing(); });
        connect(m_serverWindow, &ServerWindow::getLatestRequested, this, [this] { runSync(Op::Check, true); });
        connect(m_serverWindow, &ServerWindow::syncRequested, this, &MainWindow::syncNow);
        connect(m_serverWindow, &ServerWindow::finishEditingRequested, this, &MainWindow::finishEditing);
        connect(m_serverWindow, &ServerWindow::testConnectionRequested, this, &MainWindow::testConnection);
        connect(m_serverWindow, &ServerWindow::restoreBackupRequested, this, &MainWindow::restoreBackup);
        connect(m_serverWindow, &ServerWindow::syncPhotosRequested, this, [this] {
            if (m_app.photoSync().isRunning())
                stopPhotoSync();
            else
                runPhotoSync(libsync::PhotoSyncService::Mode::Both, true);
        });
        connect(m_serverWindow, &ServerWindow::changesRequested, this, [this] {
            m_serverWindow->setSummary(std::nullopt, m_app.settings().syncEditing());
            runSync(Op::Changes, false);
        });
        connect(m_serverWindow, &ServerWindow::sendChangesRequested, this, [this] {
            if (m_serverWindow)
                m_serverWindow->showTab(ServerWindow::Tab::Status);
            runSync(Op::Push, true);   // they've just reviewed: no second confirmation
        });
        connect(m_serverWindow, &ServerWindow::discardRequested, this, &MainWindow::discardChanges);
        m_serverWindow->setView(m_serverView);
    }
    m_serverWindow->showTab(ServerWindow::Tab(tab));
    m_serverWindow->show();
    m_serverWindow->raise();
    m_serverWindow->activateWindow();
    if (ServerWindow::Tab(tab) == ServerWindow::Tab::Status)
        runSync(Op::Check, false);   // freshen it up
}

void MainWindow::discardChanges()
{
    const bool editing = m_app.settings().syncEditing();
    QString error;
    const auto summary = sync::summarizeChanges(
        m_app.database().connectionName(),
        sync::SyncService::basePath(m_app.settings().databasePath()), &error);
    if (!summary) {
        m_app.notices().error(tr("Couldn't look at your changes: %1").arg(error));
        return;
    }
    if (summary->isEmpty()) {
        m_app.notices().muted(tr("There's nothing to discard: this computer matches the last sync."));
        return;
    }
    Confirm c;
    c.title = tr("Discard My Changes");
    c.text = tr("Discard these changes and go back to the catalogue as it was at your last sync?");
    c.detail = summary->headline() + QLatin1Char(' ')
               + tr("PhotoLife restarts to finish. The current catalogue is kept as a backup, so this can be "
                    "undone with Restore a Backup.");
    if (editing && !m_serverView.offline)
        c.option = tr("Also stop editing (let others edit)");
    c.accept = tr("Discard Changes");
    c.risky = true;
    bool releaseTicked = false;
    if (!ConfirmDialog::ask(this, c, &releaseTicked))
        return;
    if (m_serverWindow)
        m_serverWindow->close();
    runSync(releaseTicked ? Op::DiscardAndRelease : Op::Discard, true);
}

void MainWindow::restoreBackup()
{
    auto &service = m_app.syncService();
    const QStringList backups = service.backups();
    if (backups.isEmpty()) {
        m_app.notices().muted(tr("There are no catalogue backups to restore yet."));
        return;
    }
    QStringList labels;
    for (const QString &path : backups) {
        const QFileInfo f(path);
        labels << tr("%1 — saved %2 — %3 MB")
                      .arg(f.fileName(), describeTime(f.lastModified()))
                      .arg(QString::number(f.size() / 1048576.0, 'f', 1));
    }
    bool ok = false;
    const QString chosen = QInputDialog::getItem(this, tr("Restore a Backup"),
                                                 tr("Catalogue to restore (newest first):"),
                                                 labels, 0, false, &ok);
    if (!ok)
        return;
    const QString path = backups.at(labels.indexOf(chosen));
    Confirm c;
    c.title = tr("Restore a Backup");
    c.text = tr("Restore %1?").arg(QFileInfo(path).fileName());
    c.detail = tr("PhotoLife restarts to finish; the current catalogue is kept as a backup.");
    if (m_app.settings().syncEnabled())
        c.detail += QLatin1Char(' ')
                    + tr("Anything in it that differs from your last sync then shows as your changes "
                         "(Review Changes). Nothing is sent until you Sync while editing.");
    c.accept = tr("Restore");
    c.risky = true;
    if (!ConfirmDialog::ask(this, c))
        return;
    if (service.isRunning()) {
        statusBar()->showMessage(tr("The server is busy — try again in a moment."), 6000);
        return;
    }
    m_runningOp = Op::RestoreBackup;
    m_syncUserInitiated = true;
    beginTaskProgress(syncOpTitle(Op::RestoreBackup), {});
    service.restoreBackup(path);
}

void MainWindow::testConnection()
{
    runSync(Op::TestConnection, true);
}

void MainWindow::switchToLocalCatalogue()
{
    switchToCatalogue(QString::fromLatin1(Settings::kLocalProfileId));
}

void MainWindow::setUpSharedCatalogue()
{
    // A server catalogue opened here for the first time: its working copy is
    // new and empty. Get the server's catalogue -- or, for an empty server,
    // start it (from a copy of the Local catalogue, or empty).
    auto &settings = m_app.settings();
    auto &service = m_app.syncService();
    if (service.isRunning())
        return;
    m_syncSetupRunning = true;
    const QString serverName = settings.activeProfile().name;

    auto runAndWait = [&](sync::SyncService::Op op, const QString &source = {}) {
        QEventLoop loop;
        sync::SyncService::Outcome result;
        auto done = connect(&service, &sync::SyncService::finished, &loop,
                            [&](const sync::SyncService::Outcome &o) {
                                result = o;
                                loop.quit();
                            });
        auto progress = connect(&service, &sync::SyncService::progress, this,
                                [this](const QString &phase, int d, int t) { updateTaskProgress(phase, d, t); });
        beginTaskProgress(syncOpTitle(op), {});
        if (op == sync::SyncService::Op::PublishFromFile)
            service.publishFromFile(source);
        else
            service.run(op);
        loop.exec();
        disconnect(done);
        disconnect(progress);
        endTaskProgress();
        return result;
    };
    auto backToLocal = [&] {
        settings.setActiveProfile(QString::fromLatin1(Settings::kLocalProfileId));
        relaunch();
    };

    const auto check = runAndWait(sync::SyncService::Op::Check);
    if (!check.ok || !check.state) {
        Confirm c;
        c.title = tr("Server Catalogue");
        c.text = tr("Couldn't reach \u201c%1\u201d.").arg(serverName);
        c.detail = check.error;
        c.accept = tr("Try Again");
        c.cancel = tr("Back to Local Catalogue");
        const bool retry = ConfirmDialog::ask(this, c);
        m_syncSetupRunning = false;
        if (retry)
            QTimer::singleShot(0, this, &MainWindow::setUpSharedCatalogue);
        else
            backToLocal();
        return;
    }

    const QString localPath = settings.profileDatabasePath(QString::fromLatin1(Settings::kLocalProfileId));
    const QString localSummary = CataloguesPage::describeCatalogueFile(localPath);
    Confirm start;
    start.title = tr("Server Catalogue: %1").arg(serverName);
    const bool isEmpty = check.state->empty;
    if (isEmpty) {
        start.text = tr("\u201c%1\u201d is empty. How do you want to start it?").arg(serverName);
        start.detail = tr("From your Local catalogue (%1): a copy is published to the server; your Local "
                          "catalogue itself stays as it is. Or start empty, and add photos and reference trees "
                          "here.")
                           .arg(localSummary);
        start.accept = tr("Copy My Local Catalogue");
        start.extra = {tr("Start Empty")};
    } else {
        start.text = tr("Get the catalogue from \u201c%1\u201d?").arg(serverName);
        start.detail = tr("The server has %n reference tree(s)", nullptr, check.state->trees)
                       + tr(" and %1 photos. A working copy is downloaded to this computer, separate from "
                            "your Local catalogue.")
                             .arg(QLocale().toString(check.state->photos));
        start.accept = tr("Download");
    }
    start.cancel = tr("Back to Local Catalogue");
    start.byDefault = -1;
    const int choice = ConfirmDialog::choose(this, start);

    sync::SyncService::Outcome result;
    if (!isEmpty && choice == 0) {
        result = runAndWait(sync::SyncService::Op::Pull);
    } else if (isEmpty && choice == 0) {
        result = runAndWait(sync::SyncService::Op::PublishFromFile, localPath);
        if (result.ok)
            settings.setSyncEditing(true);   // publishing takes the edit lock
    } else if (isEmpty && choice == 1) {
        result = runAndWait(sync::SyncService::Op::Publish);
        if (result.ok)
            settings.setSyncEditing(true);
    } else {
        backToLocal();
        return;
    }
    if (!result.ok) {
        QMessageBox::warning(this, tr("Server Catalogue"), result.error);
        backToLocal();
        return;
    }
    if (result.outsideRoot > 0)
        QMessageBox::information(
            this, tr("Photos Outside the Library Folder"),
            tr("%n photo location(s) are outside this catalogue's photo library folder, so "
               "collaborators won't be able to open those photos.",
               nullptr, result.outsideRoot));
    relaunch();   // opens the downloaded / published working copy
}

void MainWindow::relaunch()
{
    if (m_app.scanService().isRunning() || m_app.matchService().isRunning()
        || m_app.lightroomImporter().isRunning() || m_builder->isRunning()
        || m_infraFiller->isRunning()) {
        m_app.scanService().cancel();
        m_app.matchService().cancel();
        m_app.lightroomImporter().cancel();
        m_builder->cancel();
        m_infraFiller->cancel();
    }
    // Force settings out to disk before the new process reads them --
    // QSettings buffers writes, which a brand-new process can't see.
    m_app.settings().sync();
    m_closeConfirmed = true;   // no "finish editing?" on the way out
    QProcess::startDetached(QCoreApplication::applicationFilePath(),
                            QCoreApplication::arguments().mid(1));
    QCoreApplication::quit();
}

} // namespace pl
