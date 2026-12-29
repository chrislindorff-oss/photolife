#pragma once

#include "inat/PhotoIdentifier.h"
#include "match/CandidateFinder.h"
#include "match/MatchReviewer.h"
#include "taxonomy/TaxonomyTypes.h"

#include <QModelIndex>
#include <QPixmap>
#include <QSet>
#include <QString>
#include <QWidget>

#include <functional>

class QAction;
class QButtonGroup;
class QHBoxLayout;
class QProgressBar;
class QCheckBox;
class QKeyEvent;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QResizeEvent;
class QScrollArea;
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
class KeyChips;
struct KeySection;
class ImageViewer;
class PhotoPanel;

// The reconciliation screen, in three columns: the pending-match queue; the
// selected photo over the iNaturalist reference for the chosen taxon; and a
// photo panel with its details, the engine's guess, ranked alternatives, a
// taxon search box, Confirm / Reject / Genus only / Not a taxon / Skip, and
// what can be done with the whole folder.
//
// The queue is split in two: To Confirm (the engine has a guess; grouped by
// the guess) and Needs Identifying (no guess at all; grouped by folder and
// day). The decisions act on every selected photo; clicking a group header
// selects the whole group.
class ReviewPane : public QWidget
{
    Q_OBJECT

public:
    ReviewPane(pl::Database &db, pl::thumb::ThumbnailCache &thumbs, pl::net::INatClient &inat,
               pl::net::PhotoCache &photos, QWidget *parent = nullptr);

    void reload();
    int queueCount() const;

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
    void resizeEvent(QResizeEvent *event) override;

private:
    void showCurrent();
    void openViewerAt(const QModelIndex &groupIndex);
    void photoMenu(const QModelIndex &leaf, const QPoint &globalPos);
    void selectCapture(const QModelIndex &leaf);
    void restoreGroupExpansion();
    void collapseAllGroups();
    void expandAllGroups();
    void populateCandidates(const QList<pl::match::TaxonCandidate> &candidates,
                            qint64 preselectInatId);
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
    void updateKeyChips();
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
    void updateTreeTaxonButton();
    void undo();
    void setBucket(int bucket);
    void updateBucketButtons();
    void updateEmptyCard();
    void updateProgress();

    int visibleQueueCount() const;        // capture-leaf count (respects the filter)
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
    QPushButton *m_identifyButton = nullptr;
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
    PhotoPanel *m_panel = nullptr;
    QScrollArea *m_panelScroll = nullptr;   // the panel scrolls when the window is short
    QString m_captureName;           // raw capture name / folder, kept for re-eliding
    QString m_captureFolder;
    QString m_captureTaken;          // "27 Dec 2026, 14:03" (empty: unknown)
    QString m_captureWhere;          // "-37.81234, 144.96321" (empty: unknown)
    QLabel *m_guess;
    QListWidget *m_candidates;
    QPushButton *m_confirmButton;
    QPushButton *m_rejectButton = nullptr;
    QPushButton *m_organiseButton = nullptr;
    QPushButton *m_suggestButton = nullptr;
    bool m_suggesting = false;
    bool m_advanced = true;
    QLineEdit *m_search;
    QLabel *m_bulkLabel;
    QPushButton *m_bulkButton;
    QCheckBox *m_recursiveCheck;
    QPushButton *m_ignoreFolderButton;
    QPushButton *m_useTreeTaxon;
    qint64 m_treeTaxonInatId = 0;
    QString m_treeTaxonName;
    QPushButton *m_undoButton;
    QList<KeyChips *> m_keyChips;      // C R G / N S U / (I) / V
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
