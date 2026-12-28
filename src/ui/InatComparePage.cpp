#include "ui/InatComparePage.h"

#include "app/Application.h"
#include "db/Database.h"
#include "inat/InatSpeciesListFetcher.h"
#include "inat/LibraryPresence.h"
#include "settings/Settings.h"
#include "taxonomy/TaxonomyStore.h"
#include "ui/InatScopeWidgets.h"
#include "ui/EmptyCard.h"
#include "ui/InatObservationPanel.h"
#include "ui/InatToolsView.h"
#include "ui/ReferencePhotoDialog.h"
#include "ui/RunStrip.h"
#include "ui/TabHeader.h"

#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSet>
#include <QSortFilterProxyModel>
#include <QStandardItemModel>
#include <QTextStream>
#include <QToolButton>
#include <QTreeView>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>

namespace pl {
namespace {

// Rows of the Show combo; the summary counts select the same subsets.
enum Subset {
    AllRows,
    OnInat,
    InTrees,
    InBoth,
    OnInatNotInTree,
    OnInatNotInLibrary,
    InTreeNotOnInat,
    SubsetCount,
};

// Bits stored on each row's first column (FlagsRole).
enum Flag { FlagOnInat = 1, FlagInTree = 2, FlagInLibrary = 4 };

constexpr int IdRole = Qt::UserRole + 1;
constexpr int FlagsRole = Qt::UserRole + 2;

enum Column { ColName, ColCommon, ColObservations, ColInTree, ColInLibrary, ColumnCount };

int flagsOf(const inat::ComparisonRow &row)
{
    return (row.onInat ? FlagOnInat : 0) | (row.inTree ? FlagInTree : 0)
           | (row.inLibrary ? FlagInLibrary : 0);
}

bool inSubset(int flags, int subset)
{
    const bool onInat = flags & FlagOnInat;
    const bool inTree = flags & FlagInTree;
    const bool inLibrary = flags & FlagInLibrary;
    switch (subset) {
    case OnInat: return onInat;
    case InTrees: return inTree;
    case InBoth: return onInat && inTree;
    case OnInatNotInTree: return onInat && !inTree;
    case OnInatNotInLibrary: return onInat && !inLibrary;
    case InTreeNotOnInat: return inTree && !onInat;
    default: return true;
    }
}

QString csvField(const QString &text)
{
    if (!text.contains(QLatin1Char(',')) && !text.contains(QLatin1Char('"'))
        && !text.contains(QLatin1Char('\n')))
        return text;
    QString quoted = text;
    quoted.replace(QLatin1String("\""), QLatin1String("\"\""));
    return QLatin1Char('"') + quoted + QLatin1Char('"');
}

} // namespace

// Name filter (scientific or common) plus one Subset.
class ComparisonFilterProxy : public QSortFilterProxyModel
{
public:
    using QSortFilterProxyModel::QSortFilterProxyModel;

    void setSubset(int subset)
    {
        m_subset = subset;
        invalidateFilter();
    }
    void setText(const QString &text)
    {
        m_text = text.trimmed();
        invalidateFilter();
    }

protected:
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override
    {
        const QModelIndex name = sourceModel()->index(row, ColName, parent);
        if (!inSubset(name.data(FlagsRole).toInt(), m_subset))
            return false;
        if (m_text.isEmpty())
            return true;
        return name.data().toString().contains(m_text, Qt::CaseInsensitive)
               || sourceModel()
                      ->index(row, ColCommon, parent)
                      .data()
                      .toString()
                      .contains(m_text, Qt::CaseInsensitive);
    }

private:
    int m_subset = AllRows;
    QString m_text;
};

InatComparePage::InatComparePage(Application &app, InatAccountBar &account, QWidget *parent)
    : InatTabPage(tr("Filter by scientific or common name…"), parent), m_app(app), m_account(account)
{
    m_fetcher = new inat::InatSpeciesListFetcher(m_app.inat(), m_app.taxonomyStore(), this);

    // ---- What to compare: the query strip.
    m_observerEdit = new QLineEdit(this);
    m_observerEdit->setPlaceholderText(tr("iNaturalist username"));
    m_observerEdit->setText(m_app.settings().inatUsername());
    m_observerEdit->setToolTip(
        tr("Whose observations to compare. Starts as your account's username; type another "
           "observer's to compare their list with your trees instead."));
    connect(m_observerEdit, &QLineEdit::textEdited, this, [this] { m_observerEdited = true; });
    connect(m_observerEdit, &QLineEdit::textChanged, this, &InatComparePage::updateCard);
    connect(&m_account, &InatAccountBar::usernameCommitted, this, [this](const QString &name) {
        if (!m_observerEdited)
            m_observerEdit->setText(name);
    });

    m_treeCombo = new ReferenceTreeCombo(tr("All reference trees"), this);
    m_treeCombo->setToolTip(
        tr("The reference tree to compare with, or all of them together. Follows the tree "
           "selected in the Reference Trees panel until you pick one here."));
    connect(m_treeCombo, &QComboBox::currentIndexChanged, this,
            [this] { updateLocalityEnabled(); });

    m_rankCombo = new QComboBox(this);
    for (const auto &[rank, label] :
         {std::pair{QStringLiteral("species"), tr("Species")},
          std::pair{QStringLiteral("genus"), tr("Genus")},
          std::pair{QStringLiteral("family"), tr("Family")},
          std::pair{QStringLiteral("order"), tr("Order")},
          std::pair{QStringLiteral("class"), tr("Class")},
          std::pair{QStringLiteral("phylum"), tr("Phylum")},
          std::pair{QStringLiteral("kingdom"), tr("Kingdom")}})
        m_rankCombo->addItem(label, rank);
    m_rankCombo->setToolTip(
        tr("Compare at this rank: subspecies count as their species, species as their genus, "
           "and so on."));

    m_qualityCombo = new QComboBox(this);
    m_qualityCombo->addItem(tr("All observations"), int(net::ObservationQuality::Any));
    m_qualityCombo->addItem(tr("Verifiable"), int(net::ObservationQuality::Verifiable));
    m_qualityCombo->addItem(tr("Research grade"), int(net::ObservationQuality::Research));
    m_qualityCombo->setToolTip(
        tr("Which of the observer's observations count. Verifiable = research grade plus "
           "needs ID; casual observations are only included under All observations."));

    auto *restrict = new QToolButton(this);
    restrict->setText(tr("Tree's locality"));
    restrict->setCheckable(true);
    restrict->setProperty("toggle", true);
    restrict->setToolTip(
        tr("Only count observations made within the chosen tree's own locality. Available when "
           "a single tree with a locality is chosen."));
    m_restrictToLocality = restrict;

    m_compareButton = new QPushButton(tr("Compare"), this);
    m_compareButton->setDefault(true);
    connect(m_compareButton, &QPushButton::clicked, this, &InatComparePage::compare);
    connect(runStrip(), &RunStrip::stopRequested, this, [this] { m_fetcher->cancel(); });

    QHBoxLayout *observerRow = addQueryRow();
    observerRow->addWidget(new QLabel(tr("Observer:"), this));
    observerRow->addWidget(m_observerEdit, 1);
    observerRow->addWidget(new QLabel(tr("Rank:"), this));
    observerRow->addWidget(m_rankCombo);
    observerRow->addWidget(m_qualityCombo);
    QHBoxLayout *treeRow = addQueryRow();
    treeRow->addWidget(new QLabel(tr("Compare with:"), this));
    treeRow->addWidget(m_treeCombo, 1);
    treeRow->addWidget(m_restrictToLocality);
    treeRow->addWidget(m_compareButton);
    m_taxonLimit = new TaxonLimitRow(m_app.inat(), this);
    addQueryRow()->addWidget(m_taxonLimit, 1);

    // ---- The header: the count, the filter, Show and Export.
    m_filterEdit = header()->filter();
    m_showCombo = new QComboBox(this);
    for (int subset = AllRows; subset < SubsetCount; ++subset)
        m_showCombo->addItem(tr("Show: %1").arg(subsetLabel(subset)), subset);
    m_showCombo->setToolTip(tr("Which taxa to list: on iNaturalist but not in the tree, say."));
    header()->addWidget(m_showCombo);
    m_exportButton = new QPushButton(tr("Export CSV…"), this);
    m_exportButton->setToolTip(tr("Saves the rows currently shown as a CSV file."));
    m_exportButton->setEnabled(false);
    m_exportButton->setAutoDefault(false);
    connect(m_exportButton, &QPushButton::clicked, this, &InatComparePage::exportCsv);
    header()->addWidget(m_exportButton);

    m_note = new QLabel(this);
    m_note->setWordWrap(true);
    m_note->setMinimumWidth(1);
    m_note->setProperty("keyHint", true);
    m_note->hide();
    addNote(m_note);

    // ---- The table.
    m_model = new QStandardItemModel(0, ColumnCount, this);
    m_model->setHorizontalHeaderLabels({tr("Taxon"), tr("Common name"),
                                        tr("iNat observations"), tr("In tree"),
                                        tr("In library")});
    m_proxy = new ComparisonFilterProxy(this);
    m_proxy->setSourceModel(m_model);
    m_proxy->setSortCaseSensitivity(Qt::CaseInsensitive);
    connect(m_filterEdit, &QLineEdit::textChanged, m_proxy,
            [this](const QString &text) { m_proxy->setText(text); });
    connect(m_showCombo, &QComboBox::currentIndexChanged, this,
            [this](int i) { m_proxy->setSubset(m_showCombo->itemData(i).toInt()); });

    m_table = new QTreeView(this);
    m_table->setModel(m_proxy);
    m_table->setRootIsDecorated(false);
    m_table->setUniformRowHeights(true);
    m_table->setSortingEnabled(true);
    m_table->sortByColumn(ColName, Qt::AscendingOrder);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    m_table->header()->setSectionResizeMode(ColName, QHeaderView::Stretch);
    m_table->header()->setSectionResizeMode(ColCommon, QHeaderView::Stretch);
    for (int column : {ColObservations, ColInTree, ColInLibrary})
        m_table->header()->setSectionResizeMode(column, QHeaderView::ResizeToContents);
    connect(m_table, &QWidget::customContextMenuRequested, this,
            &InatComparePage::showContextMenu);
    setList(m_table, m_table);

    // ---- The panel: the taxon selected.
    m_panel = new InatObservationPanel(&m_app.photoCache(), nullptr, this);
    const auto button = [this](const QString &text, const QString &tip, void (InatComparePage::*slot)()) {
        auto *b = new QPushButton(text, this);
        b->setToolTip(tip);
        connect(b, &QPushButton::clicked, this, slot);
        return b;
    };
    m_showButton = button(tr("Show in Tree"), tr("Select it in the reference tree. (Enter)"),
                          &InatComparePage::showInTree);
    m_addButton = button(tr("Add to Tree"), tr("Add it to the tree compared with. (A)"), &InatComparePage::addToTree);
    m_downloadButton = button(tr("Download My Observations"),
                              tr("Find your observations of it on the Download tab. (D)"),
                              &InatComparePage::downloadMine);
    m_observationsButton = button(tr("View Observations"),
                                  tr("The observer's observations of it, on iNaturalist."),
                                  &InatComparePage::viewObservations);
    m_largerButton = button(tr("View Larger"), tr("Its iNaturalist reference photo, larger. (Space)"),
                            &InatComparePage::viewLarger);
    m_openButton = button(tr("Open Taxon"), tr("Its page on iNaturalist. (O)"), &InatComparePage::openTaxon);
    m_panel->addActions({{m_showButton, m_addButton}, {m_downloadButton}, {m_observationsButton}, {m_largerButton, m_openButton}},
                        {{{tr("Enter"), tr("tree")}, {QStringLiteral("A"), tr("add")}},
                         {{QStringLiteral("D"), tr("download")}, {QStringLiteral("O"), tr("taxon")}},
                         {{QStringLiteral("/"), tr("filter")}, {QStringLiteral("P"), tr("panel")}}},
                        tr("Single keys work while the table has the keyboard. ? lists them all."));
    setPanel(m_panel);
    setKeys({
        {Qt::Key_Return, tr("Enter"), tr("Show the taxon in the reference tree."), [this] { showInTree(); }},
        {Qt::Key_A, QStringLiteral("A"), tr("Add the taxon to the tree compared with."), [this] { addToTree(); }},
        {Qt::Key_D, QStringLiteral("D"), tr("Download your observations of it."), [this] { downloadMine(); }},
        {Qt::Key_Space, tr("Space"), tr("Its reference photo, larger."), [this] { viewLarger(); }},
        {Qt::Key_O, QStringLiteral("O"), tr("Open the taxon on iNaturalist."), [this] { openTaxon(); }},
    });
    connect(m_table->selectionModel(), &QItemSelectionModel::currentChanged, this, &InatComparePage::updatePanel);
    connect(m_proxy, &QAbstractItemModel::modelReset, this, [this] { updateCount(); updateCard(); updatePanel(); });
    connect(m_proxy, &QAbstractItemModel::layoutChanged, this, [this] { updateCount(); updateCard(); updatePanel(); });
    connect(m_proxy, &QAbstractItemModel::rowsInserted, this, [this] { updateCount(); updateCard(); });
    connect(m_proxy, &QAbstractItemModel::rowsRemoved, this, [this] { updateCount(); updateCard(); updatePanel(); });

    // ---- The card.
    m_cardAccount = card()->addButton(tr("Set Up Account…"));
    connect(m_cardAccount, &QPushButton::clicked, this, [this] { m_account.focusUsername(); });
    m_cardCompare = card()->addButton(tr("Compare"));
    connect(m_cardCompare, &QPushButton::clicked, this, &InatComparePage::compare);
    m_cardShowAll = card()->addButton(tr("Show All"));
    connect(m_cardShowAll, &QPushButton::clicked, this, [this] {
        m_filterEdit->clear();
        m_showCombo->setCurrentIndex(0);
    });

    connect(m_fetcher, &inat::InatSpeciesListFetcher::progress, this,
            [this](const QString &phase, int done, int total) {
                const QString text = total > 0 ? tr("%1 %2 / %3").arg(phase).arg(done).arg(total) : phase;
                runStrip()->progress(done, total, text);
                emit statusMessage(text, 0);
            });
    connect(m_fetcher, &inat::InatSpeciesListFetcher::finished, this,
            &InatComparePage::onFetchFinished);

    showResult();
    updateLocalityEnabled();
    updateCard();
    updatePanel();
}

void InatComparePage::setTrees(const QList<std::pair<int, QString>> &trees, int activeProjectId)
{
    m_treeCombo->setTrees(trees, activeProjectId);
}

void InatComparePage::followActiveTree(int projectId)
{
    m_treeCombo->followActiveTree(projectId);
}

void InatComparePage::setTreeSelection(qint64 inatId, const QString &name)
{
    m_taxonLimit->setTreeSelection(inatId, name);
}

QString InatComparePage::subsetLabel(int subset) const
{
    const bool oneTree = m_resultProjectId > 0;
    switch (subset) {
    case OnInat: return tr("On iNaturalist");
    case InTrees: return oneTree ? tr("In this tree") : tr("In my trees");
    case InBoth: return tr("In both");
    case OnInatNotInTree: return tr("On iNat, not in tree");
    case OnInatNotInLibrary: return tr("On iNat, not in library");
    case InTreeNotOnInat: return tr("In tree, not on iNat");
    default: return tr("all");
    }
}

void InatComparePage::updateLocalityEnabled()
{
    const int pid = m_treeCombo->projectId();
    m_restrictToLocality->setEnabled(
        pid > 0 && m_app.taxonomyStore().projectPlaceInatId(pid).value_or(0) > 0);
}

void InatComparePage::compare()
{
    if (m_fetcher->isRunning())
        return;
    const QString observer = m_observerEdit->text().trimmed();
    if (observer.isEmpty()) {
        QMessageBox::information(this, tr("Compare Species"),
                                 tr("Enter an iNaturalist username to compare first."));
        m_observerEdit->setFocus();
        return;
    }
    m_account.commit();   // applies the account's API token, if any

    const int pid = m_treeCombo->projectId();
    const qint64 groupId = m_taxonLimit->taxonId();
    const QList<int> projects = pid > 0 ? QList<int>{pid} : m_treeCombo->allProjectIds();
    QSet<qint64> treeLeaves;
    for (int project : projects) {
        for (const auto &leaf : m_app.taxonomyStore().projectLeafPhotos(project, groupId))
            treeLeaves.insert(leaf.inatId);
    }

    inat::InatSpeciesListFetcher::Request request;
    request.userLogin = observer;
    request.taxonId = groupId;
    request.placeId = m_restrictToLocality->isEnabled() && m_restrictToLocality->isChecked()
                          ? m_app.taxonomyStore().projectPlaceInatId(pid).value_or(0)
                          : 0;
    request.quality = net::ObservationQuality(m_qualityCombo->currentData().toInt());
    request.treeLeafIds = treeLeaves.values();
    m_pendingTreeLeaves = request.treeLeafIds;

    m_resultRank = m_rankCombo->currentData().toString();
    m_resultObserver = observer;
    m_resultProjectId = pid;
    m_resultGroupLabel = groupId > 0 ? m_taxonLimit->label() : QString();

    // A name filter typed for the previous results would otherwise silently
    // hide some or all of the new ones.
    m_filterEdit->clear();

    m_compareButton->setEnabled(false);
    m_compared = true;
    m_result = {};
    showResult();
    runStrip()->start(tr("Comparing…"));
    m_fetcher->start(request);
    updateCard();
}

void InatComparePage::onFetchFinished(bool ok, const QString &error,
                                      QList<net::SpeciesCount> inatLeaves,
                                      QHash<qint64, taxonomy::Taxon> known)
{
    m_compareButton->setEnabled(true);
    if (!ok) {
        const bool cancelled = error == QLatin1String("cancelled");
        runStrip()->finish(cancelled ? tr("Comparison stopped.") : tr("Comparison failed: %1").arg(error));
        updateCard();
        emit statusMessage(cancelled ? tr("Comparison stopped.")
                                     : tr("Comparing with iNaturalist failed: %1").arg(error),
                           cancelled ? 4000 : 10000);
        return;
    }

    inat::LibraryPresence presence(m_app.database().connectionName());
    presence.load();
    m_result = inat::compare(inatLeaves, m_pendingTreeLeaves, known, m_resultRank,
                             [&presence](qint64 id, const QString &name, const QString &common) {
                                 return presence.inLibrary(id, name, common);
                             });
    showResult();
    runStrip()->finish(tr("Compared %n taxa.", nullptr, int(m_result.rows.size())));
    emit statusMessage(tr("Compared %n taxa.", nullptr, int(m_result.rows.size())), 6000);
    updateCard();
}

void InatComparePage::showResult()
{
    QList<int> counts(SubsetCount, 0);
    m_model->removeRows(0, m_model->rowCount());
    for (const inat::ComparisonRow &row : std::as_const(m_result.rows)) {
        const int flags = flagsOf(row);
        for (int subset = OnInat; subset < SubsetCount; ++subset) {
            if (inSubset(flags, subset))
                ++counts[subset];
        }

        auto *name = new QStandardItem(row.name);
        name->setData(row.inatId, IdRole);
        name->setData(flags, FlagsRole);
        auto *observations = new QStandardItem;
        observations->setData(row.inatObservations, Qt::DisplayRole);
        auto mark = [](bool on) {
            auto *item = new QStandardItem(on ? QStringLiteral("✓") : QStringLiteral("–"));
            item->setTextAlignment(Qt::AlignCenter);
            return item;
        };
        m_model->appendRow({name, new QStandardItem(row.commonName), observations,
                            mark(row.inTree), mark(row.inLibrary)});
    }

    const bool hasResult = !m_resultRank.isEmpty() && !m_result.rows.isEmpty();
    for (int i = 0; i < m_showCombo->count(); ++i) {
        const int subset = m_showCombo->itemData(i).toInt();
        const QString label = tr("Show: %1").arg(subsetLabel(subset));
        m_showCombo->setItemText(i, hasResult && subset != AllRows
                                        ? QStringLiteral("%1 (%2)").arg(label, QLocale().toString(counts[subset]))
                                        : label);
    }
    m_exportButton->setEnabled(!m_result.rows.isEmpty());

    m_note->setVisible(hasResult && m_result.unplacedTaxa > 0);
    if (m_result.unplacedTaxa > 0)
        m_note->setText(tr("%n observed taxa (%1 observations) couldn't be placed at this rank — "
                           "usually because they're identified only above it — and aren't counted.",
                           nullptr, m_result.unplacedTaxa)
                            .arg(m_result.unplacedObservations));
    updateCount();
}

void InatComparePage::updateCount()
{
    if (m_resultRank.isEmpty() || m_result.rows.isEmpty()) {
        header()->setCount(m_compared && !m_fetcher->isRunning() ? tr("No taxa") : QString());
        return;
    }
    const QString rankLabel = m_rankCombo->itemText(m_rankCombo->findData(m_resultRank)).toLower();
    QStringList more{tr("%1's, at %2").arg(m_resultObserver, rankLabel),
                     m_resultProjectId > 0
                         ? tr("with \"%1\"").arg(m_treeCombo->itemText(m_treeCombo->findData(m_resultProjectId)))
                         : tr("with all your trees")};
    if (!m_resultGroupLabel.isEmpty())
        more << tr("within %1").arg(m_resultGroupLabel);
    if (const int hidden = m_model->rowCount() - m_proxy->rowCount(); hidden > 0)
        more << tr("%n hidden", nullptr, hidden);
    header()->setCount(tr("%n taxa", nullptr, m_model->rowCount()),
                       QStringLiteral("\u00B7 ") + more.join(QStringLiteral(" \u00B7 ")));
}

void InatComparePage::updateCard()
{
    m_cardCompare->setEnabled(!m_fetcher->isRunning());
    if (m_model->rowCount() > 0) {
        if (m_proxy->rowCount() == 0)
            showCard(tr("Nothing shown"), tr("The filter or Show hides every taxon."), {m_cardShowAll});
        else
            showList();
        return;
    }
    if (m_fetcher->isRunning())
        showCard(tr("Comparing…"), tr("The taxa show here when iNaturalist has answered."));
    else if (m_observerEdit->text().trimmed().isEmpty())
        showCard(tr("Whose observations?"),
                 tr("Enter your iNaturalist username (or type another observer's above) to compare their "
                    "taxa with your reference trees and library."),
                 {m_cardAccount});
    else if (!m_compared)
        showCard(tr("Compare a list with your trees"),
                 tr("See an observer's taxa on iNaturalist beside your reference trees and photo library — "
                    "for example, species you've recorded on iNaturalist that are missing from a tree. Choose a "
                    "rank and, if you like, a group above, then Compare."),
                 {m_cardCompare});
    else
        showCard(tr("Nothing to compare"),
                 tr("No observations of this observer match, at this rank, in this group or place."));
}

InatComparePage::Row InatComparePage::currentRow() const
{
    const QModelIndex cur = m_table->currentIndex();
    if (!cur.isValid())
        return {};
    const QModelIndex name = m_proxy->mapToSource(cur).siblingAtColumn(ColName);
    return {name.data(IdRole).toLongLong(), name.data().toString(), name.siblingAtColumn(ColCommon).data().toString(),
            name.data(FlagsRole).toInt(), name.siblingAtColumn(ColObservations).data().toInt()};
}

void InatComparePage::updatePanel()
{
    const Row row = currentRow();
    const int pid = m_resultProjectId;
    const bool ownList = m_resultObserver.compare(m_account.username(), Qt::CaseInsensitive) == 0;
    m_showButton->setEnabled(row.id > 0 && pid > 0 && (row.flags & FlagInTree));
    m_addButton->setEnabled(row.id > 0 && pid > 0 && !(row.flags & FlagInTree));
    m_downloadButton->setEnabled(row.id > 0 && ownList && (row.flags & FlagOnInat));
    m_observationsButton->setEnabled(row.id > 0 && (row.flags & FlagOnInat));
    m_openButton->setEnabled(row.id > 0);
    const QString single = pid > 0 ? QString() : tr(" Compare with a single tree to use this.");
    m_showButton->setToolTip(tr("Select it in the reference tree. (Enter)") + single);
    m_addButton->setToolTip(tr("Add it to the tree compared with. (A)") + single);
    if (row.id <= 0) {
        m_largerButton->setEnabled(false);
        m_panel->clear(tr("Select a taxon"));
        return;
    }
    const bool hasCommon = !row.common.isEmpty() && row.common != row.name;
    QList<PhotoPanel::Badge> badges;
    badges.append(row.flags & FlagOnInat ? PhotoPanel::Badge{PhotoPanel::Tone::Accent, tr("On iNaturalist")}
                                         : PhotoPanel::Badge{PhotoPanel::Tone::Muted, tr("Not on iNaturalist")});
    badges.append(row.flags & FlagInTree ? PhotoPanel::Badge{PhotoPanel::Tone::Ok, tr("In tree")}
                                         : PhotoPanel::Badge{PhotoPanel::Tone::Warn, tr("Not in tree")});
    badges.append(row.flags & FlagInLibrary ? PhotoPanel::Badge{PhotoPanel::Tone::Ok, tr("Photographed")}
                                            : PhotoPanel::Badge{PhotoPanel::Tone::Muted, tr("Not photographed")});
    m_panel->setHeader(hasCommon ? row.common : row.name,
                       hasCommon ? QStringLiteral("<i>%1</i>").arg(row.name.toHtmlEscaped())
                                 : PhotoPanel::muted(tr("No common name")),
                       badges);
    m_panel->setRows({{tr("Observations"),
                       row.flags & FlagOnInat ? tr("%n by %1", nullptr, row.observations).arg(m_resultObserver.toHtmlEscaped())
                                              : PhotoPanel::muted(tr("None")),
                       {}}});
    const taxonomy::TaxonomyStore::TaxonPhoto photo = m_app.taxonomyStore().taxonPhoto(row.id);
    m_largerButton->setEnabled(!photo.photoUrl.isEmpty());
    m_panel->setPhotos(photo.photoUrl.isEmpty() ? QList<InatObservationPanel::Photo>{}
                                                : QList<InatObservationPanel::Photo>{{photo.photoUrl, {}, {}}});
}

void InatComparePage::showInTree()
{
    const Row row = currentRow();
    if (row.id > 0 && m_resultProjectId > 0 && (row.flags & FlagInTree))
        emit showInTreeRequested(m_resultProjectId, row.id);
}

void InatComparePage::addToTree()
{
    const Row row = currentRow();
    if (row.id > 0 && m_resultProjectId > 0 && !(row.flags & FlagInTree))
        emit addToTreeRequested(m_resultProjectId, row.id, row.name);
}

void InatComparePage::downloadMine()
{
    const Row row = currentRow();
    const bool ownList = m_resultObserver.compare(m_account.username(), Qt::CaseInsensitive) == 0;
    if (row.id > 0 && ownList && (row.flags & FlagOnInat))
        emit downloadTaxonRequested(row.id, row.common.isEmpty() ? row.name : tr("%1 (%2)").arg(row.name, row.common));
}

void InatComparePage::viewObservations()
{
    const Row row = currentRow();
    if (row.id <= 0)
        return;
    QUrl url(QStringLiteral("https://www.inaturalist.org/observations"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("user_id"), m_resultObserver);
    q.addQueryItem(QStringLiteral("taxon_id"), QString::number(row.id));
    url.setQuery(q);
    QDesktopServices::openUrl(url);
}

void InatComparePage::openTaxon()
{
    const Row row = currentRow();
    if (row.id > 0)
        QDesktopServices::openUrl(QUrl(QStringLiteral("https://www.inaturalist.org/taxa/%1").arg(row.id)));
}

void InatComparePage::viewLarger()
{
    const Row row = currentRow();
    if (row.id <= 0)
        return;
    const taxonomy::TaxonomyStore::TaxonPhoto photo = m_app.taxonomyStore().taxonPhoto(row.id);
    if (photo.photoUrl.isEmpty())
        return;
    if (!m_photoDialog)
        m_photoDialog = new ReferencePhotoDialog(m_app.photoCache(), this);
    m_photoDialog->showTaxon(row.id, row.name, row.common, photo.photoUrl, photo.attribution);
    m_photoDialog->show();
    m_photoDialog->raise();
}

void InatComparePage::showContextMenu(const QPoint &pos)
{
    const QModelIndex proxyIndex = m_table->indexAt(pos);
    if (!proxyIndex.isValid())
        return;
    const QModelIndex nameIndex = m_proxy->mapToSource(proxyIndex).siblingAtColumn(ColName);
    const qint64 id = nameIndex.data(IdRole).toLongLong();
    const int flags = nameIndex.data(FlagsRole).toInt();
    const QString name = nameIndex.data().toString();
    const QString common = nameIndex.siblingAtColumn(ColCommon).data().toString();
    const QString label = common.isEmpty() ? name : tr("%1 (%2)").arg(name, common);

    QMenu menu(this);
    QAction *observations =
        menu.addAction(tr("View %1's Observations on iNaturalist").arg(m_resultObserver));
    connect(observations, &QAction::triggered, this, [this, id] {
        QUrl url(QStringLiteral("https://www.inaturalist.org/observations"));
        QUrlQuery q;
        q.addQueryItem(QStringLiteral("user_id"), m_resultObserver);
        q.addQueryItem(QStringLiteral("taxon_id"), QString::number(id));
        url.setQuery(q);
        QDesktopServices::openUrl(url);
    });
    observations->setEnabled(flags & FlagOnInat);
    menu.addAction(tr("Open Taxon on iNaturalist"), this, [id] {
        QDesktopServices::openUrl(
            QUrl(QStringLiteral("https://www.inaturalist.org/taxa/%1").arg(id)));
    });

    menu.addSeparator();
    const int pid = m_resultProjectId;
    QAction *show = menu.addAction(tr("Show in Reference Tree"), this,
                                   [this, pid, id] { emit showInTreeRequested(pid, id); });
    show->setEnabled(pid > 0 && (flags & FlagInTree));
    QAction *add = menu.addAction(tr("Add to Reference Tree"), this,
                                  [this, pid, id, name] { emit addToTreeRequested(pid, id, name); });
    add->setEnabled(pid > 0 && !(flags & FlagInTree));
    if (pid <= 0) {
        show->setToolTip(tr("Compare with a single tree to use this."));
        add->setToolTip(tr("Compare with a single tree to use this."));
        menu.setToolTipsVisible(true);
    }

    const bool ownList =
        m_resultObserver.compare(m_account.username(), Qt::CaseInsensitive) == 0;
    if (ownList) {
        menu.addSeparator();
        QAction *download = menu.addAction(tr("Download My Observations of This Taxon"), this,
                                           [this, id, label] {
                                               emit downloadTaxonRequested(id, label);
                                           });
        download->setEnabled(flags & FlagOnInat);
    }
    menu.exec(m_table->viewport()->mapToGlobal(pos));
}

void InatComparePage::exportCsv()
{
    const QString suggested = QDir::home().filePath(
        QStringLiteral("%1-%2-comparison.csv").arg(m_resultObserver, m_resultRank));
    const QString path = QFileDialog::getSaveFileName(this, tr("Export Comparison"), suggested,
                                                      tr("CSV files (*.csv)"));
    if (path.isEmpty())
        return;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        QMessageBox::warning(this, tr("Export Comparison"),
                             tr("Could not write %1: %2").arg(path, file.errorString()));
        return;
    }
    QTextStream out(&file);
    out << "iNat taxon id,Taxon,Common name,iNat observations,In tree,In library\n";
    for (int r = 0; r < m_proxy->rowCount(); ++r) {
        const QModelIndex name = m_proxy->mapToSource(m_proxy->index(r, ColName));
        const int flags = name.data(FlagsRole).toInt();
        out << name.data(IdRole).toLongLong() << ',' << csvField(name.data().toString()) << ','
            << csvField(name.siblingAtColumn(ColCommon).data().toString()) << ','
            << name.siblingAtColumn(ColObservations).data().toInt() << ','
            << ((flags & FlagInTree) ? "yes" : "no") << ','
            << ((flags & FlagInLibrary) ? "yes" : "no") << '\n';
    }
    emit statusMessage(tr("Exported %n row(s) to %1.", nullptr, m_proxy->rowCount()).arg(path),
                       6000);
}

} // namespace pl
