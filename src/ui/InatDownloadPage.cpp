#include "ui/InatDownloadPage.h"

#include "app/Application.h"
#include "inat/InatDownloadModel.h"
#include "inat/InatImportService.h"
#include "inat/InatObservationFetcher.h"
#include "inat/LibraryPresence.h"
#include "db/Database.h"
#include "net/PhotoCache.h"
#include "taxonomy/TaxonomyStore.h"
#include "ui/InatToolsView.h"
#include "ui/InatScopeWidgets.h"
#include "ui/EmptyCard.h"
#include "ui/InatObservationPanel.h"
#include "ui/ReferencePhotoDialog.h"
#include "ui/RunStrip.h"
#include "ui/TabHeader.h"
#include "ui/Theme.h"

#include <QComboBox>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QSortFilterProxyModel>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace pl {
namespace {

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
        const QString caption = index.data(Qt::DisplayRole).toString();
        const int lines = std::max(1, int(caption.count(QLatin1Char('\n'))) + 1);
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

        // NEW (no photos of this taxon in the library) / NO TREE (taxon in no
        // reference tree): pills across the top-left of the thumbnail.
        if (index.data(inat::InatDownloadModel::PresenceCheckedRole).toBool()) {
            QList<std::pair<QString, QColor>> badges;
            if (!index.data(inat::InatDownloadModel::InLibraryRole).toBool())
                badges.append({QStringLiteral("NEW"), theme.primaryAccent});
            if (!index.data(inat::InatDownloadModel::InAnyTreeRole).toBool())
                badges.append({QStringLiteral("NO TREE"), theme.warning});
            if (!badges.isEmpty()) {
                QFont font = painter->font();
                font.setPointSizeF(7 * theme.fontScale);   // grows with the text size
                font.setBold(true);
                const QFontMetrics fm(font);
                const int padH = 6, pillH = 16, gap = 4;
                int x = imageRect.left() + 4;
                const int y = imageRect.top() + 4;
                painter->save();
                painter->setRenderHint(QPainter::Antialiasing);
                painter->setFont(font);
                for (const auto &[text, color] : badges) {
                    const QRect pill(x, y, fm.horizontalAdvance(text) + padH * 2, pillH);
                    painter->setPen(Qt::NoPen);
                    painter->setBrush(color);
                    painter->drawRoundedRect(pill, pillH / 2.0, pillH / 2.0);
                    painter->setPen(Qt::white);
                    painter->drawText(pill, Qt::AlignCenter, text);
                    x += pill.width() + gap;
                }
                painter->restore();
            }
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
            const bool isNew = !idx.data(inat::InatDownloadModel::InLibraryRole).toBool();
            const bool noTree = !idx.data(inat::InatDownloadModel::InAnyTreeRole).toBool();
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
    m_fetcher = new inat::InatObservationFetcher(m_app.inat(),
                                                 m_app.database().connectionName(), this);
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
           "\"New to library\" / \"Not in any tree\" to find taxa you don't have yet. "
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
           "tree can mean a lot of iNaturalist pages. Stop, at the bottom, if it's taking too long."));
    connect(m_searchButton, &QPushButton::clicked, this, &InatDownloadPage::search);
    connect(runStrip(), &RunStrip::stopRequested, this, [this] { m_fetcher->cancel(); });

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
                                      tr("Hide photos that look like something already in your library."), false);
    connect(m_hideFaded, &QAbstractButton::toggled, this, [this](bool on) { m_proxy->setHideFaded(on); });

    m_presenceCombo = new QComboBox(this);
    m_presenceCombo->addItem(tr("Show: all"), int(InatFilterProxyModel::AllPresence));
    m_presenceCombo->addItem(tr("Show: new to library"), int(InatFilterProxyModel::NewToLibrary));
    m_presenceCombo->addItem(tr("Show: not in any tree"), int(InatFilterProxyModel::NotInAnyTree));
    m_presenceCombo->addItem(tr("Show: new or not in any tree"),
                             int(InatFilterProxyModel::NewOrNotInTree));
    m_presenceCombo->setToolTip(tr("NEW: no photos of the taxon in your library, matched or named in a file "
                                   "name. NO TREE: the taxon isn't in any reference tree."));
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
    m_checkButton = button(tr("Check Against Library"),
                           tr("Check these results against your reference trees and library again (after "
                              "adding a taxon to a tree, or Match Library, say). Done by itself after a "
                              "search."));
    connect(m_checkButton, &QPushButton::clicked, this, &InatDownloadPage::recheckAgainstLibrary);
    m_panel->addActions({{m_downloadButton}, {m_selectAllButton, m_largerButton}, {m_openButton}, {m_checkButton}},
                        {{{QStringLiteral("D"), tr("download")}, {QStringLiteral("A"), tr("all")}},
                         {{tr("Space"), tr("larger")}, {QStringLiteral("O"), tr("iNaturalist")}},
                         {{QStringLiteral("/"), tr("filter")}, {QStringLiteral("P"), tr("panel")}}},
                        tr("Single keys work while the photos have the keyboard. ? lists them all."));
    setPanel(m_panel);

    setKeys({
        {Qt::Key_D, QStringLiteral("D"), tr("Download the selected photos."), [this] { requestDownload(); }},
        {Qt::Key_A, QStringLiteral("A"), tr("Select every photo but the faded ones."), [this] { selectAll(); }},
        {Qt::Key_Space, tr("Space"), tr("The photo, larger."), [this] { viewLarger(); }},
        {Qt::Key_O, QStringLiteral("O"), tr("Open the observation on iNaturalist."), [this] { openOnInat(); }},
    });

    // ---- The card, when there's nothing to show.
    m_cardAccount = card()->addButton(tr("Set Up Account…"));
    connect(m_cardAccount, &QPushButton::clicked, this, [this] { m_account.focusUsername(); });
    m_cardSearch = card()->addButton(tr("Search iNaturalist"));
    connect(m_cardSearch, &QPushButton::clicked, this, &InatDownloadPage::search);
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
                const QString text =
                    m_scopeCombo->currentIndex() == 1
                        ? tr("Searching all your iNaturalist observations — %1 of %2 fetched").arg(found).arg(total)
                        : tr("Searching iNaturalist — %1 of %2 taxa checked, %3 observation(s) found")
                              .arg(done)
                              .arg(total)
                              .arg(found);
                runStrip()->progress(m_scopeCombo->currentIndex() == 1 ? found : done, total, text);
                emit statusMessage(text, 0);
            });
    connect(m_fetcher, &inat::InatObservationFetcher::finished, this,
            &InatDownloadPage::onSearchFinished);

    updateLocalityEnabled();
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
        QMessageBox::information(this, tr("Search iNaturalist"),
                                 tr("Choose a reference tree first, or search \"All my "
                                    "observations\"."));
        return;
    }
    const QString username = m_account.username();
    if (username.isEmpty()) {
        QMessageBox::information(this, tr("Search iNaturalist"),
                                 tr("Enter an iNaturalist username first."));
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
            QMessageBox::information(
                this, tr("Search iNaturalist"),
                m_taxonLimit->taxonId() > 0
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
    runStrip()->start(!places.isEmpty() ? tr("Searching…") : tr("Searching — results aren't restricted by location…"));
    updateCard();
    emit statusMessage(tr("Searching iNaturalist for %1's observations…").arg(username), 0);
    if (allObservations)
        m_fetcher->startAll(username, places, m_taxonLimit->taxonId());
    else
        m_fetcher->start(username, leafTaxonIds, places);
}

void InatDownloadPage::onSearchFinished(bool ok, const QString &error,
                                        QList<inat::Candidate> candidates)
{
    m_searchButton->setEnabled(true);
    m_cardSearch->setEnabled(true);
    m_scopeCombo->setEnabled(true);
    if (!ok) {
        if (error == QLatin1String("cancelled")) {
            runStrip()->finish(tr("Search stopped."));
            emit statusMessage(tr("Search stopped."), 4000);
        } else {
            runStrip()->finish(tr("Search failed: %1").arg(error));
            emit statusMessage(tr("Searching iNaturalist failed: %1").arg(error), 10000);
        }
        updateCard();
        return;
    }

    m_candidates = candidates;
    recheckAgainstLibrary();
    const int total = m_model->rowCountTotal();
    runStrip()->finish(tr("Found %n photo(s).", nullptr, total));
    emit statusMessage(tr("Found %n candidate photo(s).", nullptr, total), 6000);
    updateCard();
}

void InatDownloadPage::recheckAgainstLibrary()
{
    inat::LibraryPresence::annotate(m_app.database().connectionName(), m_candidates);
    m_model->setCandidates(m_candidates);
    updateCount();
    updateCard();
    updatePanel();
}

void InatDownloadPage::updateCount()
{
    const int total = m_model->rowCountTotal();
    if (total == 0) {
        header()->setCount(m_searched ? tr("No photos") : QString());
        return;
    }
    // Counted per taxon, not per photo -- that's what the user acts on.
    QSet<qint64> taxa, newTaxa, noTreeTaxa;
    for (const inat::Candidate &c : std::as_const(m_candidates)) {
        const qint64 id = c.observation.taxonInatId;
        if (id <= 0 || c.observation.photos.isEmpty())
            continue;
        taxa.insert(id);
        if (!c.inLibrary)
            newTaxa.insert(id);
        if (!c.inAnyTree)
            noTreeTaxa.insert(id);
    }
    QStringList more{tr("%n taxa", nullptr, int(taxa.size())), tr("%n new", nullptr, int(newTaxa.size())),
                     tr("%n in no tree", nullptr, int(noTreeTaxa.size()))};
    if (const int hidden = total - m_proxy->rowCount(); hidden > 0)
        more << tr("%n hidden", nullptr, hidden);
    header()->setCount(tr("%n photo(s)", nullptr, total),
                       QStringLiteral("\u00B7 ") + more.join(QStringLiteral(" \u00B7 ")));
    header()->setToolTip(tr("NEW: no photos of the taxon in your library yet. NO TREE: the taxon isn't in "
                            "any reference tree. Faded photos look like ones you already have."));
}

void InatDownloadPage::updateCard()
{
    m_cardSearch->setEnabled(!m_fetcher->isRunning());
    if (m_account.username().isEmpty() && m_model->rowCountTotal() == 0) {
        showCard(tr("Who are you on iNaturalist?"),
                 tr("Enter your iNaturalist username to find your observations that aren't in your "
                    "library yet."),
                 {m_cardAccount});
    }
    else if (m_fetcher->isRunning() && m_model->rowCountTotal() == 0) {
        showCard(tr("Searching iNaturalist…"), tr("Your photos show here as they're found."));
    }
    else if (!m_searched) {
        showCard(tr("Find your observations"),
                 tr("Search iNaturalist for your observations of the tree's species — or all of them — "
                    "whose photos aren't in your library yet. Choose the tree and what to search above."),
                 {m_cardSearch});
    }
    else if (m_model->rowCountTotal() == 0) {
        showCard(tr("Nothing to download"),
                 tr("Every photo is in your library already, or there are no observations that match. Try "
                    "<b>All my observations</b>, or another tree."));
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
    m_checkButton->setEnabled(!m_candidates.isEmpty());
    const QModelIndex idx = currentPhoto();
    m_largerButton->setEnabled(idx.isValid());
    m_openButton->setEnabled(idx.isValid());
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
                                                             tr("%n may be in your library", nullptr, faded)}}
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
        badges.append({PhotoPanel::Tone::Muted, tr("In your library")});
    else if (idx.data(M::LikelyDuplicateRole).toBool())
        badges.append({PhotoPanel::Tone::Warn, tr("May be in your library")});
    if (idx.data(M::PresenceCheckedRole).toBool()) {
        if (!idx.data(M::InLibraryRole).toBool())
            badges.append({PhotoPanel::Tone::Accent, tr("New species")});
        if (!idx.data(M::InAnyTreeRole).toBool())
            badges.append({PhotoPanel::Tone::Muted, tr("In no tree")});
    }
    m_panel->setHeader(hasCommon ? common : (name.isEmpty() ? tr("Unidentified") : name),
                       hasCommon ? QStringLiteral("<i>%1</i>").arg(name.toHtmlEscaped()) : QString(), badges);
    const QString on = idx.data(M::ObservedOnRole).toString();
    const QString place = idx.data(M::PlaceGuessRole).toString();
    const bool gps = idx.data(M::HasGpsRole).toBool();
    m_panel->setRows({
        {tr("Seen"), on.isEmpty() ? PhotoPanel::muted(tr("No date")) : on.toHtmlEscaped(), {}},
        {tr("Where"), place.isEmpty() ? PhotoPanel::muted(tr("No place given")) : place.toHtmlEscaped(), place},
        {tr("Location"),
         gps ? QStringLiteral("%1, %2")
                   .arg(idx.data(M::LatitudeRole).toDouble(), 0, 'f', 5)
                   .arg(idx.data(M::LongitudeRole).toDouble(), 0, 'f', 5)
             : PhotoPanel::muted(tr("None (obscured, or not given)")),
         {}},
        {tr("Observation"), QStringLiteral("#%1").arg(idx.data(M::ObservationIdRole).toLongLong()), {}},
    });
    m_panel->setPhotos({{idx.data(M::PreviewUrlRole).toString(), {}, {}}});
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
        QMessageBox::information(this, tr("Download Selected"),
                                 tr("Select at least one photo first."));
        return;
    }

    QList<inat::ImportItem> items;
    for (const QModelIndex &idx : selected) {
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
        items.append(item);
    }
    emit downloadRequested(items);
}

} // namespace pl
