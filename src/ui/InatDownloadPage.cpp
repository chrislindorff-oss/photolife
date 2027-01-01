#include "ui/InatDownloadPage.h"

#include "app/Application.h"
#include "inat/InatDownloadModel.h"
#include "inat/InatImportService.h"
#include "inat/InatObservationFetcher.h"
#include "db/Database.h"
#include "net/PhotoCache.h"
#include "taxonomy/TaxonomyStore.h"
#include "ui/InatToolsView.h"
#include "ui/InatScopeWidgets.h"
#include "ui/ConfirmDialog.h"
#include "ui/LibraryMatchView.h"
#include "ui/EmptyCard.h"
#include "ui/InatObservationPanel.h"
#include "ui/ReferencePhotoDialog.h"
#include "ui/RunStrip.h"
#include "ui/TabHeader.h"
#include "ui/Theme.h"
#include "ui/ThemeTokens.h"

#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QLocale>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QSortFilterProxyModel>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <limits>
#include <utility>

namespace pl {
namespace {

// How long the library must be quiet before the results are compared again:
// many changes in a row make one comparison.
constexpr int kSettleMs = 500;

// "1 photo", "6 photos".
QString counted(int n, const QString &one, const QString &many)
{
    return n == 1 ? one : many.arg(QLocale().toString(n));
}

// The label's species: an unidentified photo is neither.
bool isNewSpecies(const QModelIndex &index)
{
    using M = inat::InatDownloadModel;
    return index.data(M::PresenceCheckedRole).toBool() && index.data(M::TaxonInatIdRole).toLongLong() > 0
           && !index.data(M::InLibraryRole).toBool();
}
bool isInNoTree(const QModelIndex &index)
{
    using M = inat::InatDownloadModel;
    return index.data(M::PresenceCheckedRole).toBool() && index.data(M::TaxonInatIdRole).toLongLong() > 0
           && !index.data(M::InAnyTreeRole).toBool();
}

// Draws the same border/caption look as CaptureDelegate, for the iNaturalist
// download grid's InatDownloadModel rows. A separate class rather than reuse:
// CaptureDelegate reads model::CaptureListModel-specific roles (status,
// best-shot, badges) whose numeric values collide with unrelated
// InatDownloadModel roles (e.g. MatchStatusRole == HasGpsRole == UserRole+7),
// so calling it against this model would paint bogus status dots. The
// "faded" look for likely-duplicate candidates is already baked into the
// decoration pixmap itself (InatDownloadModel::dimmed()), so no extra
// painting is needed for that here.
class InatCandidateDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

protected:
    void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override
    {
        QStyledItemDelegate::initStyleOption(option, index);
        option->text.clear();
        option->icon = QIcon();
    }

public:
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        // Room for name, common name and date on every one: the grid takes
        // the first photo's size for all of them.
        Q_UNUSED(index);
        constexpr int lines = 3;
        return QSize(option.decorationSize.width() + 20,
                    option.decorationSize.height() + 20 + lines * 16);
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        const pl::ThemeColors &theme = pl::themeColors(pl::currentThemeVariant());
        const bool selected = option.state & QStyle::State_Selected;

        painter->fillRect(option.rect, option.palette.color(QPalette::Base));
        if (selected) {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(Qt::NoPen);
            painter->setBrush(theme.selectedRow);
            painter->drawRoundedRect(option.rect.adjusted(1, 1, -2, -2), theme.radius, theme.radius);
            painter->restore();
        }

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(QPen(selected ? theme.primaryAccent : theme.border, selected ? 2 : 1));
        painter->setBrush(Qt::NoBrush);
        painter->drawRoundedRect(option.rect.adjusted(1, 1, -2, -2), theme.radius, theme.radius);
        painter->restore();

        const QIcon icon = index.data(Qt::DecorationRole).value<QIcon>();
        const QRect decoBox(option.rect.left() + (option.rect.width() - option.decorationSize.width()) / 2,
                            option.rect.top(), option.decorationSize.width(),
                            option.decorationSize.height());
        QRect imageRect = decoBox;
        if (!icon.isNull()) {
            const QSize native = icon.availableSizes().value(0, option.decorationSize);
            const QSize fitted = native.scaled(option.decorationSize, Qt::KeepAspectRatio);
            imageRect = QRect(QPoint(0, 0), fitted);
            imageRect.moveCenter(decoBox.center());
            painter->drawPixmap(imageRect, icon.pixmap(native));
        }
        const int imageBottom = imageRect.bottom();

        // What's known about it, in words, over the top of the thumbnail (at
        // full strength even when the photo is faded); a second line when
        // they don't fit on one.
        QList<std::pair<QString, QColor>> badges;
        if (index.data(inat::InatDownloadModel::AlreadyDownloadedRole).toBool())
            badges.append({InatDownloadPage::tr("In library"), theme.statusOk});
        else if (index.data(inat::InatDownloadModel::LikelyDuplicateRole).toBool())
            badges.append({InatDownloadPage::tr("May be in library"), theme.statusWarn});
        else if (index.data(inat::InatDownloadModel::PresenceCheckedRole).toBool())
            badges.append({InatDownloadPage::tr("New image \u2013 not in library"), theme.accent});
        if (isInNoTree(index))
            badges.append({InatDownloadPage::tr("No tree"), theme.textMuted});
        if (!badges.isEmpty()) {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            QFont font = painter->font();
            font.setPointSizeF(8 * theme.fontScale);   // grows with the text size
            font.setBold(true);
            painter->setFont(font);
            const QFontMetrics fm(font);
            const int padH = 6, gap = 4, oneLine = fm.height() + 3;
            const int left = imageRect.left() + 4, room = decoBox.right() - left;
            int x = left, y = imageRect.top() + 4, rowH = 0;
            for (const auto &[text, color] : badges) {
                // Large text: a long label takes two lines rather than being cut off.
                const QRect words = fm.boundingRect(QRect(0, 0, room - padH * 2, 200),
                                                    Qt::AlignCenter | Qt::TextWordWrap, text);
                const int width = std::min(room, words.width() + padH * 2 + 1), height = words.height() + 3;
                if (x > left && x + width > decoBox.right()) {
                    x = left;
                    y += rowH + gap;
                    rowH = 0;
                }
                const QRect pill(x, y, width, height);
                painter->setPen(Qt::NoPen);
                painter->setBrush(color);
                painter->drawRoundedRect(pill, oneLine / 2.0, oneLine / 2.0);
                painter->setPen(theme::readableOn(color));
                painter->drawText(pill, Qt::AlignCenter | Qt::TextWordWrap, text);
                x += width + gap;
                rowH = std::max(rowH, height);
            }
            painter->restore();
        }

        const QString caption = index.data(Qt::DisplayRole).toString();
        if (!caption.isEmpty()) {
            QFont font = painter->font();
            if (font.pointSize() > 0)
                font.setPointSize(qMax(1, font.pointSize() - 1));
            else
                font.setPixelSize(qMax(1, font.pixelSize() - 1));
            QFontMetrics fm(font);
            const int lineH = 16;
            const int top = imageBottom + 4;
            const QRect textArea(option.rect.left() + 4, top, option.rect.width() - 8,
                                 option.rect.bottom() - top);

            painter->save();
            painter->setFont(font);
            painter->setPen(option.palette.color(QPalette::Text));
            int y = textArea.top();
            for (const QString &line : caption.split(QLatin1Char('\n'))) {
                const QString elided = fm.elidedText(line, Qt::ElideRight, textArea.width());
                painter->drawText(QRect(textArea.left(), y, textArea.width(), lineH),
                                  Qt::AlignHCenter | Qt::AlignVCenter, elided);
                y += lineH;
            }
            painter->restore();
        }
    }
};

} // namespace

// A QSortFilterProxyModel that additionally hides InatDownloadModel rows
// flagged LikelyDuplicateRole when hideFaded is on, layered on top of the
// base class's own name-substring filtering.
class InatFilterProxyModel : public QSortFilterProxyModel
{
public:
    using QSortFilterProxyModel::QSortFilterProxyModel;

    void setHideFaded(bool hide)
    {
        if (m_hideFaded == hide)
            return;
        m_hideFaded = hide;
        invalidateFilter();
    }

    // Rows of the page's Show combo.
    enum Presence { AllPresence, NewToLibrary, NotInAnyTree, NewOrNotInTree };
    void setPresenceFilter(int presence)
    {
        if (m_presence == presence)
            return;
        m_presence = presence;
        invalidateFilter();
    }

protected:
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override
    {
        if (!QSortFilterProxyModel::filterAcceptsRow(row, parent))
            return false;
        const QModelIndex idx = sourceModel()->index(row, 0, parent);
        if (m_hideFaded && idx.data(inat::InatDownloadModel::LikelyDuplicateRole).toBool())
            return false;
        if (m_presence != AllPresence
            && idx.data(inat::InatDownloadModel::PresenceCheckedRole).toBool()) {
            const bool isNew = isNewSpecies(idx);
            const bool noTree = isInNoTree(idx);
            if ((m_presence == NewToLibrary && !isNew) || (m_presence == NotInAnyTree && !noTree)
                || (m_presence == NewOrNotInTree && !isNew && !noTree))
                return false;
        }
        return true;
    }

private:
    bool m_hideFaded = false;
    int m_presence = AllPresence;
};

InatDownloadPage::InatDownloadPage(Application &app, InatAccountBar &account, QWidget *parent)
    : InatTabPage(tr("Filter by species name…"), parent), m_app(app), m_account(account)
{
    m_fetcher = new inat::InatObservationFetcher(m_app.inat(), this);
    m_model = new inat::InatDownloadModel(m_app.photoCache(), m_app.taxonomyStore(), this);
    m_proxy = new InatFilterProxyModel(this);
    m_proxy->setSourceModel(m_model);
    m_proxy->setFilterRole(inat::InatDownloadModel::NameRole);
    m_proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);
    m_proxy->setDynamicSortFilter(true);
    m_proxy->setSortRole(inat::InatDownloadModel::NameRole);

    // ---- What to look for: the query strip.
    m_treeCombo = new ReferenceTreeCombo(QString(), this);
    m_treeCombo->setToolTip(
        tr("The reference tree whose species and locality the search can be limited to. "
           "Follows the tree selected in the Reference Trees panel until you pick one here."));
    connect(m_treeCombo, &QComboBox::currentIndexChanged, this,
            [this] { updateLocalityEnabled(); });

    m_scopeCombo = new QComboBox(this);
    m_scopeCombo->addItem(tr("Species in this tree"));
    m_scopeCombo->addItem(tr("All my observations"));
    m_scopeCombo->setToolTip(
        tr("\"All my observations\" isn't limited to the tree's species — use it with Show: "
           "\"Species new to library\" / \"Not in any tree\" to find taxa you don't have yet. "
           "\"Tree's locality\" still applies to both."));

    auto *restrict = new QToolButton(this);
    restrict->setText(tr("Tree's locality"));
    restrict->setCheckable(true);
    restrict->setChecked(true);
    restrict->setProperty("toggle", true);
    restrict->setToolTip(
        tr("On: only observations within the chosen reference tree's own locality "
           "count — a species that also occurs elsewhere won't pull in observations from "
           "outside the tree's region. Trees with no locality set search worldwide either way."));
    m_restrictToLocality = restrict;

    m_searchButton = new QPushButton(tr("Search iNaturalist"), this);
    m_searchButton->setDefault(true);
    m_searchButton->setToolTip(
        tr("A search covers every species in the tree one at a time; a prolific observer or a broad "
           "tree can mean a lot of iNaturalist pages. Stop it if it's taking too long."));
    connect(m_searchButton, &QPushButton::clicked, this, &InatDownloadPage::search);

    QHBoxLayout *row = addQueryRow();
    row->addWidget(new QLabel(tr("Tree:"), this));
    row->addWidget(m_treeCombo, 1);
    row->addWidget(m_scopeCombo);
    row->addWidget(m_restrictToLocality);
    row->addWidget(m_searchButton);
    m_taxonLimit = new TaxonLimitRow(m_app.inat(), this);
    addQueryRow()->addWidget(m_taxonLimit, 1);

    // ---- The header: the count, the filter, the chips.
    m_filterEdit = header()->filter();
    connect(m_filterEdit, &QLineEdit::textChanged, this,
            [this](const QString &text) { m_proxy->setFilterFixedString(text); });

    m_hideFaded = header()->addToggle(tr("Hide faded"),
                                      tr("Hide the photos labelled In library or May be in library."), false);
    connect(m_hideFaded, &QAbstractButton::toggled, this, [this](bool on) { m_proxy->setHideFaded(on); });

    m_presenceCombo = new QComboBox(this);
    m_presenceCombo->addItem(tr("Show: all"), int(InatFilterProxyModel::AllPresence));
    m_presenceCombo->addItem(tr("Show: species new to library"), int(InatFilterProxyModel::NewToLibrary));
    m_presenceCombo->addItem(tr("Show: not in any tree"), int(InatFilterProxyModel::NotInAnyTree));
    m_presenceCombo->addItem(tr("Show: species new to library, or in no tree"),
                             int(InatFilterProxyModel::NewOrNotInTree));
    m_presenceCombo->setToolTip(tr("Species new to library: you have no photos of the species at all, matched or "
                                   "named in a file name. Not in any tree: it isn't in any reference tree."));
    connect(m_presenceCombo, &QComboBox::currentIndexChanged, this, [this](int i) {
        m_proxy->setPresenceFilter(m_presenceCombo->itemData(i).toInt());
    });
    header()->addWidget(m_presenceCombo);

    m_sortCombo = new QComboBox(this);
    m_sortCombo->addItem(tr("Name (A → Z)"), int(Qt::AscendingOrder));
    m_sortCombo->addItem(tr("Name (Z → A)"), int(Qt::DescendingOrder));
    connect(m_sortCombo, &QComboBox::currentIndexChanged, this, [this](int i) {
        m_proxy->sort(0, Qt::SortOrder(m_sortCombo->itemData(i).toInt()));
    });
    header()->addWidget(m_sortCombo);

    // ---- What's in the library already: the line above the photos.
    m_presence = new QWidget(this);
    m_presence->setObjectName(QStringLiteral("inatPresence"));
    m_presenceTotals = new QLabel(m_presence);
    m_presenceTotals->setObjectName(QStringLiteral("inatPresenceTotals"));
    m_presenceTotals->setWordWrap(true);
    m_presenceNews = new QLabel(m_presence);
    m_presenceNews->setObjectName(QStringLiteral("inatPresenceNews"));
    m_presenceNews->setWordWrap(true);
    m_checkButton = new QPushButton(tr("Check Again"), m_presence);
    m_checkButton->setObjectName(QStringLiteral("inatCheckAgain"));
    m_checkButton->setToolTip(tr("Compares these results with your library and reference trees again. This happens by "
                                 "itself when either changes. Doesn't contact iNaturalist."));
    connect(m_checkButton, &QPushButton::clicked, this, [this] { checkAgainstLibrary(Check::Asked); });
    auto *lines = new QVBoxLayout;
    lines->setSpacing(2);
    lines->addWidget(m_presenceTotals);
    lines->addWidget(m_presenceNews);
    auto *presenceRow = new QHBoxLayout(m_presence);
    presenceRow->setContentsMargins(8, 4, 8, 4);
    presenceRow->addLayout(lines, 1);
    presenceRow->addWidget(m_checkButton, 0, Qt::AlignVCenter);
    addNote(m_presence);
    m_checkSoon = new QTimer(this);
    m_checkSoon->setSingleShot(true);
    connect(m_checkSoon, &QTimer::timeout, this, [this] { checkAgainstLibrary(Check::Automatic); });

    // ---- The photos.
    m_grid = new QListView(this);
    m_grid->setModel(m_proxy);
    m_grid->setViewMode(QListView::IconMode);
    m_grid->setResizeMode(QListView::Adjust);
    m_grid->setMovement(QListView::Static);
    m_grid->setUniformItemSizes(true);
    m_grid->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_grid->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_grid->setIconSize(QSize(192, 192));
    // Tall enough for the delegate's three caption lines (name, common name,
    // date) under the 192 px thumbnail -- see InatCandidateDelegate::sizeHint().
    m_grid->setGridSize(QSize(212, 264));
    m_grid->setWordWrap(true);
    m_grid->setSpacing(6);
    m_grid->setItemDelegate(new InatCandidateDelegate(m_grid));
    setList(m_grid, m_grid);

    // ---- The panel: the photo selected, and what to do with the selection.
    m_panel = new InatObservationPanel(&m_app.photoCache(), nullptr, this);
    const auto button = [this](const QString &text, const QString &tip) {
        auto *b = new QPushButton(text, this);
        b->setToolTip(tip);
        return b;
    };
    m_downloadButton = button(tr("Download Selected…"),
                              tr("Download the selected photos into your library, and match them. (D)"));
    connect(m_downloadButton, &QPushButton::clicked, this, &InatDownloadPage::requestDownload);
    m_selectAllButton = button(tr("Select All"),
                               tr("Selects every photo shown except the faded ones — those look like something "
                                  "already in your library. Click a faded photo directly to include it. (A)"));
    connect(m_selectAllButton, &QPushButton::clicked, this, &InatDownloadPage::selectAll);
    m_largerButton = button(tr("View Larger"), tr("The photo, larger. (Space)"));
    connect(m_largerButton, &QPushButton::clicked, this, &InatDownloadPage::viewLarger);
    m_openButton = button(tr("Open on iNaturalist"), tr("The observation's page, in your browser. (O)"));
    connect(m_openButton, &QPushButton::clicked, this, &InatDownloadPage::openOnInat);
    m_sameButton = button(tr("Same Photo"), tr("They're the same photo: yours is linked to it, so it isn't offered "
                                               "again, and Upload won't send it. (S)"));
    connect(m_sameButton, &QPushButton::clicked, this, &InatDownloadPage::samePhoto);
    m_differentButton = button(tr("Different"), tr("None of the library photos it may be is this one: it's a new image. "
                                                   "Remembered, so they aren't suggested again. (F)"));
    connect(m_differentButton, &QPushButton::clicked, this, &InatDownloadPage::differentPhotos);
    m_undoButton = button(tr("Undo"), tr("Take back what you said about the selected photos."));
    connect(m_undoButton, &QPushButton::clicked, this, &InatDownloadPage::undoAnswers);
    m_match = new LibraryMatchView(m_app.photoCache(), m_app.thumbnails(), m_app.database().connectionName(), false,
                                   m_panel);
    m_match->hide();
    connect(m_match, &LibraryMatchView::enlargeRequested, this, &InatDownloadPage::compareLarger);
    // Above the details, so it can be answered without scrolling.
    auto *compare = new QWidget(this);
    auto *compareLayout = new QVBoxLayout(compare);
    compareLayout->setContentsMargins(0, 6, 0, 0);
    compareLayout->setSpacing(6);
    compareLayout->addWidget(m_match);
    auto *answers = new QHBoxLayout;
    answers->setSpacing(4);
    for (QPushButton *b : {m_sameButton, m_differentButton, m_undoButton}) {
        b->setFocusPolicy(Qt::NoFocus);   // the keys stay with the list
        b->setAutoDefault(false);
        answers->addWidget(b);
    }
    compareLayout->addLayout(answers);
    m_panel->addLead(compare);
    m_panel->addActions({{m_downloadButton}, {m_selectAllButton, m_largerButton}, {m_openButton}},
                        {{{QStringLiteral("S"), tr("same photo")}, {QStringLiteral("F"), tr("different")}},
                         {{QStringLiteral("D"), tr("download")}, {QStringLiteral("A"), tr("all")}},
                         {{tr("Space"), tr("larger")}, {QStringLiteral("O"), tr("iNaturalist")}},
                         {{QStringLiteral("/"), tr("filter")}, {QStringLiteral("P"), tr("panel")}}},
                        tr("Single keys work while the photos have the keyboard. ? lists them all."));
    setPanel(m_panel);

    setKeys({
        {Qt::Key_D, QStringLiteral("D"), tr("Download the selected photos."), [this] { requestDownload(); }},
        {Qt::Key_A, QStringLiteral("A"), tr("Select every photo but the faded ones."), [this] { selectAll(); }},
        {Qt::Key_S, QStringLiteral("S"), tr("It's the same photo as yours."), [this] { samePhoto(); }},
        {Qt::Key_F, QStringLiteral("F"), tr("It's different from yours."), [this] { differentPhotos(); }},
        {Qt::Key_Space, tr("Space"), tr("The photo, larger (beside yours, when it may be in your library)."),
         [this] { viewLarger(); }},
        {Qt::Key_O, QStringLiteral("O"), tr("Open the observation on iNaturalist."), [this] { openOnInat(); }},
    });

    // ---- The card, when there's nothing to show.
    m_cardAccount = card()->addButton(tr("Set Up Account…"));
    connect(m_cardAccount, &QPushButton::clicked, this, [this] { m_account.focusUsername(); });
    m_cardSearch = card()->addButton(tr("Search iNaturalist"));
    connect(m_cardSearch, &QPushButton::clicked, this, &InatDownloadPage::search);
    m_cardStop = card()->addButton(tr("Stop"));
    connect(m_cardStop, &QPushButton::clicked, this, [this] {
        m_searchStopping = true;
        m_fetcher->cancel();
        updateCard();
    });
    m_cardClear = card()->addButton(tr("Show All"));
    connect(m_cardClear, &QPushButton::clicked, this, [this] {
        m_filterEdit->clear();
        m_presenceCombo->setCurrentIndex(0);
        m_hideFaded->setChecked(false);
    });

    connect(m_grid->selectionModel(), &QItemSelectionModel::selectionChanged, this, &InatDownloadPage::updatePanel);
    connect(m_grid->selectionModel(), &QItemSelectionModel::currentChanged, this, &InatDownloadPage::updatePanel);
    const auto refill = [this] {
        updateCount();
        updateCard();
        updatePanel();
    };
    connect(m_proxy, &QAbstractItemModel::modelReset, this, refill);
    connect(m_proxy, &QAbstractItemModel::layoutChanged, this, refill);
    connect(m_proxy, &QAbstractItemModel::rowsInserted, this, [this] { updateCount(); updateCard(); });
    connect(m_proxy, &QAbstractItemModel::rowsRemoved, this, [this] { updateCount(); updateCard(); updatePanel(); });
    connect(m_proxy, &QAbstractItemModel::dataChanged, this, [this](const QModelIndex &a, const QModelIndex &b) {
        const QModelIndex cur = m_grid->currentIndex();
        if (cur.isValid() && cur.row() >= a.row() && cur.row() <= b.row())
            updatePanel();   // its photo came
    });
    connect(&m_account, &InatAccountBar::fieldsChanged, this, &InatDownloadPage::updateCard);

    connect(m_fetcher, &inat::InatObservationFetcher::progress, this,
            [this](int done, int total, int found) {
                m_searchDone = m_searchSpecies > 0
                                   ? std::min(done * inat::InatObservationFetcher::kBatchSize, m_searchSpecies)
                                   : found;
                m_searchTotal = m_searchSpecies > 0 ? m_searchSpecies : total;
                m_searchFound = found;
                updateCard();
            });
    connect(m_fetcher, &inat::InatObservationFetcher::finished, this,
            &InatDownloadPage::onSearchFinished);

    updateLocalityEnabled();
    updateSummary();
    updateCount();
    updateCard();
    updatePanel();
}

void InatDownloadPage::setTrees(const QList<std::pair<int, QString>> &trees, int activeProjectId)
{
    m_treeCombo->setTrees(trees, activeProjectId);
}

void InatDownloadPage::followActiveTree(int projectId)
{
    m_treeCombo->followActiveTree(projectId);
}

void InatDownloadPage::setTreeSelection(qint64 inatId, const QString &name)
{
    m_taxonLimit->setTreeSelection(inatId, name);
}

void InatDownloadPage::limitToTaxon(qint64 inatId, const QString &label)
{
    m_taxonLimit->setTaxon(inatId, label);
    m_scopeCombo->setCurrentIndex(1);   // All my observations
}

int InatDownloadPage::selectedProjectId() const
{
    return m_treeCombo->projectId();
}

void InatDownloadPage::updateLocalityEnabled()
{
    m_restrictToLocality->setEnabled(selectedProjectId() > 0);
}

void InatDownloadPage::setDownloadEnabled(bool enabled)
{
    m_downloadEnabled = enabled;
    updatePanel();
}

void InatDownloadPage::selectAll()
{
    QItemSelection selection;
    for (int r = 0; r < m_proxy->rowCount(); ++r) {
        const QModelIndex idx = m_proxy->index(r, 0);
        if (!idx.data(inat::InatDownloadModel::LikelyDuplicateRole).toBool())
            selection.select(idx, idx);
    }
    m_grid->selectionModel()->select(selection, QItemSelectionModel::ClearAndSelect);
}

void InatDownloadPage::selectPhotos(const QSet<qint64> &photoIds)
{
    QItemSelection selection;
    for (int r = 0; r < m_proxy->rowCount(); ++r) {
        const QModelIndex idx = m_proxy->index(r, 0);
        if (photoIds.contains(idx.data(inat::InatDownloadModel::PhotoIdRole).toLongLong()))
            selection.select(idx, idx);
    }
    m_grid->selectionModel()->select(selection, QItemSelectionModel::ClearAndSelect);
}

void InatDownloadPage::search()
{
    if (m_fetcher->isRunning())
        return;

    const bool allObservations = m_scopeCombo->currentIndex() == 1;
    const int pid = selectedProjectId();
    if (pid <= 0 && !allObservations) {
        m_app.notices().muted(tr("Search iNaturalist needs a reference tree, or \"All my observations\": "
                                  "choose one first."));
        return;
    }
    const QString username = m_account.username();
    if (username.isEmpty()) {
        m_app.notices().muted(tr("Search iNaturalist needs your iNaturalist username: enter it first."));
        m_account.focusUsername();
        return;
    }
    m_account.commit();

    // Leaf-rank taxa only (species and below) -- projectTaxonInatIds() returns
    // every taxon in the tree, including higher-rank nodes and the synthetic
    // "Life" root every tree carries for structure. iNat's taxon_id filter
    // matches a taxon's descendants too, so including a broad ancestor like
    // that would turn one "batch" into a search over the user's entire
    // observation history -- exactly the kind of single search that can take
    // a very long time while the batch counter sits still.
    // A taxon limit narrows the tree's species to those at or below it (the
    // walk follows the taxon cache's parent links, so a group above the
    // tree's own root works too); for "All my observations" iNat applies it.
    QList<qint64> leafTaxonIds;
    if (!allObservations) {
        for (const auto &leaf : m_app.taxonomyStore().projectLeafPhotos(pid, m_taxonLimit->taxonId()))
            leafTaxonIds << leaf.inatId;
        if (leafTaxonIds.isEmpty()) {
            m_app.notices().muted(m_taxonLimit->taxonId() > 0
                                      ? tr("No species in \"%1\" fall within %2. Choose another taxon, or "
                                           "search \"All my observations\" instead.")
                                            .arg(m_treeCombo->currentText(), m_taxonLimit->label())
                                      : tr("\"%1\" has no species to search for.").arg(m_treeCombo->currentText()));
            return;
        }
    }

    // Confine the search to the tree's own locality too, not just its taxa --
    // otherwise a species that also occurs elsewhere would pull in the user's
    // observations of it from anywhere in the world. Trees built without a
    // place (e.g. from a checklist with no region) simply search worldwide
    // either way; the checkbox lets the user opt out of the restriction too.
    const net::PlaceFilter places = m_restrictToLocality->isChecked() && pid > 0
                                        ? net::PlaceFilter(m_app.taxonomyStore().projectPlaceInatIds(pid))
                                        : net::PlaceFilter();

    // A name filter typed for the previous results would otherwise silently
    // hide some or all of the new ones.
    m_filterEdit->clear();

    m_searchButton->setEnabled(false);
    m_cardSearch->setEnabled(false);
    m_scopeCombo->setEnabled(false);   // the progress text depends on it
    m_searched = true;
    m_candidates.clear();
    m_model->setCandidates({});
    m_summaryKnown = false;
    m_checkFailed = false;
    m_lastChange.clear();
    m_answers.clear();
    updateSummary();
    m_searchDone = m_searchTotal = m_searchFound = 0;
    m_searchSpecies = int(leafTaxonIds.size());
    m_searchStopping = m_searchStopped = false;
    m_searchError.clear();
    runStrip()->finish();   // the last search's outcome; this one shows on the card
    emit statusMessage(tr("Searching iNaturalist for %1's observations…").arg(username), 0);
    if (allObservations)
        m_fetcher->startAll(username, places, m_taxonLimit->taxonId());
    else
        m_fetcher->start(username, leafTaxonIds, places);
    updateCount();   // once it's running
    updateCard();
}

void InatDownloadPage::onSearchFinished(bool ok, const QString &error,
                                        QList<inat::Candidate> candidates)
{
    m_searchButton->setEnabled(true);
    m_cardSearch->setEnabled(true);
    m_scopeCombo->setEnabled(true);
    if (!ok) {
        if (error == QLatin1String("cancelled")) {
            m_searchStopped = true;
            emit statusMessage(tr("Search stopped."), 4000);
        } else {
            m_searchError = error;
            emit statusMessage(tr("Searching iNaturalist failed: %1").arg(error), 10000);
        }
        updateCount();
        updateCard();
        return;
    }

    m_candidates = candidates;
    checkAgainstLibrary(Check::AfterSearch);
    const int total = m_model->rowCountTotal();
    runStrip()->finish(counted(total, tr("Found 1 photo."), tr("Found %1 photos.")));
    emit statusMessage(counted(total, tr("Found 1 photo."), tr("Found %1 photos.")), 6000);
    updateCard();
}

void InatDownloadPage::checkAgainstLibrary(Check why, const QString &answer)
{
    m_checkSoon->stop();
    if (m_candidates.isEmpty())
        return;   // nothing to compare; a search under way compares its own
    if (m_checksHeld && why != Check::AfterSearch)
        return;   // when the download is done

    m_checkFailed = !inat::LibraryPresence::annotate(m_app.database().connectionName(), m_candidates);
    if (!m_checkFailed) {
        const inat::PresenceSummary now = inat::summarise(m_candidates);
        const inat::PresenceChanges c =
            m_summaryKnown ? inat::changesBetween(m_summary, now) : inat::PresenceChanges();
        QStringList news;
        if (c.nowInLibrary)
            news << counted(c.nowInLibrary, tr("1 photo is now in your library."),
                            tr("%1 photos are now in your library."));
        if (c.nowMaybe)
            news << counted(c.nowMaybe, tr("1 more photo may be in your library."),
                            tr("%1 more photos may be in your library."));
        if (c.nowNotInLibrary)
            news << counted(c.nowNotInLibrary, tr("1 photo is no longer in your library."),
                            tr("%1 photos are no longer in your library."));
        if (c.noLongerMaybe)
            news << counted(c.noLongerMaybe, tr("1 photo no longer looks like one of yours."),
                            tr("%1 photos no longer look like ones of yours."));
        if (c.noLongerNew)
            news << counted(c.noLongerNew, tr("1 species is no longer new to you."),
                            tr("%1 species are no longer new to you."));
        if (c.newAgain)
            news << counted(c.newAgain, tr("1 species has no photos in your library any more."),
                            tr("%1 species have no photos in your library any more."));
        if (c.nowInTree)
            news << counted(c.nowInTree, tr("1 species is now in a reference tree."),
                            tr("%1 species are now in a reference tree."));
        if (c.nowInNoTree)
            news << counted(c.nowInNoTree, tr("1 species is no longer in any reference tree."),
                            tr("%1 species are no longer in any reference tree."));
        // A check nobody asked for, with nothing to report, leaves the last news up.
        if (why == Check::Answered)
            m_lastChange = answer;   // what the user did, rather than what it changed
        else if (!news.isEmpty())
            m_lastChange = news.join(QLatin1Char(' '));
        else if (why == Check::Asked)
            m_lastChange = tr("Nothing has changed.");
        m_summary = now;
        m_summaryKnown = true;
        m_checkedAt = QDateTime::currentDateTime();
    }

    if (why == Check::AfterSearch)
        m_model->setCandidates(m_candidates);
    else
        m_model->updatePresence(m_candidates);
    updateSummary();
    updateCount();
    updateCard();
    updatePanel();
}

void InatDownloadPage::updateSummary()
{
    m_presence->setVisible(!m_candidates.isEmpty() && (m_summaryKnown || m_checkFailed));
    m_presenceTotals->setVisible(m_summaryKnown);
    if (m_summaryKnown) {
        const auto part = [](qsizetype n, const QString &text) {
            return QStringLiteral("<b>%1</b> %2").arg(QLocale().toString(n), text.toHtmlEscaped());
        };
        m_presenceTotals->setText(QStringList{part(m_summary.inLibrary.size(), tr("already in your library")),
                                              part(m_summary.maybeInLibrary.size(), tr("may be in your library")),
                                              part(m_summary.notInLibrary.size(), m_summary.notInLibrary.size() == 1 ? tr("new image") : tr("new images"))}
                                      .join(QStringLiteral(" \u00B7 ")));
    }
    const QString at =
        m_checkedAt.isValid() ? QLocale().toString(m_checkedAt.time(), QLocale::ShortFormat) : QString();
    if (m_checkFailed) {
        m_presenceNews->setText(m_summaryKnown ? tr("Couldn't check against your library. The labels are from %1.").arg(at)
                                               : tr("Couldn't check against your library, so the photos have no labels."));
    }
    else {
        m_presenceNews->setText(tr("Checked at %1.").arg(at)
                                + (m_lastChange.isEmpty() ? QString() : QLatin1Char(' ') + m_lastChange));
    }
}

void InatDownloadPage::libraryChanged()
{
    // Not on show: showEvent() checks. Held: setChecksHeld() does.
    if (!m_candidates.isEmpty() && isVisible() && !m_checksHeld)
        m_checkSoon->start(kSettleMs);
}

void InatDownloadPage::setChecksHeld(bool held)
{
    m_checksHeld = held;
    m_checkButton->setEnabled(!held);
    if (held)
        m_checkSoon->stop();
    else if (isVisible())
        checkAgainstLibrary(Check::Automatic);
}

void InatDownloadPage::showEvent(QShowEvent *event)
{
    InatTabPage::showEvent(event);
    if (!m_candidates.isEmpty() && !m_checksHeld)
        m_checkSoon->start(0);   // once it's drawn
}

void InatDownloadPage::updateCount()
{
    const int total = m_model->rowCountTotal();
    if (total == 0) {
        header()->setCount(m_searched && !m_fetcher->isRunning() ? tr("No photos") : QString());
        return;
    }
    // Counted per taxon, not per photo -- that's what the user acts on.
    QStringList more;
    if (m_summaryKnown)
        more << counted(int(m_summary.taxa.size()), tr("1 taxon"), tr("%1 taxa"))
             << tr("%1 species new to your library").arg(m_summary.newTaxa.size())
             << tr("%1 in no tree").arg(m_summary.noTreeTaxa.size());
    if (const int hidden = total - m_proxy->rowCount(); hidden > 0)
        more << tr("%1 hidden").arg(hidden);
    header()->setCount(counted(total, tr("1 photo"), tr("%1 photos")),
                       more.isEmpty() ? QString()
                                      : QStringLiteral("\u00B7 ") + more.join(QStringLiteral(" \u00B7 ")));
    header()->setToolTip(tr("Species new to your library: you have no photos of them yet. No tree: the taxon isn't in "
                            "any reference tree. Faded photos are ones you have, or may have."));
}

void InatDownloadPage::updateCard()
{
    m_cardSearch->setEnabled(!m_fetcher->isRunning());
    if (m_fetcher->isRunning()) {
        const QLocale l;
        QString text;
        if (m_searchTotal <= 0)
            text = tr("Asking iNaturalist about your observations.");
        else if (m_searchSpecies > 0)
            text = tr("<b>%1 of %2</b> species checked, %3 so far.")
                       .arg(l.toString(m_searchDone), l.toString(m_searchTotal),
                            counted(m_searchFound, tr("1 observation found"), tr("%1 observations found")));
        else
            text = tr("<b>%1 of %2</b> observations read.").arg(l.toString(m_searchDone), l.toString(m_searchTotal));
        m_cardStop->setText(m_searchStopping ? tr("Stopping…") : tr("Stop"));
        m_cardStop->setEnabled(!m_searchStopping);
        showCard(tr("Getting your photos from iNaturalist…"),
                 text + QStringLiteral("<br>") + tr("Your photos will show here when it's done, for you to choose which to download."),
                 {m_cardStop});
        card()->showProgress(m_searchDone, m_searchTotal);
    }
    else if (m_account.username().isEmpty() && m_model->rowCountTotal() == 0) {
        showCard(tr("Who are you on iNaturalist?"),
                 tr("Enter your iNaturalist username to find your observations that aren't in your "
                    "library yet."),
                 {m_cardAccount});
    }
    else if (!m_searched) {
        showCard(tr("Find your observations"),
                 tr("Search iNaturalist for your observations of the tree's species — or all of them — "
                    "whose photos aren't in your library yet. Choose the tree and what to search above."),
                 {m_cardSearch});
    }
    else if (m_model->rowCountTotal() == 0) {
        if (!m_searchError.isEmpty())
            showCard(tr("The search didn't finish"),
                     tr("iNaturalist couldn't be searched: %1").arg(m_searchError.toHtmlEscaped()), {m_cardSearch});
        else if (m_searchStopped)
            showCard(tr("Search stopped"), tr("Search again to see your photos on iNaturalist."), {m_cardSearch});
        else
            showCard(tr("No photos found"),
                     tr("None of your observations on iNaturalist match this search. Try "
                        "<b>All my observations</b>, or another tree."),
                     {m_cardSearch});
    }
    else if (m_proxy->rowCount() == 0) {
        showCard(tr("Nothing shown"), tr("The filter, Show or Hide faded hides every photo."), {m_cardClear});
    }
    else
        showList();
}

QModelIndex InatDownloadPage::currentPhoto() const
{
    const QModelIndex cur = m_grid->currentIndex();
    if (cur.isValid() && m_grid->selectionModel()->isSelected(cur))
        return cur;
    const QModelIndexList sel = m_grid->selectionModel()->selectedIndexes();
    return sel.size() == 1 ? sel.first() : QModelIndex();
}

void InatDownloadPage::updatePanel()
{
    using M = inat::InatDownloadModel;
    const QModelIndexList selected = m_grid->selectionModel()->selectedIndexes();
    m_downloadButton->setEnabled(m_downloadEnabled && !selected.isEmpty());
    m_selectAllButton->setEnabled(m_proxy->rowCount() > 0);
    const QModelIndex idx = currentPhoto();
    m_largerButton->setEnabled(idx.isValid());
    m_openButton->setEnabled(idx.isValid());

    // Whether the user can say what they are, or take back what they said.
    int maybe = 0, undoable = 0;
    for (const QModelIndex &i : selected) {
        const qint64 photo = i.data(M::PhotoIdRole).toLongLong();
        maybe += i.data(M::LikelyDuplicateRole).toBool() && !i.data(M::AlreadyDownloadedRole).toBool() ? 1 : 0;
        undoable += m_answers.contains(photo) ? 1 : 0;
    }
    const bool comparing = selected.size() == 1 && maybe == 1;
    m_sameButton->setVisible(comparing);
    m_differentButton->setVisible(maybe > 0);
    m_undoButton->setVisible(undoable > 0 && maybe == 0);
    if (comparing) {
        const qint64 photo = selected.first().data(M::PhotoIdRole).toLongLong();
        if (const inat::Candidate *c = candidateOf(photo))
            m_match->show(*c, photo, photo == m_matchPhoto ? m_match->index() : 0);
        m_matchPhoto = photo;
    }
    else {
        m_match->clear();
        m_matchPhoto = 0;
    }
    m_match->setVisible(comparing);

    if (selected.isEmpty()) {
        m_panel->clear(tr("Select a photo"));
        return;
    }
    if (selected.size() > 1) {
        QSet<qint64> taxa;
        int gps = 0, faded = 0;
        for (const QModelIndex &i : selected) {
            taxa.insert(i.data(M::TaxonInatIdRole).toLongLong());
            gps += i.data(M::HasGpsRole).toBool() ? 1 : 0;
            faded += i.data(M::LikelyDuplicateRole).toBool() ? 1 : 0;
        }
        m_panel->setPhotos({});
        m_panel->setHeader(tr("%n photos selected", nullptr, int(selected.size())),
                           PhotoPanel::muted(tr("%n species", nullptr, int(taxa.size()))),
                           faded ? QList<PhotoPanel::Badge>{{PhotoPanel::Tone::Warn,
                                                             tr("%1 in your library, or may be").arg(faded)}}
                                 : QList<PhotoPanel::Badge>{});
        m_panel->setRows({{tr("Location"), tr("%1 of %2 have one").arg(gps).arg(selected.size()), {}}});
        return;
    }
    if (!idx.isValid())
        return;
    const QString name = idx.data(M::NameRole).toString();
    const QString common = idx.data(M::CommonNameRole).toString();
    const bool hasCommon = !common.isEmpty() && common != name;
    QList<PhotoPanel::Badge> badges;
    if (idx.data(M::AlreadyDownloadedRole).toBool())
        badges.append({PhotoPanel::Tone::Ok, tr("In library")});
    else if (idx.data(M::LikelyDuplicateRole).toBool())
        badges.append({PhotoPanel::Tone::Warn, tr("May be in library")});
    else if (idx.data(M::PresenceCheckedRole).toBool())
        badges.append({PhotoPanel::Tone::Accent, tr("New image \u2013 not in library")});
    if (isInNoTree(idx))
        badges.append({PhotoPanel::Tone::Muted, tr("No tree")});
    m_panel->setHeader(hasCommon ? common : (name.isEmpty() ? tr("Unidentified") : name),
                       hasCommon ? QStringLiteral("<i>%1</i>").arg(name.toHtmlEscaped()) : QString(), badges);
    const QString on = idx.data(M::ObservedOnRole).toString();
    const QString place = idx.data(M::PlaceGuessRole).toString();
    const bool gps = idx.data(M::HasGpsRole).toBool();
    QList<PhotoPanel::Row> rows{
        {tr("Seen"), on.isEmpty() ? PhotoPanel::muted(tr("No date")) : on.toHtmlEscaped(), {}},
        {tr("Where"), place.isEmpty() ? PhotoPanel::muted(tr("No place given")) : place.toHtmlEscaped(), place},
        {tr("Location"),
         gps ? QStringLiteral("%1, %2")
                   .arg(idx.data(M::LatitudeRole).toDouble(), 0, 'f', 5)
                   .arg(idx.data(M::LongitudeRole).toDouble(), 0, 'f', 5)
             : PhotoPanel::muted(tr("None (obscured, or not given)")),
         {}},
        {tr("Observation"), QStringLiteral("#%1").arg(idx.data(M::ObservationIdRole).toLongLong()), {}},
    };
    if (idx.data(M::PresenceCheckedRole).toBool() && idx.data(M::TaxonInatIdRole).toLongLong() > 0
        && !idx.data(M::LikelyDuplicateRole).toBool())
        rows.prepend({tr("Species"),
                      isNewSpecies(idx) ? tr("You have no photos of this species") : tr("You have other photos of this species"),
                      {}});
    m_panel->setRows(rows);
    // Compared with yours, it's shown beside it.
    m_panel->setPhotos(comparing ? QList<InatObservationPanel::Photo>{}
                                 : QList<InatObservationPanel::Photo>{{idx.data(M::PreviewUrlRole).toString(), {}, {}}});
}

const inat::Candidate *InatDownloadPage::candidateOf(qint64 photoId) const
{
    for (const inat::Candidate &c : m_candidates)
        for (const taxonomy::ObservationPhoto &p : c.observation.photos)
            if (p.id == photoId)
                return &c;
    return nullptr;
}

void InatDownloadPage::samePhoto()
{
    const inat::Candidate *c = m_matchPhoto > 0 ? candidateOf(m_matchPhoto) : nullptr;
    const int capture = m_match->captureId();
    if (!c || capture <= 0 || !canEdit())
        return;
    const qint64 photo = m_matchPhoto;
    inat::LibraryPresence::LinkBefore before;
    if (!inat::LibraryPresence::markSame(m_app.database().connectionName(), c->observation.id, photo, capture, &before)) {
        m_app.notices().error(tr("Couldn't link your photo to the one on iNaturalist."));
        return;
    }
    m_answers[photo] = {before, {}};
    answered(tr("Marked as the same photo: it's in your library."));
    emit linksChanged();
}

void InatDownloadPage::differentPhotos()
{
    using M = inat::InatDownloadModel;
    QList<qint64> photos;
    for (const QModelIndex &i : m_grid->selectionModel()->selectedIndexes())
        if (i.data(M::LikelyDuplicateRole).toBool() && !i.data(M::AlreadyDownloadedRole).toBool())
            photos << i.data(M::PhotoIdRole).toLongLong();
    if (photos.isEmpty() || !canEdit())
        return;
    const QString conn = m_app.database().connectionName();
    // All of the library photos each may be, not only the best few shown.
    inat::LibraryPresence presence(conn);
    bool ok = presence.load();
    for (qint64 photo : std::as_const(photos)) {
        const inat::Candidate *c = candidateOf(photo);
        if (!ok || !c)
            continue;
        QList<int> captures;
        for (const inat::LibraryMatch &m : presence.matchesFor(c->observation, photo, std::numeric_limits<int>::max()))
            captures << m.captureId;
        ok = inat::LibraryPresence::markDifferent(conn, photo, captures);
        if (ok)
            m_answers[photo] = {std::nullopt, captures};
    }
    if (!ok)
        m_app.notices().error(tr("Couldn't save that those photos are different."));
    answered(counted(int(photos.size()), tr("Marked as different: it's a new image."),
                     tr("%1 photos marked as different: they're new images.")));
}

void InatDownloadPage::undoAnswers()
{
    if (!canEdit())
        return;
    const QString conn = m_app.database().connectionName();
    bool unlinked = false, ok = true;
    int undone = 0;
    for (const QModelIndex &i : m_grid->selectionModel()->selectedIndexes()) {
        const qint64 photo = i.data(inat::InatDownloadModel::PhotoIdRole).toLongLong();
        const auto it = m_answers.constFind(photo);
        if (it == m_answers.constEnd())
            continue;
        const bool done = it->same ? inat::LibraryPresence::undoSame(conn, *it->same)
                                   : inat::LibraryPresence::undoDifferent(conn, photo, it->different);
        ok = ok && done;
        if (!done)
            continue;
        unlinked = unlinked || it->same.has_value();
        ++undone;
        m_answers.erase(it);
    }
    if (!ok)
        m_app.notices().error(tr("Couldn't take that back."));
    if (undone > 0)
        answered(tr("Undone."));
    if (unlinked)
        emit linksChanged();
}

void InatDownloadPage::answered(const QString &news)
{
    checkAgainstLibrary(Check::Answered, news);
}

void InatDownloadPage::compareLarger()
{
    const inat::Candidate *c = m_matchPhoto > 0 ? candidateOf(m_matchPhoto) : nullptr;
    if (!c)
        return;
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("comparePhotos"));
    dialog.setWindowTitle(tr("Is This Photo in Your Library?"));
    auto *view = new LibraryMatchView(m_app.photoCache(), m_app.thumbnails(), m_app.database().connectionName(), true, &dialog);
    view->show(*c, m_matchPhoto, m_match->index());
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    auto *same = buttons->addButton(tr("Same Photo"), QDialogButtonBox::ActionRole);
    auto *different = buttons->addButton(tr("Different"), QDialogButtonBox::ActionRole);
    same->setToolTip(m_sameButton->toolTip());
    different->setToolTip(m_differentButton->toolTip());
    constexpr int kSame = 2, kDifferent = 3;
    connect(same, &QPushButton::clicked, &dialog, [&dialog] { dialog.done(kSame); });
    connect(different, &QPushButton::clicked, &dialog, [&dialog] { dialog.done(kDifferent); });
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    // The panel keeps to the library photo on show here.
    connect(view, &LibraryMatchView::stepped, this, [this](int index) { m_match->step(index - m_match->index()); });
    auto *layout = new QVBoxLayout(&dialog);
    layout->addWidget(view, 1);
    layout->addWidget(buttons);
    dialog.resize(QSize(1000, 700).boundedTo(window()->size().expandedTo(QSize(640, 480))));
    const int answer = dialog.exec();
    if (answer == kSame)
        samePhoto();
    else if (answer == kDifferent)
        differentPhotos();
}

void InatDownloadPage::openOnInat()
{
    const QModelIndex idx = currentPhoto();
    if (!idx.isValid())
        return;
    QDesktopServices::openUrl(QUrl(QStringLiteral("https://www.inaturalist.org/observations/%1")
                                       .arg(idx.data(inat::InatDownloadModel::ObservationIdRole).toLongLong())));
}

void InatDownloadPage::viewLarger()
{
    using M = inat::InatDownloadModel;
    const QModelIndex idx = currentPhoto();
    if (!idx.isValid())
        return;
    if (m_matchPhoto > 0) {
        compareLarger();
        return;
    }
    if (!m_photoDialog)
        m_photoDialog = new ReferencePhotoDialog(m_app.photoCache(), this);
    m_photoDialog->showTaxon(idx.data(M::TaxonInatIdRole).toLongLong(), idx.data(M::NameRole).toString(),
                             idx.data(M::CommonNameRole).toString(), idx.data(M::PreviewUrlRole).toString(),
                             tr("Your observation #%1, %2")
                                 .arg(idx.data(M::ObservationIdRole).toLongLong())
                                 .arg(idx.data(M::ObservedOnRole).toString()));
    m_photoDialog->show();
    m_photoDialog->raise();
}

void InatDownloadPage::requestDownload()
{
    const QModelIndexList selected = m_grid->selectionModel()->selectedIndexes();
    if (!m_downloadEnabled)
        return;   // one is under way
    if (selected.isEmpty()) {
        m_app.notices().muted(tr("Download Selected needs photos: select at least one first."));
        return;
    }

    // Before downloading what may be here already.
    int have = 0, maybe = 0;
    for (const QModelIndex &idx : selected) {
        if (idx.data(inat::InatDownloadModel::AlreadyDownloadedRole).toBool())
            ++have;
        else if (idx.data(inat::InatDownloadModel::LikelyDuplicateRole).toBool())
            ++maybe;
    }
    bool leaveOut = false;
    if (have + maybe > 0) {
        const int all = int(selected.size());
        QStringList text;
        if (have)
            text << (all == 1 ? tr("This photo is already in your library.")
                              : (have == 1 ? tr("1 of these %1 photos is already in your library.").arg(all)
                                        : tr("%1 of these %2 photos are already in your library.").arg(have).arg(all)));
        if (maybe)
            text << (all == 1 ? tr("This photo may already be in your library.")
                              : (maybe == 1 ? tr("1 of these %1 photos may already be in your library.").arg(all)
                                        : tr("%1 of these %2 photos may already be in your library.").arg(maybe).arg(all)));
        Confirm c;
        c.title = tr("Download from iNaturalist");
        c.text = text.join(QLatin1Char(' '));
        c.detail = all == 1 ? tr("Downloading it again gives you a second copy.")
                            : tr("Downloading them again gives you second copies.");
        if (maybe)
            c.detail += QLatin1Char(' ')
                        + (all == 1 ? tr("To compare it with yours, press Cancel, then choose Same Photo or Different.")
                                    : tr("To compare one with yours, select it by itself, then choose Same Photo or "
                                         "Different."));
        const QString downloadAll = all == 1 ? tr("Download Anyway") : tr("Download All %1").arg(all);
        const bool some = have + maybe < all;
        c.accept = some ? tr("Leave Those Out") : downloadAll;
        if (some)
            c.extra = {downloadAll};
        else
            c.byDefault = -1;
        const int choice = ConfirmDialog::choose(this, c);
        if (choice < 0)
            return;
        leaveOut = some && choice == 0;
    }

    QHash<qint64, const taxonomy::Observation *> observations;   // by photo
    for (const inat::Candidate &c : std::as_const(m_candidates))
        for (const taxonomy::ObservationPhoto &p : c.observation.photos)
            observations.insert(p.id, &c.observation);
    QHash<qint64, std::pair<QString, QString>> speciesNames;
    QList<inat::ImportItem> items;
    for (const QModelIndex &idx : selected) {
        if (leaveOut && idx.data(inat::InatDownloadModel::LikelyDuplicateRole).toBool())
            continue;
        inat::ImportItem item;
        item.observationId = idx.data(inat::InatDownloadModel::ObservationIdRole).toLongLong();
        item.photoId = idx.data(inat::InatDownloadModel::PhotoIdRole).toLongLong();
        item.downloadUrl = idx.data(inat::InatDownloadModel::DownloadUrlRole).toString();
        item.observedOn = idx.data(inat::InatDownloadModel::ObservedOnRole).toString();
        if (idx.data(inat::InatDownloadModel::HasGpsRole).toBool()) {
            item.latitude = idx.data(inat::InatDownloadModel::LatitudeRole).toDouble();
            item.longitude = idx.data(inat::InatDownloadModel::LongitudeRole).toDouble();
        }
        item.taxonName = idx.data(inat::InatDownloadModel::NameRole).toString();
        item.placeGuess = idx.data(inat::InatDownloadModel::PlaceGuessRole).toString();
        item.commonName = idx.data(inat::InatDownloadModel::CommonNameRole).toString();
        item.taxonInatId = idx.data(inat::InatDownloadModel::TaxonInatIdRole).toLongLong();
        item.previewUrl = idx.data(inat::InatDownloadModel::PreviewUrlRole).toString();
        if (const taxonomy::Observation *o = observations.value(item.photoId)) {
            // As it was entered first: iNaturalist can have shifted the other.
            for (const QDateTime &t : {o->timeEntered, o->timeObserved}) {
                if (t.isValid() && t.date() == QDate::fromString(item.observedOn.left(10), Qt::ISODate)) {
                    item.observedAt = t;
                    break;
                }
            }
            const QString species = item.taxonName.section(QLatin1Char(' '), 0, 1);
            if (species != item.taxonName && o->taxonRank != QLatin1String("hybrid")
                && o->taxonRank != QLatin1String("species")) {
                item.speciesName = species;
                for (qint64 id : o->taxonAncestorIds) {
                    if (!speciesNames.contains(id)) {
                        const auto t = m_app.taxonomyStore().taxonPhoto(id);
                        speciesNames.insert(id, {t.name, t.commonName});
                    }
                    if (const auto &known = speciesNames[id]; known.first == species)
                        item.speciesCommonName = known.second;
                }
            }
        }
        items.append(item);
    }
    emit downloadRequested(items);
}

} // namespace pl
