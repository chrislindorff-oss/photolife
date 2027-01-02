#include "ui/ReviewPane.h"

#include "app/NoticeCenter.h"
#include "ui/ConfirmDialog.h"


#include "db/Database.h"
#include "model/ReviewQueueFilterProxy.h"
#include "model/ReviewQueueGroupModel.h"
#include "model/ReviewQueueModel.h"
#include "net/INatClient.h"
#include "net/PhotoCache.h"
#include "scan/CatalogueMaintenance.h"
#include "taxonomy/TaxonomyStore.h"
#include "taxonomy/TaxonomyTypes.h"
#include "thumb/ThumbnailCache.h"
#include "ui/IdentifyPanel.h"
#include "ui/ImageViewer.h"
#include "ui/KeysDialog.h"
#include "ui/CaptureDelegate.h"
#include "ui/ReviewRunStrip.h"
#include "ui/Theme.h"
#include "ui/ThemeManager.h"
#include "util/TaxonNames.h"

#include <QDateTime>
#include <QAction>
#include <QFileInfo>
#include <QLocale>

#include <algorithm>
#include <QContextMenuEvent>
#include <QMenu>
#include <QButtonGroup>
#include <QDesktopServices>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QItemSelection>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPointer>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollBar>
#include <QShortcut>
#include <QSplitter>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QtConcurrent>

namespace pl {
namespace {
using model::ReviewQueueFilterProxy;
using model::ReviewQueueGroupModel;
using model::ReviewQueueModel;
constexpr int kQueueThumb = 96;   // longest edge of each queue-list thumbnail
constexpr int kMinPhoto = 150;     // each comparison photo's minimum box
constexpr int kSideBySide = 760;    // narrower than this, the two photos are stacked

using Choice = ReviewDecisionBar::Choice;

Choice toChoice(const pl::match::TaxonCandidate &c)
{
    return {c.inatId, c.name, c.commonName, c.rank, c.matchedVia, c.score};
}

// Both names, the first bold, in the order chosen in View > Display….
QString richName(const Choice &c)
{
    const names::Ordered o = names::ordered(c.name, c.commonName);
    return o.second.isEmpty()
               ? QStringLiteral("<b>%1</b>").arg(o.first.toHtmlEscaped())
               : QStringLiteral("<b>%1</b> (%2)").arg(o.first.toHtmlEscaped(), o.second.toHtmlEscaped());
}

// "1 photo", "12 photos".
QString photosText(int n)
{
    return n == 1 ? ReviewPane::tr("1 photo") : ReviewPane::tr("%1 photos").arg(n);
}

void boldize(QLabel *label)
{
    QFont f = label->font();
    f.setBold(true);
    label->setFont(f);
}
} // namespace

ReviewPane::ReviewPane(pl::Database &db, pl::thumb::ThumbnailCache &thumbs,
                       pl::net::INatClient &inat, pl::net::PhotoCache &photos, QWidget *parent)
    : QWidget(parent)
    , m_db(db)
    , m_thumbs(thumbs)
    , m_inat(inat)
    , m_photos(photos)
    , m_queue(new ReviewQueueModel(db, thumbs, this))
    , m_queueProxy(new ReviewQueueFilterProxy(this))
    , m_queueGroup(new ReviewQueueGroupModel(this))
    , m_reviewer(db.connectionName())
    , m_finder(db.connectionName())
{
    m_queueProxy->setSourceModel(m_queue);
    m_queueProxy->setFilterRole(ReviewQueueModel::SearchTextRole);
    m_queueProxy->setFilterCaseSensitivity(Qt::CaseInsensitive);
    m_queueProxy->setDynamicSortFilter(true);
    m_queueGroup->setSourceModel(m_queueProxy);

    m_photoFilter = new QLineEdit(this);
    m_photoFilter->setPlaceholderText(tr("Filter photos by name, folder or guess…"));
    m_photoFilter->setClearButtonEnabled(true);
    connect(m_photoFilter, &QLineEdit::textChanged, this, [this](const QString &text) {
        m_queueProxy->setFilterFixedString(text);
        const QModelIndex cur = m_queueView->currentIndex();
        if ((!cur.isValid() || m_queueGroup->isGroup(cur)) && visibleQueueCount() > 0)
            selectCapture(visibleQueueIndex(0));
        showCurrent();
    });

    auto makeBucketButton = [this](int bucket) {
        auto *btn = new QToolButton(this);
        btn->setCheckable(true);
        btn->setProperty("chip", true);   // the list on show is marked (theme.qss)
        connect(btn, &QToolButton::clicked, this, [this, bucket] { setBucket(bucket); });
        return btn;
    };
    m_bucketConfirmButton = makeBucketButton(int(ReviewQueueFilterProxy::Bucket::NeedsReview));
    m_bucketIdentifyButton = makeBucketButton(int(ReviewQueueFilterProxy::Bucket::NoCandidate));
    m_bucketConfirmButton->setToolTip(
        tr("Photos the engine has a guess for, waiting for a yes or no. They're grouped by the "
           "guess: click a group's heading to select it all, then Confirm."));
    m_bucketIdentifyButton->setToolTip(
        tr("Photos with no guess at all, usually named only by the camera. They're grouped by "
           "folder and day: name them here, with Identify, or open the folder in Organise."));
    m_bucketConfirmButton->setChecked(true);
    m_bucketGroup = new QButtonGroup(this);
    m_bucketGroup->setExclusive(true);
    m_bucketGroup->addButton(m_bucketConfirmButton);
    m_bucketGroup->addButton(m_bucketIdentifyButton);
    auto *bucketButtons = new QHBoxLayout;
    bucketButtons->setContentsMargins(0, 0, 0, 0);
    bucketButtons->addWidget(m_bucketConfirmButton);
    bucketButtons->addWidget(m_bucketIdentifyButton);
    bucketButtons->addStretch(1);

    auto *collapseBtn = new QToolButton(this);
    collapseBtn->setText(tr("Collapse all"));
    collapseBtn->setToolTip(tr("Collapse every group"));
    connect(collapseBtn, &QToolButton::clicked, this, &ReviewPane::collapseAllGroups);
    auto *expandBtn = new QToolButton(this);
    expandBtn->setText(tr("Expand all"));
    expandBtn->setToolTip(tr("Expand every group"));
    connect(expandBtn, &QToolButton::clicked, this, &ReviewPane::expandAllGroups);
    auto *groupButtons = new QHBoxLayout;
    groupButtons->setContentsMargins(0, 0, 0, 0);
    groupButtons->addWidget(collapseBtn);
    groupButtons->addWidget(expandBtn);
    groupButtons->addStretch(1);

    m_queueView = new QTreeView(this);
    m_queueView->setModel(m_queueGroup);
    m_queueView->setHeaderHidden(true);
    m_queueView->setRootIsDecorated(true);
    m_queueView->setExpandsOnDoubleClick(true);
    m_queueView->setUniformRowHeights(false);   // compact name-only headers, tall photo rows
    m_queueView->setIconSize(QSize(kQueueThumb, kQueueThumb));
    m_queueView->setMinimumWidth(260);
    // Several photos can be picked (Ctrl/Shift-click) for matching with one
    // iNaturalist observation; the form shows the current one.
    m_queueView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_queueView->installEventFilter(this);   // single keys decide (queueKey)
    connect(m_queueView->selectionModel(), &QItemSelectionModel::currentChanged, this,
            [this] { showCurrent(); });
    connect(m_queueView->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this] {
        if (m_keepingPlace)
            return;
        syncStrip();
        updateDecisionButtons();
    });
    // A group's heading selects its photos, so one decision covers them all.
    connect(m_queueView, &QAbstractItemView::clicked, this, [this](const QModelIndex &idx) {
        if (m_queueGroup->isGroup(idx))
            selectGroup(idx);
    });
    connect(m_queueView, &QAbstractItemView::doubleClicked, this,
            [this](const QModelIndex &idx) {
                if (!m_queueGroup->isGroup(idx))
                    openViewerAt(idx);
            });
    connect(m_queueView, &QTreeView::collapsed, this, [this](const QModelIndex &idx) {
        if (m_queueGroup->isGroup(idx))
            m_collapsedGroups.insert(m_queueGroup->groupName(idx));
    });
    connect(m_queueView, &QTreeView::expanded, this, [this](const QModelIndex &idx) {
        if (m_queueGroup->isGroup(idx))
            m_collapsedGroups.remove(m_queueGroup->groupName(idx));
    });
    connect(m_queueGroup, &QAbstractItemModel::modelReset, this,
            &ReviewPane::restoreGroupExpansion);
    m_queueView->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_queueView, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        const QModelIndex idx = m_queueView->indexAt(pos);
        if (!idx.isValid())
            return;
        if (m_queueGroup->isGroup(idx)) {
            groupMenu(idx, m_queueView->viewport()->mapToGlobal(pos));
            return;
        }
        // Right-click doesn't extend a selection: on a photo outside it, act on that alone.
        if (!m_queueView->selectionModel()->isSelected(idx))
            m_queueView->setCurrentIndex(idx);
        m_shownId = 0;
        photoMenu(idx, m_queueView->viewport()->mapToGlobal(pos));
    });

    auto makePhoto = [this] {
        auto *lbl = new QLabel(this);
        lbl->setMinimumSize(kMinPhoto, kMinPhoto);
        lbl->setAlignment(Qt::AlignCenter);
        lbl->setFrameShape(QFrame::StyledPanel);
        lbl->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        lbl->installEventFilter(this);
        return lbl;
    };

    m_yourPhotoTitle = new QLabel(tr("Your photo"), this);
    boldize(m_yourPhotoTitle);
    m_refPhotoTitle = new QLabel(tr("iNaturalist reference"), this);
    boldize(m_refPhotoTitle);
    // A long name wraps rather than widening the photos' column (and the window).
    m_yourPhotoTitle->setWordWrap(true);
    m_refPhotoTitle->setWordWrap(true);

    m_thumb = makePhoto();

    m_refThumb = makePhoto();
    m_refThumb->setToolTip(tr("Reference photo of the selected candidate taxon, "
                              "from iNaturalist. Double-click to open the taxon."));
    m_refThumb->setText(tr("(no taxon selected)"));

    m_refCaption = new QLabel(this);
    m_refCaption->setWordWrap(true);
    pl::followTheme(m_refCaption, [label = m_refCaption] {
        label->setStyleSheet(QStringLiteral("color: %1;").arg(pl::currentThemeColors().mutedText.name()));
    });

    m_refDebounce = new QTimer(this);
    m_refDebounce->setSingleShot(true);
    m_refDebounce->setInterval(300);
    connect(m_refDebounce, &QTimer::timeout, this, &ReviewPane::updateReferencePhoto);
    connect(&m_photos, &pl::net::PhotoCache::ready, this, &ReviewPane::onRefPhotoReady);
    // Your photo's large preview, when it had to be made first.
    connect(&m_thumbs, &thumb::ThumbnailCache::ready, this, [this](const QString &key, int px) {
        const QString path = currentPhoto().data(ReviewQueueModel::PreviewPathRole).toString();
        if (px != thumb::ThumbnailCache::kPreviewPx || !m_capturePixmapSrc.isNull() || path.isEmpty()
            || key != thumb::ThumbnailCache::keyFor({}, path))
            return;
        m_capturePixmapSrc = m_thumbs.thumbnail({}, path, px);
        m_thumb->setText(m_capturePixmapSrc.isNull() ? tr("(this photo can't be shown)") : QString());
        rescalePhotos();
    });

    m_strip = new ReviewRunStrip(m_thumbs, this);
    connect(m_strip, &ReviewRunStrip::chosenChanged, this, &ReviewPane::updateDecisionButtons);
    connect(m_strip, &ReviewRunStrip::photoPicked, this, [this](qint64 id) {
        m_shownId = id;
        const QModelIndex leaf = leafOf(id);
        const QModelIndex cur = m_queueView->currentIndex();
        if (leaf.isValid() && leaf != cur && !m_queueGroup->isGroup(cur)) {
            // Of another selected row: go there, the selection as it is.
            m_queueView->selectionModel()->setCurrentIndex(leaf, QItemSelectionModel::NoUpdate);
            return;
        }
        const Choice chosen = m_bar->chosen();   // a look at it changes nothing decided so far
        showCurrent();
        if (chosen.inatId > 0)
            m_bar->choose(chosen);
    });

    m_bar = new ReviewDecisionBar(this);
    connect(m_bar, &ReviewDecisionBar::chosenChanged, this, &ReviewPane::chosenChanged);
    connect(m_bar, &ReviewDecisionBar::searchLeft, this, [this] { m_queueView->setFocus(Qt::ShortcutFocusReason); });
    connect(m_bar->search, &QLineEdit::textEdited, this, &ReviewPane::runSearch);
    connect(m_bar->confirm, &QPushButton::clicked, this, &ReviewPane::confirm);
    connect(m_bar->skip, &QPushButton::clicked, this, &ReviewPane::skip);
    connect(m_bar->noMatch, &QPushButton::clicked, this, &ReviewPane::reject);
    connect(m_bar->undo, &QPushButton::clicked, this, &ReviewPane::undo);
    connect(m_bar->identify, &QPushButton::clicked, this, &ReviewPane::identifyCurrent);
    connect(m_bar->genusAction, &QAction::triggered, this, &ReviewPane::genusOnly);
    connect(m_bar->placeAction, &QAction::triggered, this, &ReviewPane::notATaxon);
    connect(m_bar->treeAction, &QAction::triggered, this, &ReviewPane::useTreeTaxon);
    connect(m_bar->identifyAction, &QAction::triggered, this, &ReviewPane::identifyCurrent);
    connect(m_bar->viewAction, &QAction::triggered, this, [this] { openViewerAt(m_queueView->currentIndex()); });
    connect(m_bar->applyAction, &QAction::triggered, this, &ReviewPane::applyToFolder);
    connect(m_bar->subfoldersAction, &QAction::toggled, this, &ReviewPane::updateDecisionButtons);
    connect(m_bar->ignoreAction, &QAction::triggered, this, &ReviewPane::ignoreFolder);
    connect(m_bar->organiseAction, &QAction::triggered, this, &ReviewPane::organiseCurrentFolder);
    const auto suggest = [this] {
        const QList<qint64> ids = selectedCaptureIds();
        if (!ids.isEmpty() && editAllowed())
            emit suggestNamesRequested(ids);
    };
    connect(m_bar->suggest, &QPushButton::clicked, this, suggest);
    connect(m_bar->suggestAction, &QAction::triggered, this, suggest);
    updateUndoButton();

    auto shortcut = [this](QKeySequence seq, void (ReviewPane::*slot)()) {
        auto *sc = new QShortcut(seq, this);
        sc->setContext(Qt::WidgetWithChildrenShortcut);
        connect(sc, &QShortcut::activated, this, slot);
    };
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_Return), &ReviewPane::confirm);
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_Enter), &ReviewPane::confirm);
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_Backspace), &ReviewPane::reject);
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_G), &ReviewPane::genusOnly);
    shortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_N), &ReviewPane::notATaxon);
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_Right), &ReviewPane::skip);
    shortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F), &ReviewPane::applyToFolder);
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_T), &ReviewPane::useTreeTaxon);
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_Z), &ReviewPane::undo);
    shortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_I), &ReviewPane::identifyCurrent);

    // --- your photo beside the reference, the strip, the decisions ---
    m_photoInfo = new QLabel(this);
    m_photoInfo->setProperty("keyHint", true);   // muted
    m_photoInfo->setWordWrap(true);
    m_photoInfo->setTextFormat(Qt::PlainText);
    auto *yours = new QWidget(this);
    auto *yoursLayout = new QVBoxLayout(yours);
    yoursLayout->setContentsMargins(0, 0, 0, 0);
    yoursLayout->addWidget(m_yourPhotoTitle);
    yoursLayout->addWidget(m_thumb, 1);
    yoursLayout->addWidget(m_photoInfo);
    m_refColumn = new QWidget(this);
    auto *refLayout = new QVBoxLayout(m_refColumn);
    refLayout->setContentsMargins(0, 0, 0, 0);
    refLayout->addWidget(m_refPhotoTitle);
    refLayout->addWidget(m_refThumb, 1);
    refLayout->addWidget(m_refCaption);
    m_photosLayout = new QBoxLayout(QBoxLayout::LeftToRight);
    m_photosLayout->setSpacing(10);
    m_photosLayout->addWidget(yours, 1);
    m_photosLayout->addWidget(m_refColumn, 1);

    auto *detail = new QWidget(this);
    auto *detailLayout = new QVBoxLayout(detail);
    detailLayout->setContentsMargins(6, 0, 0, 0);
    detailLayout->addLayout(m_photosLayout, 1);
    detailLayout->addWidget(m_strip);
    detailLayout->addWidget(m_bar);

    // ---- Nothing on show: a card saying why, and what can be done next.
    m_empty = new QWidget(this);
    auto *card = new QFrame(m_empty);
    card->setObjectName(QStringLiteral("reviewEmpty"));   // views.qss
    card->setMaximumWidth(560);
    m_emptyTitle = new QLabel(card);
    {
        QFont f = m_emptyTitle->font();
        f.setBold(true);
        f.setPointSizeF(f.pointSizeF() * 1.35);
        m_emptyTitle->setFont(f);
    }
    m_emptyText = new QLabel(card);
    m_emptyText->setWordWrap(true);
    m_clearFilterButton = new QPushButton(tr("Clear Filter"), card);
    m_clearFilterButton->setAutoDefault(false);
    connect(m_clearFilterButton, &QPushButton::clicked, m_photoFilter, &QLineEdit::clear);
    m_otherBucketButton = new QPushButton(card);
    m_otherBucketButton->setAutoDefault(false);
    connect(m_otherBucketButton, &QPushButton::clicked, this, [this] {
        const bool identifying = m_queueProxy->bucket() == ReviewQueueFilterProxy::Bucket::NoCandidate;
        QToolButton *other = identifying ? m_bucketConfirmButton : m_bucketIdentifyButton;
        other->setChecked(true);
        setBucket(int(identifying ? ReviewQueueFilterProxy::Bucket::NeedsReview
                                  : ReviewQueueFilterProxy::Bucket::NoCandidate));
    });
    m_emptyButtons = new QHBoxLayout;
    m_emptyButtons->addWidget(m_clearFilterButton);
    m_emptyButtons->addWidget(m_otherBucketButton);
    m_emptyButtons->addStretch(1);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setSpacing(10);
    cardLayout->addWidget(m_emptyTitle);
    cardLayout->addWidget(m_emptyText);
    cardLayout->addSpacing(4);
    cardLayout->addLayout(m_emptyButtons);
    auto *centred = new QGridLayout(m_empty);
    centred->setRowStretch(0, 1);
    centred->setRowStretch(2, 3);
    centred->setColumnStretch(0, 1);
    centred->setColumnStretch(2, 1);
    centred->addWidget(card, 1, 1);

    m_rightStack = new QStackedWidget(this);
    m_rightStack->addWidget(m_empty);   // index 0
    m_rightStack->addWidget(detail);    // index 1

    auto *leftPane = new QWidget(this);
    // How far through: decided this session, and what's left.
    m_progressText = new QLabel(this);
    m_progressText->setProperty("keyHint", true);   // muted
    m_progressBar = new QProgressBar(this);
    m_progressBar->setProperty("reviewProgress", true);   // views.qss: a thin line
    m_progressBar->setTextVisible(false);
    m_progressBar->setFixedHeight(4);
    m_refreshButton = new QToolButton(this);
    m_refreshButton->setText(tr("Refresh"));
    m_refreshButton->setToolTip(tr("Look for changes in your library folders: photos renamed with their species or "
                                   "moved away leave this list (F5)"));
    connect(m_refreshButton, &QToolButton::clicked, this, &ReviewPane::refreshRequested);
    auto *top = new QHBoxLayout;
    top->setContentsMargins(0, 0, 0, 0);
    m_progressText->setWordWrap(true);
    top->addWidget(m_progressText, 1);
    top->addWidget(m_refreshButton);

    // Photos whose files aren't where they were: how many, and what to do.
    auto *gone = new QFrame(this);
    gone->setObjectName(QStringLiteral("reviewGone"));   // views.qss
    m_goneLine = gone;
    m_goneText = new QLabel(gone);
    m_goneText->setWordWrap(true);
    m_goneLook = new QPushButton(tr("Look for Them…"), gone);
    m_goneLook->setToolTip(tr("Choose a folder to look in: photos moved or renamed are found by their content"));
    m_goneRemove = new QPushButton(tr("Remove…"), gone);
    m_goneRemove->setToolTip(tr("Take them out of PhotoLife. It asks first, and no file is touched."));
    const auto goneIds = [this] {
        QList<int> ids;
        for (qint64 id : m_queue->goneIds())
            if (!m_unavailable.contains(id))
                ids << int(id);
        return ids;
    };
    connect(m_goneLook, &QPushButton::clicked, this, [this, goneIds] { emit lookForGoneRequested(goneIds()); });
    connect(m_goneRemove, &QPushButton::clicked, this, [this, goneIds] { emit removeGoneRequested(goneIds()); });
    auto *goneButtons = new QHBoxLayout;
    goneButtons->addWidget(m_goneLook);
    goneButtons->addWidget(m_goneRemove);
    goneButtons->addStretch(1);
    auto *goneLayout = new QVBoxLayout(gone);
    goneLayout->setContentsMargins(10, 8, 10, 8);
    goneLayout->addWidget(m_goneText);
    goneLayout->addLayout(goneButtons);
    gone->hide();

    auto *leftLayout = new QVBoxLayout(leftPane);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->addLayout(top);
    leftLayout->addWidget(m_progressBar);
    leftLayout->addSpacing(2);
    leftLayout->addWidget(m_photoFilter);
    leftLayout->addLayout(bucketButtons);
    leftLayout->addWidget(gone);
    leftLayout->addLayout(groupButtons);
    leftLayout->addWidget(m_queueView, 1);

    m_checkTimer = new QTimer(this);
    m_checkTimer->setSingleShot(true);
    m_checkTimer->setInterval(250);
    connect(m_checkTimer, &QTimer::timeout, this, [this] { checkFiles(); });
    // Back from a file manager, say: what's changed there shows here.
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive && isVisible())
            m_checkTimer->start();
    });

    auto *split = new QSplitter(Qt::Horizontal, this);
    split->addWidget(leftPane);
    split->addWidget(m_rightStack);
    split->setStretchFactor(0, 1);
    split->setStretchFactor(1, 3);
    split->setChildrenCollapsible(false);
    split->setSizes({360, 1200});

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->addWidget(split);

    m_queueProxy->setBucket(ReviewQueueFilterProxy::Bucket::NeedsReview);
    m_queueGroup->setGroupBy(ReviewQueueGroupModel::GroupBy::Guess);
    reload();
    // Nothing to confirm but photos to name: start on those.
    if (visibleQueueCount() == 0 && m_queue->noCandidateCount() > 0) {
        m_bucketIdentifyButton->setChecked(true);
        setBucket(int(ReviewQueueFilterProxy::Bucket::NoCandidate));
    }
}

void ReviewPane::reload()
{
    keepPlace([this] { m_queue->reload(); });   // -> proxy -> m_queueGroup (restoreGroupExpansion)
    m_checkTimer->start();
}

QModelIndex ReviewPane::leafOf(qint64 captureId) const
{
    if (captureId <= 0)
        return {};
    for (int r = 0, n = visibleQueueCount(); r < n; ++r) {
        const QModelIndex leaf = visibleQueueIndex(r);
        for (const QModelIndex &p : m_queueGroup->photos(leaf))
            if (p.data(ReviewQueueModel::CaptureIdRole).toLongLong() == captureId)
                return leaf;
    }
    return {};
}

void ReviewPane::keepPlace(const std::function<void()> &change)
{
    // Every photo in the list's order, to find the next one still there.
    QList<qint64> order;
    for (int r = 0, n = visibleQueueCount(); r < n; ++r)
        for (const QModelIndex &p : m_queueGroup->photos(visibleQueueIndex(r)))
            order << p.data(ReviewQueueModel::CaptureIdRole).toLongLong();
    const qint64 current = currentCaptureId();
    const qint64 guess = currentPhoto().data(ReviewQueueModel::GuessInatIdRole).toLongLong();
    QSet<qint64> selected;
    for (const QModelIndex &i : m_queueView->selectionModel()->selectedIndexes())
        for (const QModelIndex &p : m_queueGroup->photos(i))
            selected << p.data(ReviewQueueModel::CaptureIdRole).toLongLong();
    const QList<qint64> chosen = m_strip->chosen();
    const int scroll = m_queueView->verticalScrollBar()->value();

    m_keepingPlace = true;
    change();

    QHash<qint64, QModelIndex> leaves;
    for (int r = 0, n = visibleQueueCount(); r < n; ++r) {
        const QModelIndex leaf = visibleQueueIndex(r);
        for (const QModelIndex &p : m_queueGroup->photos(leaf))
            leaves.insert(p.data(ReviewQueueModel::CaptureIdRole).toLongLong(), leaf);
    }
    const bool stayed = leaves.contains(current);
    QModelIndex go = leaves.value(current);
    const int at = int(order.indexOf(current));
    for (int i = at + 1; !go.isValid() && at >= 0 && i < order.size(); ++i)
        go = leaves.value(order.at(i));
    for (int i = at - 1; !go.isValid() && i >= 0; --i)
        go = leaves.value(order.at(i));
    if (!go.isValid())
        go = visibleQueueIndex(0);
    if (go.isValid()) {
        selectCapture(go);
        if (stayed) {
            QSet<QModelIndex> rows;   // a row once, however many of its photos were selected
            for (qint64 id : std::as_const(selected))
                if (const QModelIndex leaf = leaves.value(id); leaf.isValid() && leaf != go)
                    rows.insert(leaf);
            QItemSelection selection;
            for (const QModelIndex &row : std::as_const(rows))
                selection.select(row, row);
            m_queueView->selectionModel()->select(selection, QItemSelectionModel::Select);
        }
        if (at >= 0) {
            m_queueView->doItemsLayout();   // the scroll bar's range is the new list's
            m_queueView->verticalScrollBar()->setValue(scroll);
            if (!stayed)
                m_queueView->scrollTo(go);
        }
    }
    m_keepingPlace = false;

    // Nothing about the photo on show has changed: a name being searched for,
    // or chosen and not confirmed yet, stays.
    syncStrip();
    if (stayed && m_strip->chosen() == chosen
        && currentPhoto().data(ReviewQueueModel::GuessInatIdRole).toLongLong() == guess) {
        updateBucketButtons();
        updateDecisionButtons();
    } else {
        showCurrent();
    }
}

QList<qint64> ReviewPane::queueIds(bool withGone) const
{
    return m_queue->captureIds(withGone);
}

int ReviewPane::unavailableCount() const
{
    return int(std::count_if(m_queue->goneIds().cbegin(), m_queue->goneIds().cend(),
                             [this](qint64 id) { return m_unavailable.contains(id); }));
}

int ReviewPane::goneCount() const
{
    return int(m_queue->goneIds().size()) - unavailableCount();
}

void ReviewPane::checkFiles(std::function<void(int)> done)
{
    if (done)
        m_afterCheck << std::move(done);
    if (m_checking) {
        m_checkAgain = true;   // what's asked now may have changed since
        return;
    }
    m_checkTimer->stop();
    m_checking = true;
    m_checkAgain = false;
    using scan::CatalogueMaintenance;
    const auto files = CatalogueMaintenance(m_db.connectionName()).filesOf(m_queue->captureIds(true));
    auto *watcher = new QFutureWatcher<CatalogueMaintenance::FileCheck>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
        watcher->deleteLater();
        m_checking = false;
        const CatalogueMaintenance::FileCheck check = watcher->result();
        const QSet<qint64> before = m_queue->goneIds();
        m_unavailable = check.unavailable;
        keepPlace([this, &check] { m_queue->setGone(check.gone); });
        updateGoneLine();
        const int newly = int((QSet<qint64>(m_queue->goneIds()) - before).size());
        if (m_queue->goneIds() != before)
            emit countChanged();
        if (m_checkAgain) {
            checkFiles();
            return;   // those waiting hear from that one
        }
        for (const auto &then : std::exchange(m_afterCheck, {}))
            then(newly);
    });
    watcher->setFuture(QtConcurrent::run([files, roots = m_roots ? m_roots() : QStringList(),
                                          online = CaptureDelegate::onlineOnly()] {
        return CatalogueMaintenance::checkFiles(files, roots, online);
    }));
}

void ReviewPane::updateGoneLine()
{
    const int away = unavailableCount();
    const int gone = goneCount();
    QStringList lines;
    if (gone > 0)
        lines << (gone == 1 ? tr("1 photo isn't where it was, so it's left out of this list.")
                            : tr("%1 photos aren't where they were, so they're left out of this list.").arg(gone));
    if (away > 0)
        lines << (away == 1 ? tr("1 photo is on a drive or in a library folder that isn't there now. It comes back "
                                 "when that does.")
                            : tr("%1 photos are on a drive or in a library folder that isn't there now. They come "
                                 "back when that does.").arg(away));
    m_goneText->setText(lines.join(QLatin1Char('\n')));
    m_goneLook->setText(gone == 1 ? tr("Look for It…") : tr("Look for Them…"));
    m_goneLook->setVisible(gone > 0);
    m_goneRemove->setVisible(gone > 0);
    m_goneLine->setVisible(gone + away > 0);
}

void ReviewPane::setRefreshing(bool running)
{
    m_refreshButton->setEnabled(!running);
    m_refreshButton->setText(running ? tr("Checking…") : tr("Refresh"));
}

void ReviewPane::selectCapture(const QModelIndex &leaf)
{
    if (!leaf.isValid())
        return;
    if (const QModelIndex group = m_queueGroup->groupParentOf(leaf); group.isValid())
        m_queueView->expand(group);
    m_queueView->setCurrentIndex(leaf);
    m_queueView->scrollTo(leaf);
    // The first of a group: its heading in view too, so it's clear what it's in.
    if (const QModelIndex group = m_queueGroup->groupParentOf(leaf); group.isValid() && leaf.row() == 0)
        m_queueView->scrollTo(group);
}

void ReviewPane::restoreGroupExpansion()
{
    for (int r = 0; r < m_queueGroup->rowCount(); ++r) {
        const QModelIndex g = m_queueGroup->index(r, 0);
        if (!m_queueGroup->isGroup(g))
            continue;
        m_queueView->setExpanded(g, !m_collapsedGroups.contains(m_queueGroup->groupName(g)));
    }
}

void ReviewPane::collapseAllGroups()
{
    for (int r = 0; r < m_queueGroup->rowCount(); ++r) {
        const QModelIndex g = m_queueGroup->index(r, 0);
        if (m_queueGroup->isGroup(g))
            m_collapsedGroups.insert(m_queueGroup->groupName(g));
    }
    m_queueView->collapseAll();
}

void ReviewPane::expandAllGroups()
{
    m_collapsedGroups.clear();
    m_queueView->expandAll();
}

int ReviewPane::queueCount() const
{
    return m_queue->queueCount();   // total pending, ignoring the UI filter
}

void ReviewPane::photoMenu(const QModelIndex &leaf, const QPoint &globalPos)
{
    // The selected photos (the one clicked, when it isn't among them).
    QModelIndexList leaves;
    for (const QModelIndex &i : m_queueView->selectionModel()->selectedIndexes())
        if (!m_queueGroup->isGroup(i))
            leaves << i;
    if (!leaves.contains(leaf))
        leaves = {leaf};
    QModelIndexList photos;
    for (const QModelIndex &i : std::as_const(leaves))
        photos << m_queueGroup->photos(i);
    QList<qint64> ids;
    QStringList paths, names;
    for (const QModelIndex &i : std::as_const(photos)) {
        const qint64 id = i.data(ReviewQueueModel::CaptureIdRole).toLongLong();
        if (id <= 0)
            continue;
        ids << id;
        paths << i.data(ReviewQueueModel::PreviewPathRole).toString();
        // What it's filed under -- the name it was parsed from, else its
        // folder's -- as MatchReviewer learns it on a confirm.
        QString nameText = i.data(ReviewQueueModel::NameTextRole).toString();
        if (nameText.isEmpty())
            nameText = QFileInfo(i.data(ReviewQueueModel::FolderPathRole).toString()).fileName();
        names << nameText;
    }
    if (ids.isEmpty())
        return;
    QMenu menu(this);
    QAction *match = menu.addAction(
        ids.size() > 1 ? tr("Attempt to Match %1 Photos with iNat Observation to Fetch Data…").arg(ids.size())
                       : tr("Attempt to Match with iNat Observation to Fetch Data…"));
    match->setToolTip(tr("Find your iNaturalist observation of each photo — its name there may "
                         "have changed — and take its species and/or coordinates. Ctrl- or "
                         "Shift-click to pick several photos: each is paired with its own observation."));
    connect(match, &QAction::triggered, this, [this, ids, paths, names] {
        emit inatMatchRequested(ids, paths, names);   // the window checks it may edit
    });
    menu.addSeparator();
    const QString folder = leaf.data(ReviewQueueModel::FolderPathRole).toString();
    menu.addAction(tr("Open Folder in Organise"), this, [this, folder] { emit organiseFolderRequested(folder); });
    menu.addAction(tr("View Full Size"), this, [this, leaf] { openViewerAt(leaf); });
    menu.exec(globalPos);
}

void ReviewPane::selectGroup(const QModelIndex &group)
{
    const QModelIndexList members = m_queueGroup->groupMembers(group);
    if (members.isEmpty())
        return;
    m_queueView->expand(group);
    QItemSelection selection;
    for (const QModelIndex &m : members)
        selection.select(m, m);
    QItemSelectionModel *sel = m_queueView->selectionModel();
    sel->setCurrentIndex(members.first(), QItemSelectionModel::NoUpdate);
    sel->select(selection, QItemSelectionModel::ClearAndSelect);
    m_queueView->scrollTo(members.first());
    showCurrent();
}

void ReviewPane::groupMenu(const QModelIndex &group, const QPoint &globalPos)
{
    const QModelIndexList members = m_queueGroup->groupMembers(group);
    if (members.isEmpty())
        return;
    QList<qint64> ids;
    for (const QModelIndex &m : m_queueGroup->photos(group))
        ids << m.data(ReviewQueueModel::CaptureIdRole).toLongLong();
    QMenu menu(this);
    const qint64 guess = members.first().data(ReviewQueueModel::GuessInatIdRole).toLongLong();
    const QString guessName = members.first().data(ReviewQueueModel::GuessNameRole).toString();
    if (m_queueGroup->groupBy() == ReviewQueueGroupModel::GroupBy::Guess && guess > 0) {
        menu.addAction(tr("Confirm All %1 as %2").arg(ids.size()).arg(guessName), this, [this, ids, guess] {
            if (!editAllowed())
                return;
            decideEach(ids, [this, guess](qint64 cid) { return m_reviewer.confirm(cid, guess); });
        });
    }
    menu.addAction(tr("Select All %1").arg(ids.size()), this, [this, group] { selectGroup(group); });
    if (m_advanced && m_queueGroup->groupBy() == ReviewQueueGroupModel::GroupBy::FolderAndDate) {
        QAction *suggest = menu.addAction(tr("Suggest Names for These %1").arg(ids.size()), this, [this, ids] {
            if (editAllowed())
                emit suggestNamesRequested(ids);
        });
        suggest->setEnabled(!m_suggesting);
    }
    menu.addSeparator();
    const QString folder = members.first().data(ReviewQueueModel::FolderPathRole).toString();
    menu.addAction(tr("Open Folder in Organise"), this, [this, folder] { emit organiseFolderRequested(folder); });
    menu.exec(globalPos);
}

void ReviewPane::organiseCurrentFolder()
{
    const QString folder = currentPhoto().data(ReviewQueueModel::FolderPathRole).toString();
    if (!folder.isEmpty())
        emit organiseFolderRequested(folder);
}

QList<qint64> ReviewPane::selectedCaptureIds() const
{
    return m_strip->chosen();
}

void ReviewPane::syncStrip()
{
    // Every photo of the selected rows; just the current row's when it isn't
    // among them (a heading stands for its whole group).
    const QModelIndex cur = m_queueView->currentIndex();
    QModelIndexList rows = m_queueView->selectionModel()->selectedIndexes();
    if (!rows.contains(cur))
        rows = {cur};
    std::sort(rows.begin(), rows.end(), [this](const QModelIndex &a, const QModelIndex &b) {
        return m_queueGroup->captureNumberOf(a) < m_queueGroup->captureNumberOf(b);
    });
    QList<ReviewRunStrip::Photo> photos;
    for (const QModelIndex &row : std::as_const(rows))
        for (const QModelIndex &p : m_queueGroup->photos(row))
            photos.append({p.data(ReviewQueueModel::CaptureIdRole).toLongLong(),
                           p.data(ReviewQueueModel::PreviewPathRole).toString(),
                           p.data(ReviewQueueModel::PreviewHashRole).toString(),
                           p.data(ReviewQueueModel::BaseNameRole).toString()});
    m_strip->setPhotos(photos);
    m_strip->setShown(currentCaptureId());
}

void ReviewPane::chosenChanged()
{
    updateQuestion();
    updateDecisionButtons();
    m_refDebounce->start();
}

void ReviewPane::updateQuestion()
{
    const QModelIndex photo = currentPhoto();
    const Choice chosen = m_bar->chosen();
    const QString guess = photo.data(ReviewQueueModel::GuessNameRole).toString();
    const qint64 guessId = photo.data(ReviewQueueModel::GuessInatIdRole).toLongLong();
    const int sure = qRound(photo.data(ReviewQueueModel::ConfidenceRole).toDouble() * 100);
    QString detail;
    if (guessId > 0 && photo.data(ReviewQueueModel::SuggestedRole).toBool())
        detail = chosen.inatId == guessId ? tr("iNaturalist suggests it, and is %1% sure").arg(sure)
                                          : tr("iNaturalist suggested %1, %2% sure").arg(guess).arg(sure);
    else if (guessId > 0)
        detail = chosen.inatId == guessId
                     ? tr("PhotoLife is %1% sure, going by the file and folder names").arg(sure)
                     : tr("PhotoLife's guess from the file and folder names was %1, %2% sure").arg(guess).arg(sure);
    if (chosen.inatId > 0) {
        m_bar->setQuestion(tr("Is this %1?").arg(richName(chosen)), detail);
        return;
    }
    if (guessId <= 0) {
        detail = !m_bar->choices().isEmpty() ? tr("Choose a name, or search for one.")
                 : m_makePanel && m_advanced ? tr("The file and folder names don't say. Search for its name, or ask "
                                                  "iNaturalist with Identify.")
                                             : tr("The file and folder names don't say. Search for its name.");
    }
    m_bar->setQuestion(QStringLiteral("<b>%1</b>").arg(tr("What is this?")), detail);
}

void ReviewPane::updateDecisionButtons()
{
    const int n = int(selectedCaptureIds().size());
    const bool named = m_bar->chosen().inatId > 0;
    const auto keyed = [](QPushButton *b, const QString &text, const char *key) {
        ReviewDecisionBar::setKeyed(b, text, QLatin1String(key));
    };
    keyed(m_bar->confirm, n > 1 ? tr("&Confirm %1").arg(n) : tr("&Confirm"), "C");
    m_bar->confirm->setEnabled(n > 0 && named);
    keyed(m_bar->noMatch, n > 1 ? tr("No Match for %1").arg(n) : tr("No Match"), "R");
    m_bar->noMatch->setEnabled(n > 0);
    m_bar->skip->setEnabled(visibleQueueCount() > 1);

    const bool identifying = m_queueProxy->bucket() == ReviewQueueFilterProxy::Bucket::NoCandidate;
    const bool canIdentify = m_makePanel && m_advanced;
    m_bar->identify->setVisible(identifying && canIdentify);
    m_bar->identifyAction->setVisible(canIdentify);
    m_bar->suggest->setVisible(identifying && m_advanced);
    m_bar->suggest->setText(n > 1 ? tr("Suggest Names for %1").arg(n) : tr("Suggest Name"));
    m_bar->suggest->setEnabled(n > 0 && !m_suggesting);
    m_bar->suggestAction->setVisible(identifying && m_advanced);
    m_bar->suggestAction->setEnabled(n > 0 && !m_suggesting);

    const qint64 cid = currentCaptureId();
    QString genus;
    if (const qint64 id = cid > 0 ? m_finder.folderGenusInatId(cid) : 0; id > 0) {
        QSqlQuery q(QSqlDatabase::database(m_db.connectionName(), false));
        q.prepare(QStringLiteral("SELECT name FROM taxon WHERE inat_id = ?"));
        q.addBindValue(id);
        if (q.exec() && q.next())
            genus = q.value(0).toString();
    }
    m_bar->genusAction->setText((genus.isEmpty() ? tr("Genus Only") : tr("Genus Only: %1").arg(genus))
                                + QStringLiteral("\tG"));
    m_bar->genusAction->setToolTip(genus.isEmpty() ? tr("The folder's name doesn't give a genus")
                                                   : tr("Name them only as far as the genus, for when the species "
                                                        "can't be told"));
    m_bar->genusAction->setEnabled(!genus.isEmpty() && n > 0);
    m_bar->placeAction->setEnabled(n > 0);

    const QString folder = currentPhoto().data(ReviewQueueModel::FolderPathRole).toString();
    const bool recursive = m_bar->subfoldersAction->isChecked();
    const int inFolder = cid <= 0 ? 0 : recursive ? m_queue->pendingUnderFolder(folder) : m_queue->pendingInFolder(currentFolderId());
    m_bar->folderInfo->setText(inFolder == 1 ? tr("1 photo to review here")
                                             : tr("%1 photos to review here").arg(inFolder));
    m_bar->applyAction->setEnabled(inFolder > 1 && named);
    m_bar->ignoreAction->setEnabled(currentFolderId() > 0);
    m_bar->organiseAction->setEnabled(!folder.isEmpty());
    updateTreeTaxonAction();
}

void ReviewPane::setSuggesting(bool running)
{
    m_suggesting = running;
    updateDecisionButtons();
}

void ReviewPane::setAdvanced(bool advanced)
{
    m_advanced = advanced;
    if (!advanced && m_identify) {
        m_identify->clear();
        m_identify->hide();
    }
    updateDecisionButtons();
}

void ReviewPane::rememberName(const Choice &choice)
{
    if (choice.inatId <= 0 || choice.name.isEmpty())
        return;
    m_recent.removeIf([&](const Choice &c) { return c.inatId == choice.inatId; });
    m_recent.prepend(choice);
    if (m_recent.size() > kRecentNames)
        m_recent.removeLast();
}

void ReviewPane::decideEach(const QList<qint64> &captureIds, const std::function<bool(qint64)> &decide)
{
    QList<qint64> decided;
    QList<match::DecisionSnapshot> before;
    for (qint64 cid : captureIds) {
        // Read just before deciding it: what Undo puts back.
        match::DecisionSnapshot snap = m_reviewer.snapshot(cid);
        if (decide(cid)) {
            decided << cid;
            before << std::move(snap);
        }
    }
    if (!decided.isEmpty())
        afterDecisions(decided, before);
}

int ReviewPane::differingGuesses(qint64 taxonInatId) const
{
    const QList<qint64> chosen = selectedCaptureIds();
    int differing = 0;
    for (int r = 0, n = visibleQueueCount(); r < n; ++r)
        for (const QModelIndex &p : m_queueGroup->photos(visibleQueueIndex(r)))
            if (p.data(ReviewQueueModel::GuessInatIdRole).toLongLong() != taxonInatId
                && chosen.contains(p.data(ReviewQueueModel::CaptureIdRole).toLongLong()))
                ++differing;
    return differing;
}

QList<KeySection> ReviewPane::keySections() const
{
    QList<KeyHint> deciding{
        {tr("C or Ctrl+Enter"), tr("Confirm: give the ticked photos the chosen name.")},
        {tr("R or Ctrl+Backspace"), tr("No match: they leave Review without a name.")},
        {tr("G or Ctrl+G"), tr("Genus only: the folder's genus.")},
        {tr("N or Ctrl+Shift+N"), tr("This folder is a place, not a species.")},
        {tr("S or Ctrl+→"), tr("Skip: leave them for later.")},
        {tr("U or Ctrl+Z"), tr("Undo the last decision, and the one before (up to 50).")},
    };
    if (m_advanced && m_makePanel)
        deciding.append({tr("I or Ctrl+Shift+I"), tr("Identify it with iNaturalist.")});
    deciding.append({{tr("1 to 6"), tr("Choose a name used lately (Needs Identifying).")},
                     {tr("X"), tr("Tick or untick the photo on show.")},
                     {tr("[ or ]"), tr("The previous or next group.")},
                     {tr("V or Space"), tr("Full size (a double-click too).")},
                     {QStringLiteral("/"), tr("Search for a taxon.")},
                     {tr("Esc"), tr("From the search, back to the queue.")}});
    const QList<KeyHint> more{
        {tr("↑ or ↓"), tr("The previous or next row.")},
        {tr("Shift or Ctrl-click"), tr("Select several: a decision covers them all.")},
        {tr("Click a heading"), tr("Select the whole group.")},
        {tr("F5"), tr("Refresh: photos renamed or moved away leave the list.")},
        {QStringLiteral("Ctrl+T"), tr("Use the taxon selected on the Reference Tree.")},
        {QStringLiteral("Ctrl+Shift+F"), tr("Apply the chosen taxon to the folder.")},
        {tr("Right-click"), tr("Every action for the photo, or the group.")},
    };
    return {{tr("Review: in the queue"), deciding}, {tr("Review: anywhere in it"), more}};
}

bool ReviewPane::queueKey(QKeyEvent *event)
{
    const Qt::KeyboardModifiers mods = event->modifiers() & ~Qt::KeypadModifier;
    if (event->key() == Qt::Key_Slash && !(mods & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
        m_bar->search->setFocus(Qt::ShortcutFocusReason);
        m_bar->search->selectAll();
        return true;
    }
    if (mods != Qt::NoModifier)
        return false;
    switch (event->key()) {
    case Qt::Key_C: confirm(); return true;
    case Qt::Key_R: reject(); return true;
    case Qt::Key_G: genusOnly(); return true;
    case Qt::Key_N: notATaxon(); return true;
    case Qt::Key_S: skip(); return true;
    case Qt::Key_U: undo(); return true;
    case Qt::Key_I:
        if (!m_advanced || !m_makePanel)
            return false;
        identifyCurrent();
        return true;
    case Qt::Key_X: m_strip->toggle(currentCaptureId()); return true;
    case Qt::Key_BracketLeft: moveGroup(-1); return true;
    case Qt::Key_BracketRight: moveGroup(1); return true;
    case Qt::Key_Up: moveRow(-1); return true;     // over the headings
    case Qt::Key_Down: moveRow(1); return true;
    case Qt::Key_1: case Qt::Key_2: case Qt::Key_3: case Qt::Key_4: case Qt::Key_5: case Qt::Key_6:
        return m_bar->chooseRecent(event->key() - Qt::Key_1);
    case Qt::Key_V:
    case Qt::Key_Space:
        openViewerAt(m_queueView->currentIndex());
        return true;
    default:
        return false;
    }
}

void ReviewPane::moveRow(int by)
{
    const int n = visibleQueueCount();
    if (n == 0)
        return;
    const QModelIndex cur = m_queueView->currentIndex();
    if (m_queueGroup->isGroup(cur)) {
        if (by > 0) {
            selectCapture(m_queueGroup->groupMembers(cur).value(0));
            return;
        }
        // Up from a heading: the last row of the group above.
        const QModelIndex above = m_queueGroup->index(cur.row() - 1, 0);
        if (above.isValid())
            selectCapture(m_queueGroup->groupMembers(above).last());
        return;
    }
    selectCapture(visibleQueueIndex(qBound(0, m_queueGroup->captureNumberOf(cur) + by, n - 1)));
}

void ReviewPane::moveGroup(int by)
{
    const QModelIndex cur = m_queueView->currentIndex();
    if (!cur.isValid())
        return;
    const QModelIndex parent = m_queueGroup->groupParentOf(cur);
    const QModelIndex to = m_queueGroup->index((parent.isValid() ? parent.row() : cur.row()) + by, 0);
    if (!to.isValid())
        return;
    selectCapture(m_queueGroup->groupMembers(to).value(0));
    m_queueView->scrollTo(to, QAbstractItemView::PositionAtTop);
}

bool ReviewPane::event(QEvent *event)
{
    // F5 is Refresh here, and Rescan Library (the window's) everywhere else.
    if (event->type() == QEvent::ShortcutOverride) {
        auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_F5 && key->modifiers() == Qt::NoModifier) {
            event->accept();
            return true;
        }
    }
    return QWidget::event(event);
}

void ReviewPane::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_F5 && event->modifiers() == Qt::NoModifier) {
        if (m_refreshButton->isEnabled())
            emit refreshRequested();
        return;
    }
    QWidget::keyPressEvent(event);
}

void ReviewPane::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    arrangePhotos();
    m_checkTimer->start();
}

void ReviewPane::arrangePhotos()
{
    const bool stacked = m_rightStack->width() < kSideBySide && height() > 620;
    m_photosLayout->setDirection(stacked ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
}

bool ReviewPane::eventFilter(QObject *watched, QEvent *event)
{
    // Single keys on the queue (they take over its type-ahead; the filter box does that).
    if (watched == m_queueView && event->type() == QEvent::KeyPress)
        return queueKey(static_cast<QKeyEvent *>(event)) || QWidget::eventFilter(watched, event);
    if ((watched == m_thumb || watched == m_refThumb) && event->type() == QEvent::Resize)
        QTimer::singleShot(0, this, &ReviewPane::rescalePhotos);   // the column moved
    if (watched == m_thumb && event->type() == QEvent::ContextMenu) {
        const QModelIndex cur = m_queueView->currentIndex();
        if (m_queueGroup->isGroup(cur))
            groupMenu(cur, static_cast<QContextMenuEvent *>(event)->globalPos());
        else if (cur.isValid())
            photoMenu(cur, static_cast<QContextMenuEvent *>(event)->globalPos());
        return true;
    }
    if (watched == m_thumb && event->type() == QEvent::MouseButtonDblClick) {
        openViewerAt(m_queueView->currentIndex());
        return true;
    }
    if (watched == m_refThumb && event->type() == QEvent::MouseButtonDblClick
        && m_refTaxonInatId > 0) {
        QDesktopServices::openUrl(
            QUrl(QStringLiteral("https://www.inaturalist.org/taxa/%1").arg(m_refTaxonInatId)));
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void ReviewPane::openViewerAt(const QModelIndex &groupIndex)
{
    if (!groupIndex.isValid())
        return;
    const qint64 targetId = groupIndex == m_queueView->currentIndex()
                                ? currentCaptureId()
                                : groupIndex.data(ReviewQueueModel::CaptureIdRole).toLongLong();

    QVector<ImageViewer::Item> items;
    QList<qint64> ids;
    int start = 0;
    QModelIndexList photos;
    for (int r = 0, rows = visibleQueueCount(); r < rows; ++r)
        photos << m_queueGroup->photos(visibleQueueIndex(r));
    for (const QModelIndex &idx : std::as_const(photos)) {
        ImageViewer::Item item;
        item.path = idx.data(ReviewQueueModel::PreviewPathRole).toString();
        item.caption = idx.data(ReviewQueueModel::BaseNameRole).toString();
        if (const QString guess = idx.data(ReviewQueueModel::GuessNameRole).toString();
            !guess.isEmpty()) {
            item.caption += QStringLiteral("  ·  ") + guess;
            // The details panel's name: the suggestion, said to be one.
            item.species = guess;
            item.commonName = tr("Suggested, not confirmed yet");
        }
        item.folder = idx.data(ReviewQueueModel::FolderPathRole).toString();
        if (item.path.isEmpty())
            continue;
        if (idx.data(ReviewQueueModel::CaptureIdRole).toLongLong() == targetId)
            start = items.size();
        item.canIdentify = m_makePanel && m_advanced;
        items.append(item);
        ids.append(idx.data(ReviewQueueModel::CaptureIdRole).toLongLong());
    }
    if (items.isEmpty())
        return;
    m_viewerCaptureIds = ids;
    // Where and when each was taken (for identifying), and its picture's
    // hash (for the strip): one query for them all.
    {
        QStringList idList;
        for (qint64 id : std::as_const(ids))
            idList << QString::number(id);
        QHash<qint64, int> at;
        for (int i = 0; i < ids.size(); ++i)
            at.insert(ids.at(i), i);
        QSqlQuery q(QSqlDatabase::database(m_db.connectionName(), false));
        q.setForwardOnly(true);
        if (q.exec(QStringLiteral("SELECT c.id, c.latitude, c.longitude, c.captured_on, "
                                  "  (SELECT r.content_hash FROM rendition r WHERE r.capture_id = c.id "
                                  "     ORDER BY (r.kind = 'raw'), r.id LIMIT 1) "
                                  "FROM capture c WHERE c.id IN (%1)")
                       .arg(idList.join(QLatin1Char(','))))) {
            while (q.next()) {
                ImageViewer::Item &item = items[at.value(q.value(0).toLongLong())];
                if (!q.value(1).isNull() && !q.value(2).isNull()) {
                    item.hasGps = true;
                    item.latitude = q.value(1).toDouble();
                    item.longitude = q.value(2).toDouble();
                }
                item.taken = QDate::fromString(q.value(3).toString().left(10), Qt::ISODate);
                item.hash = q.value(4).toString();
            }
        }
    }

    if (!m_viewer) {
        m_viewer = new ImageViewer(this);
        if (m_makePanel) {
            // I in the viewer: a suggestion picked is the decision for that photo.
            m_viewer->setIdentifyPanel(m_makePanel());
            connect(m_viewer, &ImageViewer::taxonChosen, this, [this](int index, const taxonomy::Taxon &taxon) {
                const qint64 cid = m_viewerCaptureIds.value(index);
                if (cid <= 0 || !editAllowed())
                    return;
                m_ensureKnown(taxon, [this, cid, taxon] {
                    rememberName({taxon.inatId, taxon.name, taxon.commonName, taxon.rank, {}, 0});
                    decideEach({cid}, [this, taxon](qint64 id) { return m_reviewer.confirm(id, taxon.inatId); });
                });
            });
        }
    }
    m_viewer->setItems(items, start);
    m_viewer->show();
    m_viewer->raise();
    m_viewer->activateWindow();
}

int ReviewPane::visibleQueueCount() const
{
    return m_queueGroup->captureCount();
}

QModelIndex ReviewPane::visibleQueueIndex(int row) const
{
    return m_queueGroup->captureAt(row);
}

QModelIndex ReviewPane::currentPhoto() const
{
    const QModelIndexList photos = m_queueGroup->photos(m_queueView->currentIndex());
    for (const QModelIndex &p : photos)
        if (p.data(ReviewQueueModel::CaptureIdRole).toLongLong() == m_shownId)
            return p;
    return photos.value(0);
}

qint64 ReviewPane::currentCaptureId() const
{
    return currentPhoto().data(ReviewQueueModel::CaptureIdRole).toLongLong();
}

int ReviewPane::currentFolderId() const
{
    return currentPhoto().data(ReviewQueueModel::FolderIdRole).toInt();
}

qint64 ReviewPane::chosenTaxonInatId() const
{
    return m_bar->chosen().inatId;
}

void ReviewPane::showCurrent()
{
    if (m_keepingPlace)
        return;   // it does this once, at the end
    updateBucketButtons();
    if (m_identify) {
        m_identify->clear();
        m_identify->hide();
    }
    m_bar->endSearch();
    syncStrip();

    const QModelIndex idx = currentPhoto();
    if (!idx.isValid()) {
        updateEmptyCard();
        m_rightStack->setCurrentIndex(0);
        m_captureName.clear();
        m_captureFolder.clear();
        m_capturePixmapSrc = QPixmap();
        m_thumb->setPixmap(QPixmap());
        m_bar->setChoices({}, 0);
        clearReferencePhoto();
        return;
    }
    m_rightStack->setCurrentIndex(1);

    const QString nameText = idx.data(ReviewQueueModel::NameTextRole).toString();
    const QString baseName = idx.data(ReviewQueueModel::BaseNameRole).toString();
    m_captureName = nameText.isEmpty() ? baseName : nameText;
    m_captureFolder = idx.data(ReviewQueueModel::FolderPathRole).toString();
    m_captureTaken.clear();
    m_captureWhere.clear();
    if (const QDateTime at = idx.data(ReviewQueueModel::CapturedAtRole).toDateTime(); at.isValid())
        m_captureTaken = QLocale().toString(at, QLocale::ShortFormat);
    else if (const QDate on = idx.data(ReviewQueueModel::CapturedOnRole).toDate(); on.isValid())
        m_captureTaken = QLocale().toString(on, QLocale::ShortFormat);
    {
        QSqlQuery q(QSqlDatabase::database(m_db.connectionName(), false));
        q.prepare(QStringLiteral("SELECT latitude, longitude FROM capture WHERE id = ?"));
        q.addBindValue(currentCaptureId());
        if (q.exec() && q.next() && !q.value(0).isNull() && !q.value(1).isNull())
            m_captureWhere = QStringLiteral("%1, %2").arg(q.value(0).toDouble(), 0, 'f', 5)
                                 .arg(q.value(1).toDouble(), 0, 'f', 5);
    }
    renderCaptureInfo();

    const QString path = idx.data(ReviewQueueModel::PreviewPathRole).toString();
    m_capturePixmapSrc = path.isEmpty()
                             ? QPixmap()
                             : m_thumbs.thumbnail({}, path, thumb::ThumbnailCache::kPreviewPx);
    m_thumb->setText(m_capturePixmapSrc.isNull() ? tr("(preview loading)") : QString());
    rescalePhotos();

    const bool identifying = m_queueProxy->bucket() == ReviewQueueFilterProxy::Bucket::NoCandidate;
    m_bar->setRecent(identifying ? m_recent : QList<Choice>());
    populateCandidates();
}

void ReviewPane::populateCandidates()
{
    const QModelIndex idx = currentPhoto();
    const qint64 guess = idx.data(ReviewQueueModel::GuessInatIdRole).toLongLong();
    QList<Choice> choices;
    for (const pl::match::TaxonCandidate &c : m_finder.forCapture(currentCaptureId()))
        choices << toChoice(c);
    // The guess first, among them or not (iNaturalist's isn't from the name).
    if (guess > 0) {
        Choice first{guess, idx.data(ReviewQueueModel::GuessNameRole).toString(),
                     idx.data(ReviewQueueModel::GuessCommonNameRole).toString(), {},
                     idx.data(ReviewQueueModel::SuggestedRole).toBool() ? tr("iNaturalist suggestion") : QString(),
                     idx.data(ReviewQueueModel::ConfidenceRole).toDouble()};
        for (const Choice &c : std::as_const(choices))
            if (c.inatId == guess)
                first = c;
        choices.removeIf([guess](const Choice &c) { return c.inatId == guess; });
        choices.prepend(first);
    }
    m_bar->setChoices(choices, guess);   // no guess: nothing chosen, so nothing confirmed by mistake
}

void ReviewPane::runSearch(const QString &text)
{
    QList<Choice> found;
    const bool searching = text.trimmed().size() >= 3;
    if (searching)
        for (const pl::match::TaxonCandidate &c : m_finder.search(text))
            found << toChoice(c);
    m_bar->setResults(found, searching);
}

void ReviewPane::rescalePhotos()
{
    auto fit = [](QLabel *lbl, const QPixmap &src) {
        if (src.isNull())
            return;
        const QSize t = lbl->contentsRect().size();
        if (t.width() < 8 || t.height() < 8)
            return;
        lbl->setPixmap((src.width() > t.width() || src.height() > t.height())
                           ? src.scaled(t, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                           : src);
    };
    fit(m_thumb, m_capturePixmapSrc);
    fit(m_refThumb, m_refPixmapSrc);
}

void ReviewPane::renderCaptureInfo()
{
    QStringList parts{m_captureName, m_captureTaken.isEmpty() ? tr("Date not known") : m_captureTaken};
    parts << QFileInfo(m_captureFolder).fileName();
    parts << (m_captureWhere.isEmpty() ? tr("No location") : m_captureWhere);
    m_photoInfo->setText(parts.join(QStringLiteral(" \u00B7 ")));
    m_photoInfo->setToolTip(m_captureFolder);
}

void ReviewPane::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    arrangePhotos();
    rescalePhotos();
}

void ReviewPane::clearReferencePhoto()
{
    m_refDebounce->stop();
    m_refColumn->hide();   // no name chosen: your photo has the room
    m_refTaxonInatId = 0;
    m_refPendingUrl.clear();
    m_refPixmapSrc = QPixmap();
    m_refThumb->setPixmap(QPixmap());
    m_refThumb->setText(tr("(no taxon selected)"));
    m_refPhotoTitle->setText(tr("iNaturalist reference"));
    m_refCaption->clear();
}

void ReviewPane::updateReferencePhoto()
{
    const qint64 inat = chosenTaxonInatId();
    if (inat <= 0) {
        clearReferencePhoto();
        return;
    }
    m_refColumn->show();
    if (inat == m_refTaxonInatId)
        return;   // already resolved for this taxon

    m_refTaxonInatId = inat;
    m_refPendingUrl.clear();
    m_refPixmapSrc = QPixmap();
    m_refThumb->setPixmap(QPixmap());
    m_refPhotoTitle->setText(tr("iNaturalist reference"));
    m_refCaption->clear();

    taxonomy::TaxonomyStore store(m_db.connectionName());
    const auto tp = store.taxonPhoto(inat);
    if (!tp.photoUrl.isEmpty()) {
        showRefPixmap(inat, tp.photoUrl, tp.name, tp.attribution);
        return;
    }
    if (m_refNoPhoto.contains(inat)) {
        m_refThumb->setText(tr("(no reference photo)"));
        return;
    }

    // Not cached locally — ask iNaturalist for this taxon's default photo.
    m_refThumb->setText(tr("loading…"));
    m_inat.fetchTaxon(inat, [this, inat](pl::net::Outcome<pl::net::TaxonDetail> out) {
        if (inat != m_refTaxonInatId)
            return;   // the user moved on
        const pl::taxonomy::Taxon &t = out.value.taxon;
        if (!out.ok() || t.photoUrl.isEmpty()) {
            if (out.ok())
                m_refNoPhoto.insert(inat);
            m_refPixmapSrc = QPixmap();
            m_refThumb->setPixmap(QPixmap());
            m_refThumb->setText(out.ok() ? tr("(no reference photo)")
                                         : tr("(couldn't reach iNaturalist)"));
            m_refCaption->clear();
            return;
        }
        taxonomy::TaxonomyStore(m_db.connectionName()).upsertTaxon(t);
        showRefPixmap(inat, t.photoUrl, t.name, t.photoAttribution);
    });
}

void ReviewPane::showRefPixmap(qint64 inatId, const QString &url, const QString &name,
                               const QString &attribution)
{
    if (inatId != m_refTaxonInatId)
        return;
    m_refPendingName = name;
    m_refPendingAttr = attribution;
    m_refPhotoTitle->setText(name.isEmpty() ? tr("iNaturalist reference")
                                            : tr("Reference — %1").arg(name));

    const QPixmap pm = m_photos.photo(url);
    if (pm.isNull()) {
        // Miss: PhotoCache is downloading it. onRefPhotoReady() finishes the job.
        m_refPendingUrl = url;
        m_refPixmapSrc = QPixmap();
        m_refThumb->setPixmap(QPixmap());
        m_refThumb->setText(tr("loading…"));
        m_refCaption->clear();
        return;
    }
    m_refPendingUrl.clear();
    m_refPixmapSrc = pm;
    m_refThumb->setText(QString());
    rescalePhotos();
    m_refCaption->setText(attribution);
}

void ReviewPane::onRefPhotoReady(const QString &url)
{
    if (m_refPendingUrl.isEmpty() || url != m_refPendingUrl)
        return;
    m_refPendingUrl.clear();

    // ready() fires on download failure too, so a still-null pixmap means it
    // could not be fetched — don't leave the label stuck on "loading…".
    const QPixmap pm = m_photos.photo(url);
    if (pm.isNull()) {
        m_refPixmapSrc = QPixmap();
        m_refThumb->setPixmap(QPixmap());
        m_refThumb->setText(tr("(couldn't load photo)"));
        m_refCaption->clear();
        return;
    }
    m_refPixmapSrc = pm;
    m_refThumb->setText(QString());
    rescalePhotos();
    m_refCaption->setText(m_refPendingAttr);
}

void ReviewPane::afterDecisions(const QList<qint64> &captureIds,
                                const QList<match::DecisionSnapshot> &before)
{
    m_undoStack.append(before);
    while (m_undoStack.size() > kUndoDepth)
        m_undoStack.removeFirst();
    updateUndoButton();
    m_sessionDecided += int(captureIds.size());
    int pos = m_queueGroup->captureNumberOf(m_queueView->currentIndex());
    // Several decided: carry on from the first of them in the list.
    const QSet<qint64> decided(captureIds.cbegin(), captureIds.cend());
    for (int r = 0, n = visibleQueueCount(); r < n && decided.size() > 1; ++r) {
        const QModelIndexList photos = m_queueGroup->photos(visibleQueueIndex(r));
        if (std::any_of(photos.cbegin(), photos.cend(), [&](const QModelIndex &p) {
                return decided.contains(p.data(ReviewQueueModel::CaptureIdRole).toLongLong());
            })) {
            pos = r;
            break;
        }
    }
    m_shownId = 0;
    // By id on the source; proxy + group model follow.
    m_keepingPlace = true;
    m_queue->dropCaptures(decided);
    m_keepingPlace = false;
    if (visibleQueueCount() > 0) {
        const int row = qBound(0, pos < 0 ? 0 : pos, visibleQueueCount() - 1);
        selectCapture(visibleQueueIndex(row));
    }
    showCurrent();
    emit queueChanged();
}

void ReviewPane::undo()
{
    if (!editAllowed())
        return;
    if (m_undoStack.isEmpty())
        return;
    const QList<match::DecisionSnapshot> entry = m_undoStack.takeLast();
    updateUndoButton();
    const int back = m_reviewer.restore(entry);
    if (back == 0) {
        if (!m_reviewer.error().isEmpty())
            qWarning().noquote() << "Couldn't undo the decision -" << m_reviewer.error();
        return;
    }
    m_sessionDecided = qMax(0, m_sessionDecided - back);
    const qint64 cid = entry.first().captureId;
    keepPlace([this] { m_queue->reload(); });
    if (const QModelIndex leaf = leafOf(cid); leaf.isValid()) {
        m_shownId = 0;
        selectCapture(leaf);
    }
    showCurrent();
    emit queueChanged();
}

void ReviewPane::updateUndoButton()
{
    const int n = int(m_undoStack.size());
    ReviewDecisionBar::setKeyed(m_bar->undo, n > 1 ? tr("&Undo (%1)").arg(n) : tr("&Undo"), QStringLiteral("U"));
    m_bar->undo->setEnabled(n > 0);
    m_bar->undo->setToolTip(
        n > 0 ? tr("Undo the last decision (U or Ctrl+Z): its photos go back as they were, with "
                   "the engine's guess. %1 can be undone, one at a time.").arg(n)
              : tr("Undo the last decision (U or Ctrl+Z)"));
}

void ReviewPane::setBucket(int bucket)
{
    m_shownId = 0;
    m_queueProxy->setBucket(ReviewQueueFilterProxy::Bucket(bucket));
    m_queueGroup->setGroupBy(ReviewQueueFilterProxy::Bucket(bucket) == ReviewQueueFilterProxy::Bucket::NoCandidate
                                 ? ReviewQueueGroupModel::GroupBy::FolderAndDate
                                 : ReviewQueueGroupModel::GroupBy::Guess);
    const QModelIndex cur = m_queueView->currentIndex();
    if ((!cur.isValid() || m_queueGroup->isGroup(cur)) && visibleQueueCount() > 0)
        selectCapture(visibleQueueIndex(0));
    showCurrent();
}

void ReviewPane::setNextStepActions(const QList<QAction *> &actions)
{
    for (QPushButton *b : std::as_const(m_nextStepButtons))
        delete b;
    m_nextStepButtons.clear();
    QWidget *card = m_emptyTitle->parentWidget();
    for (QAction *action : actions) {
        auto *button = new QPushButton(card);
        button->setAutoDefault(false);
        button->setProperty("nextStep", true);
        const auto follow = [button, action] {
            QString text = action->text();
            text.replace(QStringLiteral("&&"), QStringLiteral("\x01")).remove(QLatin1Char('&'));
            text.replace(QStringLiteral("\x01"), QStringLiteral("&&"));
            button->setText(text);
            button->setToolTip(action->toolTip());
            button->setEnabled(action->isEnabled());
        };
        follow();
        connect(action, &QAction::changed, button, follow);
        connect(button, &QPushButton::clicked, action, &QAction::trigger);
        m_emptyButtons->insertWidget(m_emptyButtons->count() - 1, button);   // before the stretch
        m_nextStepButtons << button;
    }
    updateEmptyCard();
}

void ReviewPane::updateEmptyCard()
{
    const bool identifying = m_queueProxy->bucket() == ReviewQueueFilterProxy::Bucket::NoCandidate;
    const int total = m_queue->queueCount();
    const int noCandidate = m_queue->noCandidateCount();
    const bool none = total == 0;
    const bool filtered = !none && !m_photoFilter->text().isEmpty();
    const int other = identifying ? total - noCandidate : noCandidate;
    if (none) {
        m_emptyTitle->setText(tr("Nothing to review"));
        m_emptyText->setText(
            m_sessionDecided > 0
                ? tr("You decided %1 this session, and every photo is decided. New photos join the "
                     "queue once they're in the library and matched.").arg(photosText(m_sessionDecided))
                : tr("Every photo is decided. New photos join the queue once they're in the library and "
                     "matched."));
    } else if (filtered) {
        m_emptyTitle->setText(tr("No photos match the filter"));
        m_emptyText->setText(tr("Nothing under %1 matches \u201C%2\u201D.")
                                 .arg(identifying ? tr("Needs Identifying") : tr("To Confirm"),
                                      m_photoFilter->text()));
    } else if (identifying) {
        m_emptyTitle->setText(tr("No photos need identifying"));
        m_emptyText->setText(tr("Every photo left has a guess, waiting under To Confirm."));
    } else {
        m_emptyTitle->setText(tr("No guesses left to confirm"));
        m_emptyText->setText(tr("The photos left have no guess: they're under Needs Identifying, to name "
                                "here or in Organise."));
    }
    m_clearFilterButton->setVisible(filtered);
    m_otherBucketButton->setVisible(!none && !filtered && other > 0);
    m_otherBucketButton->setText(identifying ? tr("Show To Confirm (%1)").arg(other)
                                             : tr("Show Needs Identifying (%1)").arg(other));
    for (QPushButton *b : std::as_const(m_nextStepButtons))
        b->setVisible(none);
}

void ReviewPane::updateProgress()
{
    const int left = m_queue->queueCount();
    m_progressText->setText(m_sessionDecided > 0 ? tr("%1 decided this session \u00B7 %2 left").arg(m_sessionDecided).arg(left)
                            : left > 0           ? tr("%1 left to review").arg(photosText(left))
                                                 : tr("Nothing left to review"));
    m_progressBar->setRange(0, qMax(1, m_sessionDecided + left));
    m_progressBar->setValue(m_sessionDecided);
}

void ReviewPane::updateBucketButtons()
{
    updateProgress();
    const int total = m_queue->queueCount();
    const int noCandidate = m_queue->noCandidateCount();
    m_bucketConfirmButton->setText(tr("To Confirm (%1)").arg(total - noCandidate));
    m_bucketIdentifyButton->setText(tr("Needs Identifying (%1)").arg(noCandidate));
}

void ReviewPane::setIdentify(std::function<IdentifyPanel *()> makePanel, EnsureKnown ensureKnown)
{
    m_makePanel = std::move(makePanel);
    m_ensureKnown = std::move(ensureKnown);
    m_identify = m_makePanel();
    m_identify->setParent(this);
    m_identify->hide();
    m_bar->insertPanel(m_identify);
    connect(m_identify, &IdentifyPanel::chosen, this, [this](const taxonomy::Taxon &taxon) {
        useIdentified(currentCaptureId(), taxon);
    });
    updateDecisionButtons();
}

pl::inat::IdentifyRequest ReviewPane::identifyRequest(qint64 captureId, const QString &path) const
{
    pl::inat::IdentifyRequest request;
    request.key = path;
    request.path = path;
    QSqlQuery q(QSqlDatabase::database(m_db.connectionName(), false));
    q.prepare(QStringLiteral("SELECT latitude, longitude, captured_on FROM capture WHERE id = ?"));
    q.addBindValue(captureId);
    if (q.exec() && q.next()) {
        if (!q.value(0).isNull() && !q.value(1).isNull())
            request.lonLat = QPointF(q.value(1).toDouble(), q.value(0).toDouble());
        if (const QDate d = QDate::fromString(q.value(2).toString().left(10), Qt::ISODate); d.isValid())
            request.date = d;
    }
    return request;
}

void ReviewPane::identifyCurrent()
{
    const QModelIndex idx = currentPhoto();
    const qint64 cid = currentCaptureId();
    if (!m_identify || !m_advanced || cid <= 0 || !idx.isValid())
        return;
    const QString path = idx.data(ReviewQueueModel::PreviewPathRole).toString();
    if (path.isEmpty())
        return;
    m_identify->show();
    m_identify->identify(identifyRequest(cid, path));
}

void ReviewPane::useIdentified(qint64 captureId, const taxonomy::Taxon &taxon)
{
    if (captureId <= 0 || !editAllowed())
        return;
    m_ensureKnown(taxon, [this, captureId, taxon] {
        if (captureId != currentCaptureId())
            return;   // moved on meanwhile
        m_bar->choose({taxon.inatId, taxon.name, taxon.commonName, taxon.rank, tr("iNaturalist suggestion"), 0});
        m_bar->confirm->setFocus();
    });
}

void ReviewPane::confirm()
{
    if (!editAllowed())
        return;
    const QList<qint64> ids = selectedCaptureIds();
    const qint64 taxon = chosenTaxonInatId();
    if (ids.isEmpty() || taxon <= 0)
        return;
    const Choice choice = m_bar->chosen();
    rememberName(choice);
    // Several at once: no question first -- it's done, and the notice offers Undo.
    const int differing = ids.size() > 1 && taxon > 0 ? differingGuesses(taxon) : 0;
    const QString name = choice.name;
    const int depth = int(m_undoStack.size());
    decideEach(ids, [this, taxon](qint64 cid) { return m_reviewer.confirm(cid, taxon); });
    if (!m_notices || ids.size() < 2 || m_undoStack.size() == depth)
        return;
    const int confirmed = int(m_undoStack.last().size());
    Notice n;
    n.key = QStringLiteral("review-confirm");
    n.timeoutMs = 10000;
    n.text = tr("Confirmed %1 as %2.").arg(photosText(confirmed), name);
    if (differing > 0)
        n.text += QLatin1Char(' ') + tr("%n of them had a different guess, or none.", nullptr, differing);
    // Undo while it's still the last decision: later ones come off first, with U.
    n.actions = {{tr("Undo"), [self = QPointer<ReviewPane>(this), entry = int(m_undoStack.size())] {
                      if (self && self->m_undoStack.size() == entry)
                          self->undo();
                  }}};
    m_notices->post(n);
}

void ReviewPane::setTreeTaxon(qint64 inatId, const QString &name)
{
    m_treeTaxonInatId = inatId;
    m_treeTaxonName = name;
    updateTreeTaxonAction();
}

void ReviewPane::updateTreeTaxonAction()
{
    const bool haveTaxon = m_treeTaxonInatId > 0;
    m_bar->treeAction->setText((haveTaxon && !m_treeTaxonName.isEmpty()
                                    ? tr("Use the Tree's Selected Name: %1")
                                          .arg(QString(m_treeTaxonName).replace(QLatin1Char('&'), QStringLiteral("&&")))
                                    : tr("Use the Tree's Selected Name"))
                               + QStringLiteral("\tCtrl+T"));
    m_bar->treeAction->setToolTip(tr("Confirm these photos as the taxon selected in the Reference Trees panel (F9 "
                                     "shows it)"));
    m_bar->treeAction->setEnabled(haveTaxon && !selectedCaptureIds().isEmpty());
}

void ReviewPane::useTreeTaxon()
{
    if (!editAllowed())
        return;
    const QList<qint64> ids = selectedCaptureIds();
    const qint64 taxon = m_treeTaxonInatId;
    if (ids.isEmpty() || taxon <= 0)
        return;
    rememberName({taxon, m_treeTaxonName, {}, {}, {}, 0});
    decideEach(ids, [this, taxon](qint64 cid) { return m_reviewer.confirm(cid, taxon); });
}

void ReviewPane::reject()
{
    if (!editAllowed())
        return;
    decideEach(selectedCaptureIds(), [this](qint64 cid) { return m_reviewer.reject(cid); });
}

void ReviewPane::genusOnly()
{
    if (!editAllowed())
        return;
    decideEach(selectedCaptureIds(), [this](qint64 cid) {
        const qint64 genus = m_finder.folderGenusInatId(cid);
        return genus > 0 && m_reviewer.setGenusOnly(cid, genus);
    });
}

void ReviewPane::notATaxon()
{
    if (!editAllowed())
        return;
    decideEach(selectedCaptureIds(), [this](qint64 cid) { return m_reviewer.markNotATaxon(cid, true); });
}

void ReviewPane::skip()
{
    const int n = visibleQueueCount();
    if (n < 2)
        return;
    const int pos = m_queueGroup->captureNumberOf(m_queueView->currentIndex());
    selectCapture(visibleQueueIndex(((pos < 0 ? 0 : pos) + 1) % n));
}

void ReviewPane::applyToFolder()
{
    if (!editAllowed())
        return;
    const int folderId = currentFolderId();
    const qint64 taxon = chosenTaxonInatId();
    if (folderId <= 0 || taxon <= 0)
        return;

    const bool recursive = m_bar->subfoldersAction->isChecked();
    const QModelIndex idx = currentPhoto();
    const QString folder = idx.data(ReviewQueueModel::FolderPathRole).toString();
    const int pending = recursive ? m_queue->pendingUnderFolder(folder)
                                  : m_queue->pendingInFolder(folderId);
    Confirm c;
    c.title = tr("Apply to Folder");
    c.text = recursive ? tr("Name %1 in \"%2\" and its subfolders %3?")
                             .arg(photosText(pending), folder, m_bar->chosen().label())
                       : tr("Name %1 in \"%2\" %3?").arg(photosText(pending), folder, m_bar->chosen().label());
    c.detail = tr("This can't be undone.");
    c.accept = tr("Apply to %1").arg(photosText(pending));
    c.risky = true;
    if (!ConfirmDialog::ask(this, c))
        return;

    const int changed = m_reviewer.applyTaxonToFolder(folderId, taxon, recursive, true);
    if (changed <= 0)
        return;
    m_sessionDecided += changed;

    keepPlace([this] { m_queue->reload(); });
    emit queueChanged();
}

void ReviewPane::ignoreFolder()
{
    if (!editAllowed())
        return;
    const int folderId = currentFolderId();
    if (folderId <= 0)
        return;

    const QModelIndex idx = currentPhoto();
    const QString folder = idx.data(ReviewQueueModel::FolderPathRole).toString();
    const int pending = m_queue->pendingUnderFolder(folder);
    Confirm c;
    c.title = tr("Ignore Folder");
    c.text = tr("Mark \"%1\" and its subfolders as not-a-taxon?").arg(folder);
    c.detail = tr("Leaving Review: %1. This can't be undone.").arg(photosText(pending));
    c.accept = tr("Ignore Folder");
    c.risky = true;
    if (!ConfirmDialog::ask(this, c))
        return;

    const int ignored = m_reviewer.ignoreFolderTree(folderId);
    if (ignored <= 0)
        return;
    m_sessionDecided += ignored;

    keepPlace([this] { m_queue->reload(); });
    emit queueChanged();
}

void ReviewPane::setReadOnly(bool readOnly)
{
    m_readOnly = readOnly;
}

bool ReviewPane::editAllowed()
{
    if (!m_readOnly)
        return true;
    emit editRequested();
    return false;
}

} // namespace pl
