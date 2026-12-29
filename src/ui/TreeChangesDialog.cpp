#include "ui/TreeChangesDialog.h"

#include "ui/DialogParts.h"
#include "ui/RowDelegate.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QMap>
#include <QLabel>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace pl {
namespace {

enum Column { TaxonColumn, ActionColumn };

QString nameOf(const QString &name, const QString &common)
{
    return common.isEmpty() ? name : QStringLiteral("%1 · %2").arg(name, common);
}

} // namespace

TreeChangesDialog::TreeChangesDialog(const QList<taxonomy::TreeChange> &changes, const QString &treeName,
                                     const QString &placeName, QWidget *parent)
    : QDialog(parent), m_changes(changes)
{
    setWindowTitle(tr("Tree Changes on iNaturalist"));
    const QString where = placeName.isEmpty() ? tr("anywhere") : placeName;
    setObjectName(QStringLiteral("treeChangesDialog"));
    auto *intro = dialogIntro(
        tr("Refreshing <b>%1</b> found these taxa changed on iNaturalist, or no longer listed. Nothing changes "
           "until you choose what to do and Apply; <i>Ask again later</i> leaves a taxon as it is until the next "
           "refresh. Prune takes a taxon out of this tree (its photos stay in the library); Move re-points its "
           "photos and learned names to the new name.")
            .arg(treeName.toHtmlEscaped()),
        this);
    m_summary = dialogSummary(this);
    m_summary->setObjectName(QStringLiteral("treeChangesSummary"));

    m_tree = new QTreeWidget(this);
    m_tree->setObjectName(QStringLiteral("treeChangesList"));
    m_tree->setColumnCount(2);
    m_tree->setHeaderHidden(true);
    m_tree->setRootIsDecorated(false);
    m_tree->setIndentation(0);
    m_tree->setSelectionMode(QAbstractItemView::NoSelection);
    m_tree->setFocusPolicy(Qt::NoFocus);
    useRows(m_tree);
    m_tree->header()->setStretchLastSection(false);
    m_tree->header()->setSectionResizeMode(TaxonColumn, QHeaderView::Stretch);
    m_tree->header()->setSectionResizeMode(ActionColumn, QHeaderView::Fixed);
    m_tree->header()->resizeSection(ActionColumn, 280);

    const QStringList headings = {tr("Renamed"), tr("Split"), tr("Retired"),
                                  tr("No longer recorded in %1").arg(where),
                                  tr("Subspecies with no records in %1").arg(where), tr("Empty groups")};
    const QStringList tones = {QStringLiteral("accent"), QStringLiteral("accent"), QStringLiteral("warn"),
                               QStringLiteral("warn"), QStringLiteral("muted"), QStringLiteral("muted")};
    const QStringList chipNames = {tr("renamed"), tr("split"), tr("retired"), tr("not recorded"),
                                   tr("no records"), tr("empty")};
    QMap<int, int> perKind;
    for (const taxonomy::TreeChange &c : std::as_const(m_changes))
        ++perKind[int(c.kind)];
    int lastKind = -1;
    for (const taxonomy::TreeChange &c : std::as_const(m_changes)) {
        if (int(c.kind) != lastKind) {
            lastKind = int(c.kind);
            auto *heading = new QTreeWidgetItem(m_tree, {headings.value(lastKind)});
            heading->setFlags(Qt::ItemIsEnabled);
            heading->setData(TaxonColumn, RowDelegate::DetailRole,
                             tr("%n taxon/taxa", nullptr, perKind.value(lastKind)));
            heading->setFirstColumnSpanned(true);
        }
        auto *row = new QTreeWidgetItem(m_tree);
        row->setFlags(Qt::ItemIsEnabled);
        row->setText(TaxonColumn, nameOf(c.taxon.name, c.taxon.commonName));
        QStringList chips{chipNames.value(int(c.kind)) + QLatin1Char('|') + tones.value(int(c.kind))};
        if (!c.taxon.rank.isEmpty() && c.taxon.rank != QLatin1String("species"))
            chips << c.taxon.rank + QStringLiteral("|muted");
        row->setData(TaxonColumn, RowDelegate::ChipsRole, chips);
        row->setData(TaxonColumn, RowDelegate::CountRole,
                     c.taxon.photos > 0 ? tr("%n photo(s)", nullptr, c.taxon.photos) : tr("no photos"));

        QString what;
        switch (c.kind) {
        case taxonomy::TreeChange::Renamed:
            what = tr("now %1").arg(nameOf(c.replacements.first().name, c.replacements.first().commonName));
            break;
        case taxonomy::TreeChange::Split: {
            QStringList names;
            for (const taxonomy::Taxon &t : c.replacements)
                names << t.name;
            what = tr("split into %1").arg(names.join(QStringLiteral(", ")));
            break;
        }
        case taxonomy::TreeChange::Retired:
            what = tr("no longer used on iNaturalist");
            break;
        case taxonomy::TreeChange::NotRecorded:
            what = tr("no verifiable observations there now");
            break;
        case taxonomy::TreeChange::SubspeciesNotRecorded:
            what = tr("none named this far there (most stop at species: check first)");
            break;
        case taxonomy::TreeChange::EmptyGroup:
            what = tr("nothing beneath it in the tree");
            break;
        }
        row->setData(TaxonColumn, RowDelegate::DetailRole, what);
        row->setToolTip(TaxonColumn, what);

        auto *action = new QComboBox;
        action->setObjectName(QStringLiteral("treeChangeAction"));
        action->addItem(tr("Ask again later"), int(Action::Later));
        if (c.kind != taxonomy::TreeChange::Renamed && c.kind != taxonomy::TreeChange::Split)
            action->addItem(tr("Keep"), int(Action::Keep));
        action->addItem(c.kind == taxonomy::TreeChange::EmptyGroup ? tr("Prune (with anything filed under it)")
                                                                    : tr("Prune"),
                        int(Action::Prune));
        for (int i = 0; i < c.replacements.size(); ++i)
            action->addItem(c.taxon.photos > 0 ? tr("Move photos to %1").arg(c.replacements.at(i).name)
                                               : tr("Use %1").arg(c.replacements.at(i).name),
                            int(Action::Move) + 16 * i);
        if (c.kind == taxonomy::TreeChange::Renamed)
            action->setCurrentIndex(action->count() - 1);
        connect(action, &QComboBox::currentIndexChanged, this, &TreeChangesDialog::updateSummary);
        // Centred in the two-line row.
        auto *cell = new QWidget;
        auto *cellLayout = new QVBoxLayout(cell);
        cellLayout->setContentsMargins(4, 0, 10, 0);
        cellLayout->addStretch(1);
        cellLayout->addWidget(action);
        cellLayout->addStretch(1);
        m_tree->setItemWidget(row, ActionColumn, cell);
        m_actions << action;
    }

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Apply"));
    // Subspecies can be many (every one of each species, from anywhere): the
    // ones without photos of yours, all at once.
    int bare = 0;
    for (const taxonomy::TreeChange &c : std::as_const(m_changes))
        bare += c.kind == taxonomy::TreeChange::SubspeciesNotRecorded && c.taxon.photos == 0 ? 1 : 0;
    if (bare > 0) {
        QPushButton *pruneBare = buttons->addButton(tr("Prune %n Subspecies Without Photos", nullptr, bare),
                                                    QDialogButtonBox::ActionRole);
        pruneBare->setToolTip(tr("Sets every subspecies listed here that you have no photos of to Prune. "
                                 "Nothing happens until Apply."));
        connect(pruneBare, &QPushButton::clicked, this, [this] {
            for (int i = 0; i < m_changes.size(); ++i) {
                const taxonomy::TreeChange &c = m_changes.at(i);
                if (c.kind != taxonomy::TreeChange::SubspeciesNotRecorded || c.taxon.photos > 0)
                    continue;
                QComboBox *action = m_actions.at(i);
                action->setCurrentIndex(action->findData(int(Action::Prune)));
            }
            updateSummary();
        });
    }
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(10);
    layout->addWidget(intro);
    layout->addWidget(m_summary);
    layout->addWidget(m_tree, 1);
    layout->addWidget(buttons);
    resize(860, 580);
    updateSummary();
}

void TreeChangesDialog::updateSummary()
{
    int later = 0, keep = 0, prune = 0, move = 0;
    for (const Choice &c : choices()) {
        switch (c.action) {
        case Action::Later: ++later; break;
        case Action::Keep: ++keep; break;
        case Action::Prune: ++prune; break;
        case Action::Move: ++move; break;
        }
    }
    QStringList parts;
    if (move > 0)
        parts << tr("%n moved to a new name", nullptr, move);
    if (prune > 0)
        parts << tr("%n pruned", nullptr, prune);
    if (keep > 0)
        parts << tr("%n kept", nullptr, keep);
    if (later > 0)
        parts << tr("%n asked about again later", nullptr, later);
    m_summary->setText(tr("%n change(s). Apply: ", nullptr, int(m_changes.size())) + parts.join(QStringLiteral(", ")));
}

QList<TreeChangesDialog::Choice> TreeChangesDialog::choices() const
{
    QList<Choice> out;
    for (int i = 0; i < m_changes.size(); ++i) {
        Choice choice;
        choice.change = m_changes.at(i);
        const int data = m_actions.at(i)->currentData().toInt();
        if (data >= int(Action::Move)) {
            choice.action = Action::Move;
            choice.moveTo = choice.change.replacements.value((data - int(Action::Move)) / 16);
        } else {
            choice.action = Action(data);
        }
        out << choice;
    }
    return out;
}

} // namespace pl
