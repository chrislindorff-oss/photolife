#pragma once

#include "inat/PhotoIdentifier.h"
#include "match/CandidateFinder.h"
#include "match/MatchReviewer.h"
#include "taxonomy/TaxonomyTypes.h"
#include "ui/ReviewDecisionBar.h"

#include <QModelIndex>
#include <QPixmap>
#include <QSet>
#include <QString>
#include <QWidget>

#include <functional>

class QAction;
class QBoxLayout;
class QButtonGroup;
class QHBoxLayout;
class QProgressBar;
class QKeyEvent;
class QLabel;
class QLineEdit;
class QPushButton;
class QResizeEvent;
class QStackedWidget;
class QTimer;
class QToolButton;
class QTreeView;

namespace pl {
class NoticeCenter;
}

namespace pl {
class Database;
}
namespace pl::thumb {
class ThumbnailCache;
}
namespace pl::net {
class INatClient;
class PhotoCache;
}
namespace pl::model {
class ReviewQueueModel;
class ReviewQueueGroupModel;
class ReviewQueueFilterProxy;
}

namespace pl {

class IdentifyPanel;
class ReviewRunStrip;
struct KeySection;
class ImageViewer;

// The reconciliation screen: the pending-match queue at the left; beside it
// your photo next to the iNaturalist reference for the chosen name, the strip
// of the photos being decided, and the decision bar under them.
//
// The queue is split in two: To Confirm (the engine has a guess; grouped by
// the guess) and Needs Identifying (no guess at all; grouped by folder and
// day). Photos taken together are one row. The decisions act on every photo
// ticked in the strip, which has all those of the selected rows; clicking a
// group header selects the whole group.
//
// It keeps itself up to date: photos whose files aren't where the catalogue
// has them are left out (checked off the UI thread after each reload, on
// showing the page and on coming back to PhotoLife), and the place is kept.
class ReviewPane : public QWidget
{
    Q_OBJECT

public:
    ReviewPane(pl::Database &db, pl::thumb::ThumbnailCache &thumbs, pl::net::INatClient &inat,
               pl::net::PhotoCache &photos, QWidget *parent = nullptr);

    // Reads the queue again, keeping the place, then checks its files.
    void reload();
    int queueCount() const;   // not those whose files are gone
    // The queue's photos; `withGone`: those left out of it too.
    QList<qint64> queueIds(bool withGone = false) const;
    // Looks for the queue's files, off this thread; `done` gets how many
    // have newly left the queue for having none.
    void checkFiles(std::function<void(int newlyGone)> done = {});
    int goneCount() const;          // left out: moved or deleted
    int unavailableCount() const;   // left out: their drive or library folder isn't there
    // The library's folders, for telling those two apart.
    void setLibraryRoots(std::function<QStringList()> roots) { m_roots = std::move(roots); }
    // While Refresh runs, its button is off.
    void setRefreshing(bool running);

    // The taxon currently selected in the reference-tree dock (0 = none). Backs
    // the "Use Selected Taxon on Tree" button; pushed in by MainWindow whenever
    // the tree selection changes.
    void setTreeTaxon(qint64 inatId, const QString &name);

    // Read-only (a shared catalogue this machine isn't editing): decisions
    // are refused and editRequested() emitted instead, so the window can
    // offer to start editing.
    void setReadOnly(bool readOnly);

    // Identify with iNaturalist: `makePanel` makes a suggestions panel (one
    // for this pane, one for its full-size viewer); `ensureKnown` runs its
    // continuation once a picked taxon is in the taxonomy (fetching it first
    // if need be), so a decision records a real taxon. Until this is called
    // the Identify button stays hidden.
    using EnsureKnown = std::function<void(const pl::taxonomy::Taxon &, std::function<void()>)>;
    void setIdentify(std::function<IdentifyPanel *()> makePanel, EnsureKnown ensureKnown);

    // While Suggest Names runs, its button is off.
    void setSuggesting(bool running);
    // Basic features (false): no Identify or Suggest Names (they need an
    // iNaturalist token), here or in the viewer.
    void setAdvanced(bool advanced);
    // Review's keys, for the Keys window.
    QList<KeySection> keySections() const;
    // With nothing left to review, the empty card offers these (Rescan
    // Library, Match Library...): the window's own actions, so their state
    // and shortcuts stay true.
    void setNextStepActions(const QList<QAction *> &actions);
    // Where "Confirmed 12 photos as …" (with Undo) goes; none, no notice.
    void setNoticeCenter(pl::NoticeCenter *notices) { m_notices = notices; }
    // Photos decided since PhotoLife started (Undo takes them back off).
    int sessionDecided() const { return m_sessionDecided; }
    // Decisions Undo can still take back (the last 50 this session; a
    // catalogue switch or a server's latest copy restarts PhotoLife, so they
    // always belong to the catalogue open).
    int undoCount() const { return int(m_undoStack.size()); }

signals:
    // Refresh (or F5): rescan, match renamed photos again and check the files.
    void refreshRequested();
    // How many are in the queue may have changed, with nothing decided.
    void countChanged();
    void lookForGoneRequested(const QList<int> &captureIds);
    void removeGoneRequested(const QList<int> &captureIds);
    void queueChanged();   // a decision was applied; refresh coverage / other views
    void editRequested();
    // "Match with iNat Observation…" on a photo: find its observation on
    // iNaturalist (the name may have changed there) and take its data.
    void inatMatchRequested(const QList<qint64> &captureIds, const QStringList &previewPaths,
                            const QStringList &nameTexts);
    // "Open Folder in Organise": name the photos of `folder` there.
    void organiseFolderRequested(const QString &folder);
    // "Suggest Names": ask iNaturalist about these photos, a run at a time.
    void suggestNamesRequested(const QList<qint64> &captureIds);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    bool event(QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void showCurrent();
    void openViewerAt(const QModelIndex &groupIndex);
    void photoMenu(const QModelIndex &leaf, const QPoint &globalPos);
    void selectCapture(const QModelIndex &leaf);
    void restoreGroupExpansion();
    void collapseAllGroups();
    void expandAllGroups();
    // Runs `change` (a reload), then goes back to the photo on show -- the
    // next one, when it has left -- the selection and the scroll position.
    void keepPlace(const std::function<void()> &change);
    QModelIndex leafOf(qint64 captureId) const;
    // The photo on show: the current row's first, or the one picked in the strip.
    QModelIndex currentPhoto() const;
    void syncStrip();
    void moveRow(int by);
    void moveGroup(int by);
    void populateCandidates();
    void updateQuestion();
    void updateGoneLine();
    void rememberName(const ReviewDecisionBar::Choice &choice);
    void chosenChanged();
    void arrangePhotos();
    void runSearch(const QString &text);
    void updateReferencePhoto();
    void showRefPixmap(qint64 inatId, const QString &url, const QString &name,
                       const QString &attribution);
    void onRefPhotoReady(const QString &url);
    void clearReferencePhoto();
    void rescalePhotos();
    void renderCaptureInfo();
    qint64 currentCaptureId() const;
    int currentFolderId() const;
    qint64 chosenTaxonInatId() const;
    void afterDecisions(const QList<qint64> &captureIds,
                        const QList<pl::match::DecisionSnapshot> &before);
    void updateUndoButton();
    // The photos a decision applies to: every selected one, or just the one
    // on show when the selection doesn't include it.
    QList<qint64> selectedCaptureIds() const;
    // Runs `decide` on each, then drops the ones it decided from the queue.
    void decideEach(const QList<qint64> &captureIds, const std::function<bool(qint64)> &decide);
    // How many of the selected photos had another guess than `taxonInatId`, or none.
    int differingGuesses(qint64 taxonInatId) const;
    void selectGroup(const QModelIndex &group);
    void groupMenu(const QModelIndex &group, const QPoint &globalPos);
    void updateDecisionButtons();
    bool queueKey(QKeyEvent *event);   // C, R, G, N, S, U, I, /, V: true when used
    void organiseCurrentFolder();
    void identifyCurrent();
    pl::inat::IdentifyRequest identifyRequest(qint64 captureId, const QString &path) const;
    // A suggestion picked for the photo on show: on top of the candidates, selected.
    void useIdentified(qint64 captureId, const pl::taxonomy::Taxon &taxon);

    void confirm();
    void reject();
    void genusOnly();
    void notATaxon();
    void skip();
    void applyToFolder();
    void ignoreFolder();
    void useTreeTaxon();
    void updateTreeTaxonAction();
    void undo();
    void setBucket(int bucket);
    void updateBucketButtons();
    void updateEmptyCard();
    void updateProgress();

    int visibleQueueCount() const;        // rows, each one photo or several (respects the filter)
    QModelIndex visibleQueueIndex(int row) const;

    pl::Database &m_db;
    pl::thumb::ThumbnailCache &m_thumbs;
    pl::net::INatClient &m_inat;
    pl::net::PhotoCache &m_photos;
    pl::model::ReviewQueueModel *m_queue;
    pl::model::ReviewQueueFilterProxy *m_queueProxy;
    pl::model::ReviewQueueGroupModel *m_queueGroup;
    pl::match::MatchReviewer m_reviewer;
    bool m_readOnly = false;
    bool editAllowed();
    pl::match::CandidateFinder m_finder;
    std::function<IdentifyPanel *()> m_makePanel;
    EnsureKnown m_ensureKnown;
    IdentifyPanel *m_identify = nullptr;
    QList<qint64> m_viewerCaptureIds;   // the full-size viewer's photos, in its order

    QLineEdit *m_photoFilter;
    QButtonGroup *m_bucketGroup;
    QToolButton *m_bucketConfirmButton;
    QToolButton *m_bucketIdentifyButton;
    QTreeView *m_queueView;
    QSet<QString> m_collapsedGroups;   // group names the user has collapsed, kept across reloads
    QStackedWidget *m_rightStack;      // 0 = empty message, 1 = detail form
    QLabel *m_yourPhotoTitle;
    QLabel *m_refPhotoTitle;
    QLabel *m_thumb;
    QLabel *m_refThumb;
    QLabel *m_refCaption;
    QPixmap m_capturePixmapSrc;        // unscaled sources, kept for rescale-on-resize
    QPixmap m_refPixmapSrc;
    QTimer *m_refDebounce;
    qint64 m_refTaxonInatId = 0;     // taxon the reference photo currently reflects
    QString m_refPendingUrl;         // URL awaiting PhotoCache::ready
    QString m_refPendingName;
    QString m_refPendingAttr;
    QSet<qint64> m_refNoPhoto;       // taxa iNat has no default_photo for; don't re-ask
    QString m_captureName;           // the photo on show, for its line
    QString m_captureFolder;
    QString m_captureTaken;          // "27 Dec 2026, 14:03" (empty: unknown)
    QString m_captureWhere;          // "-37.81234, 144.96321" (empty: unknown)
    QLabel *m_photoInfo = nullptr;
    QWidget *m_refColumn = nullptr;
    QBoxLayout *m_photosLayout = nullptr;   // side by side, or stacked when narrow
    ReviewRunStrip *m_strip = nullptr;
    ReviewDecisionBar *m_bar = nullptr;
    qint64 m_shownId = 0;            // picked in the strip
    bool m_keepingPlace = false;
    QList<ReviewDecisionBar::Choice> m_recent;   // names used this session, latest first
    static constexpr int kRecentNames = 6;
    bool m_suggesting = false;
    bool m_advanced = true;
    qint64 m_treeTaxonInatId = 0;
    QString m_treeTaxonName;

    std::function<QStringList()> m_roots;
    QToolButton *m_refreshButton = nullptr;
    QWidget *m_goneLine = nullptr;
    QLabel *m_goneText = nullptr;
    QPushButton *m_goneLook = nullptr;
    QPushButton *m_goneRemove = nullptr;
    QSet<qint64> m_unavailable;
    QTimer *m_checkTimer = nullptr;  // several reloads in a row: one check
    bool m_checking = false;
    bool m_checkAgain = false;
    QList<std::function<void(int)>> m_afterCheck;
    // What Undo puts back, newest last: each entry is one decision (one
    // photo or several), as it was before.
    QList<QList<pl::match::DecisionSnapshot>> m_undoStack;
    pl::NoticeCenter *m_notices = nullptr;
    static constexpr int kUndoDepth = 50;
    QWidget *m_empty = nullptr;          // the empty card's page
    QLabel *m_emptyTitle = nullptr;
    QLabel *m_emptyText = nullptr;
    QHBoxLayout *m_emptyButtons = nullptr;
    QPushButton *m_clearFilterButton = nullptr;
    QPushButton *m_otherBucketButton = nullptr;
    QList<QPushButton *> m_nextStepButtons;
    QLabel *m_progressText = nullptr;
    QProgressBar *m_progressBar = nullptr;
    int m_sessionDecided = 0;
    ImageViewer *m_viewer = nullptr;
};

} // namespace pl
