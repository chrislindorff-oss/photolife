#include "ui/InatCheckIdsPage.h"

#include "app/Application.h"
#include "net/INatClient.h"
#include "settings/Settings.h"
#include "thumb/ThumbnailCache.h"
#include "ui/EmptyCard.h"
#include "ui/InatObservationPanel.h"
#include "ui/InatToolsView.h"
#include "ui/RunStrip.h"
#include "ui/TabHeader.h"
#include "ui/Theme.h"

#include <QDesktopServices>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QToolButton>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace pl {
namespace {
enum Column { PhotoColumn, MineColumn, TheirsColumn, VerdictColumn, QualityColumn, IdsColumn, ColumnCount };
constexpr int kObservationRole = Qt::UserRole + 1;
constexpr int kIconPx = 56;

// "Longleaf Wattle (Acacia longifolia)", with the rank when it isn't a
// species: a genus, or a complex of the same name, is then told apart.
QString nameText(const QString &common, const QString &scientific, const QString &rank)
{
    if (scientific.isEmpty())
        return QStringLiteral("—");
    QString text = common.isEmpty() || common == scientific ? scientific : QStringLiteral("%1 (%2)").arg(common, scientific);
    if (!rank.isEmpty() && rank != QLatin1String("species"))
        text += QStringLiteral(" · ") + rank;
    return text;
}

QString qualityText(const QString &grade)
{
    if (grade == QLatin1String("research"))
        return QObject::tr("Research grade");
    if (grade == QLatin1String("needs_id"))
        return QObject::tr("Needs ID");
    if (grade == QLatin1String("casual"))
        return QObject::tr("Casual");
    return grade;
}
} // namespace

InatCheckIdsPage::InatCheckIdsPage(Application &app, InatAccountBar &account, QWidget *parent)
    : InatTabPage(tr("Filter by name…"), parent), m_app(app), m_account(account)
{
    // ---- The query strip: what it does, and Check Now.
    auto *intro = new QLabel(tr("Your photos that are on iNaturalist (uploaded from here, or downloaded from there), "
                                "set against what the community has made of them since. Nothing is changed on "
                                "iNaturalist."),
                             this);
    intro->setWordWrap(true);
    intro->setMinimumWidth(1);
    m_check = new QPushButton(tr("Check Now"), this);
    m_check->setDefault(true);
    connect(m_check, &QPushButton::clicked, this, &InatCheckIdsPage::check);
    QHBoxLayout *top = addQueryRow();
    top->addWidget(intro, 1);
    top->addWidget(m_check);
    runStrip()->setStoppable(false);   // a few quick pages

    // ---- The header.
    m_differencesOnly = header()->addToggle(tr("Only differences"),
                                            tr("Only the observations where iNaturalist's name differs from yours."),
                                            true);
    connect(m_differencesOnly, &QAbstractButton::toggled, this, &InatCheckIdsPage::fill);
    connect(header()->filter(), &QLineEdit::textChanged, this, &InatCheckIdsPage::applyFilter);

    // ---- The list.
    m_tree = new QTreeWidget(this);
    m_tree->setColumnCount(ColumnCount);
    m_tree->setHeaderLabels({tr("Photo"), tr("Your name"), tr("iNaturalist's name"), tr(""), tr("Quality"),
                             tr("IDs")});
    m_tree->setRootIsDecorated(false);
    m_tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_tree->setIconSize(QSize(kIconPx, kIconPx));
    m_tree->setSortingEnabled(true);
    m_tree->header()->setSectionResizeMode(MineColumn, QHeaderView::Stretch);
    m_tree->header()->setSectionResizeMode(TheirsColumn, QHeaderView::Stretch);
    m_tree->header()->resizeSection(PhotoColumn, kIconPx + 24);
    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, &InatCheckIdsPage::updatePanel);
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this] { openSelected(); });
    setList(m_tree, m_tree);

    // ---- The panel.
    m_use = new QPushButton(tr("Use iNaturalist's Name"), this);
    m_use->setToolTip(tr("Give the photos here iNaturalist's name for them, as Match with iNat Observation does. (U)"));
    connect(m_use, &QPushButton::clicked, this, &InatCheckIdsPage::useSelected);
    m_keep = new QPushButton(tr("Keep Mine"), this);
    m_keep->setToolTip(tr("Leave your name, and don't show this again unless iNaturalist's name changes. (K)"));
    connect(m_keep, &QPushButton::clicked, this, &InatCheckIdsPage::keepSelected);
    m_open = new QPushButton(tr("Open on iNaturalist"), this);
    m_open->setToolTip(tr("The observation's page, in your browser. (O)"));
    connect(m_open, &QPushButton::clicked, this, &InatCheckIdsPage::openSelected);
    m_panel = new InatObservationPanel(nullptr, &m_app.thumbnails(), this);
    m_panel->addActions({{m_use}, {m_keep}, {m_open}},
                        {{{QStringLiteral("U"), tr("use theirs")}, {QStringLiteral("K"), tr("keep mine")}},
                         {{QStringLiteral("O"), tr("iNaturalist")}, {QStringLiteral("/"), tr("filter")}},
                         {{QStringLiteral("P"), tr("panel")}}},
                        tr("Single keys work while the list has the keyboard. ? lists them all."));
    setPanel(m_panel);
    const auto click = [](QPushButton *b) {
        return [b] {
            if (b->isEnabled())
                b->click();
        };
    };
    setKeys({
        {Qt::Key_U, QStringLiteral("U"), tr("Use iNaturalist's name for the selected photos."), click(m_use)},
        {Qt::Key_K, QStringLiteral("K"), tr("Keep your name."), click(m_keep)},
        {Qt::Key_O, QStringLiteral("O"), tr("Open the observation on iNaturalist."), click(m_open)},
    });

    // ---- The card.
    m_cardCheck = card()->addButton(tr("Check Now"));
    connect(m_cardCheck, &QPushButton::clicked, this, &InatCheckIdsPage::check);
    m_cardShowAll = card()->addButton(tr("Show All"));
    connect(m_cardShowAll, &QPushButton::clicked, this, [this] { m_differencesOnly->setChecked(false); });
    m_cardClear = card()->addButton(tr("Clear Filter"));
    connect(m_cardClear, &QPushButton::clicked, this, [this] { header()->filter()->clear(); });

    connect(&m_app.thumbnails(), &thumb::ThumbnailCache::ready, this, [this](const QString &key, int px) {
        if (px != thumb::ThumbnailCache::kGridPx)
            return;
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
            QTreeWidgetItem *item = m_tree->topLevelItem(i);
            if (item->data(PhotoColumn, Qt::UserRole).toString() == key)
                item->setIcon(PhotoColumn, QIcon(m_app.thumbnails().thumbnail(key, item->data(PhotoColumn, Qt::UserRole + 1).toString(),
                                                                              thumb::ThumbnailCache::kGridPx)));
        }
    });
    refreshLocal();
    updatePanel();
}

QString InatCheckIdsPage::keptKey(qint64 observationId, qint64 taxonId)
{
    return QStringLiteral("%1:%2").arg(observationId).arg(taxonId);
}

void InatCheckIdsPage::refreshLocal()
{
    m_linked = inat::linkedObservations(m_app.database().connectionName());
    m_check->setEnabled(!m_linked.isEmpty() && !m_checking);
    fill();
}

void InatCheckIdsPage::check()
{
    m_account.commit();
    refreshLocal();
    m_toFetch.clear();
    for (const inat::LinkedObservation &l : std::as_const(m_linked))
        m_toFetch << l.observationId;
    if (m_toFetch.isEmpty())
        return;
    m_theirs.clear();
    ++m_generation;
    m_checking = true;
    m_check->setEnabled(false);
    runStrip()->start(tr("Asking iNaturalist…"), int(m_toFetch.size()));
    fill();
    fetchNext();
}

void InatCheckIdsPage::fetchNext()
{
    if (m_toFetch.isEmpty()) {
        m_checking = false;
        m_check->setEnabled(true);
        runStrip()->finish();
        fill();
        return;
    }
    const int total = int(m_theirs.size() + m_toFetch.size());
    runStrip()->progress(int(m_theirs.size()), total,
                         tr("Asking iNaturalist… %1 of %2").arg(m_theirs.size()).arg(total));
    const QList<qint64> batch = m_toFetch.mid(0, net::INatClient::kMaxObservationsPerCall);
    m_toFetch.remove(0, batch.size());
    const int generation = m_generation;
    QPointer<InatCheckIdsPage> self(this);
    m_app.inat().fetchObservations(batch, [self, generation, batch](net::Outcome<QList<taxonomy::Observation>> out) {
        if (!self || generation != self->m_generation)
            return;
        if (!out.ok()) {
            self->m_checking = false;
            self->m_check->setEnabled(true);
            self->runStrip()->finish(tr("iNaturalist couldn't be asked: %1").arg(out.error));
            self->updateCard();
            return;
        }
        for (const taxonomy::Observation &o : std::as_const(out.value))
            self->m_theirs.insert(o.id, o);
        self->fetchNext();
    });
}

void InatCheckIdsPage::fill()
{
    m_tree->setSortingEnabled(false);
    m_tree->clear();
    const QStringList kept = m_app.settings().inatKeptIdentifications();
    const ThemeColors &t = themeColors(currentThemeVariant());
    int differ = 0, gone = 0, hiddenKept = 0;
    for (const inat::LinkedObservation &l : std::as_const(m_linked)) {
        const auto it = m_theirs.constFind(l.observationId);
        if (it == m_theirs.cend()) {
            if (!m_theirs.isEmpty())
                ++gone;   // deleted on iNaturalist, or not visible
            continue;
        }
        const taxonomy::Observation &theirs = *it;
        const inat::IdVerdict verdict = inat::compareIds(l, theirs);
        const bool differs = verdict != inat::IdVerdict::Same && verdict != inat::IdVerdict::NoName;
        differ += differs ? 1 : 0;
        if (differs && kept.contains(keptKey(l.observationId, theirs.taxonInatId))) {
            ++hiddenKept;
            continue;
        }
        if (m_differencesOnly->isChecked() && !differs)
            continue;
        auto *item = new QTreeWidgetItem(m_tree);
        item->setData(PhotoColumn, Qt::UserRole, l.previewHash);
        item->setData(PhotoColumn, Qt::UserRole + 1, l.previewPath);
        item->setIcon(PhotoColumn, QIcon(m_app.thumbnails().thumbnail(l.previewHash, l.previewPath,
                                                                        thumb::ThumbnailCache::kGridPx)));
        item->setData(PhotoColumn, kObservationRole, l.observationId);
        item->setText(MineColumn, nameText(l.mineCommonName, l.mineName, l.mineRank));
        item->setText(TheirsColumn, nameText(theirs.taxonCommonName, theirs.taxonName, theirs.taxonRank));
        item->setText(VerdictColumn, inat::verdictText(verdict));
        item->setData(VerdictColumn, Qt::UserRole, int(verdict));
        item->setText(QualityColumn, qualityText(theirs.qualityGrade));
        item->setText(IdsColumn, theirs.identificationsCount > 0
                                     ? tr("%1 of %2 agree").arg(theirs.agreements).arg(theirs.identificationsCount)
                                     : QString());
        item->setToolTip(MineColumn, tr("%n photo(s) here", nullptr, int(l.captureIds.size())));
        if (differs)
            item->setForeground(VerdictColumn, verdict == inat::IdVerdict::Different ? t.statusUnmatched : t.primaryAccent);
        item->setSizeHint(PhotoColumn, QSize(kIconPx + 8, kIconPx + 8));
    }
    m_tree->setSortingEnabled(true);
    m_tree->resizeColumnToContents(VerdictColumn);
    m_differ = differ;
    m_hiddenKept = hiddenKept;
    m_gone = gone;
    applyFilter();
}

void InatCheckIdsPage::applyFilter()
{
    const QString text = header()->filter()->text().trimmed();
    int shown = 0;
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = m_tree->topLevelItem(i);
        const bool match = text.isEmpty() || item->text(MineColumn).contains(text, Qt::CaseInsensitive)
                           || item->text(TheirsColumn).contains(text, Qt::CaseInsensitive);
        item->setHidden(!match);
        shown += match ? 1 : 0;
    }
    // The count: what was checked, and what of it differs.
    if (m_theirs.isEmpty()) {
        header()->setCount(m_linked.isEmpty() ? QString()
                                              : tr("%n observation(s) with photos here", nullptr, int(m_linked.size())));
    }
    else {
        QStringList more{tr("%n differ", nullptr, m_differ)};
        if (m_hiddenKept > 0)
            more << tr("%n kept", nullptr, m_hiddenKept);
        if (m_gone > 0)
            more << tr("%n not found", nullptr, m_gone);
        if (const int hidden = m_tree->topLevelItemCount() - shown; hidden > 0)
            more << tr("%n hidden", nullptr, hidden);
        header()->setCount(tr("%n observation(s) checked", nullptr, int(m_theirs.size())),
                           QStringLiteral("\u00B7 ") + more.join(QStringLiteral(" \u00B7 ")));
        header()->setToolTip(tr("Kept: you kept your name; shown again if iNaturalist's changes. Not found: deleted "
                                "on iNaturalist, or private."));
    }
    updateCard();
    updatePanel();
}

void InatCheckIdsPage::updateCard()
{
    m_cardCheck->setEnabled(!m_checking && !m_linked.isEmpty());
    int shown = 0;
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i)
        shown += m_tree->topLevelItem(i)->isHidden() ? 0 : 1;
    if (shown > 0)
        showList();
    else if (m_linked.isEmpty())
        showCard(tr("Nothing to check yet"),
                 tr("None of your photos here are linked to iNaturalist observations yet. Upload some, or "
                    "download your observations, and they can be checked here."));
    else if (m_checking)
        showCard(tr("Asking iNaturalist…"), tr("What the community has made of your observations shows here."));
    else if (m_theirs.isEmpty())
        showCard(tr("What does iNaturalist say now?"),
                 tr("%n of your observations have photos here. Check Now asks iNaturalist what the community has "
                    "made of them since — narrowed down, taken up a level, or changed.",
                    nullptr, int(m_linked.size())),
                 {m_cardCheck});
    else if (m_tree->topLevelItemCount() > 0)
        showCard(tr("Nothing shown"), tr("No name matches the filter."), {m_cardClear});
    else if (m_differencesOnly->isChecked())
        showCard(tr("iNaturalist agrees"),
                 m_differ == 0 ? tr("iNaturalist's name is yours for every observation checked.")
                               : tr("The differences left are ones you've kept."),
                 {m_cardShowAll});
    else
        showCard(tr("Nothing to show"), tr("None of the observations could be found on iNaturalist."));
}

void InatCheckIdsPage::updatePanel()
{
    const QList<QTreeWidgetItem *> rows = selectedRows();
    bool usable = false;
    for (QTreeWidgetItem *item : rows) {
        const auto verdict = inat::IdVerdict(item->data(VerdictColumn, Qt::UserRole).toInt());
        usable = usable || (verdict != inat::IdVerdict::Same && verdict != inat::IdVerdict::NoName);
    }
    m_use->setEnabled(usable);
    m_keep->setEnabled(usable);
    m_open->setEnabled(!rows.isEmpty());
    if (rows.isEmpty()) {
        m_panel->clear(tr("Select an observation"));
        return;
    }
    if (rows.size() > 1) {
        m_panel->setPhotos({});
        m_panel->setHeader(tr("%n observations selected", nullptr, int(rows.size())), {});
        m_panel->setRows({});
        return;
    }
    QTreeWidgetItem *item = rows.first();
    const qint64 id = item->data(PhotoColumn, kObservationRole).toLongLong();
    const auto verdict = inat::IdVerdict(item->data(VerdictColumn, Qt::UserRole).toInt());
    const bool differs = verdict != inat::IdVerdict::Same && verdict != inat::IdVerdict::NoName;
    const taxonomy::Observation theirs = m_theirs.value(id);
    QList<PhotoPanel::Badge> badges;
    badges.append({!differs                                   ? PhotoPanel::Tone::Ok
                   : verdict == inat::IdVerdict::Different ? PhotoPanel::Tone::Error
                                                              : PhotoPanel::Tone::Accent,
                   item->text(VerdictColumn)});
    if (!item->text(QualityColumn).isEmpty())
        badges.append({theirs.qualityGrade == QLatin1String("research") ? PhotoPanel::Tone::Ok : PhotoPanel::Tone::Muted,
                       item->text(QualityColumn)});
    const bool common = !theirs.taxonCommonName.isEmpty() && theirs.taxonCommonName != theirs.taxonName;
    m_panel->setHeader(common ? theirs.taxonCommonName : theirs.taxonName,
                       common ? QStringLiteral("<i>%1</i>").arg(theirs.taxonName.toHtmlEscaped()) : QString(), badges);
    QList<PhotoPanel::Row> details{{tr("Your name"), item->text(MineColumn).toHtmlEscaped(), {}},
                                   {tr("iNaturalist's"), item->text(TheirsColumn).toHtmlEscaped(), {}}};
    if (!item->text(IdsColumn).isEmpty())
        details.append({tr("Identifications"), item->text(IdsColumn).toHtmlEscaped(), {}});
    details.append({tr("Observation"), QStringLiteral("#%1").arg(id), {}});
    m_panel->setRows(details);
    m_panel->setPhotos({{{}, item->data(PhotoColumn, Qt::UserRole).toString(),
                         item->data(PhotoColumn, Qt::UserRole + 1).toString()}});
}

QList<QTreeWidgetItem *> InatCheckIdsPage::selectedRows() const
{
    return m_tree->selectedItems();
}

void InatCheckIdsPage::useSelected()
{
    for (QTreeWidgetItem *item : selectedRows()) {
        const qint64 obs = item->data(PhotoColumn, kObservationRole).toLongLong();
        const auto verdict = inat::IdVerdict(item->data(VerdictColumn, Qt::UserRole).toInt());
        if (verdict == inat::IdVerdict::Same || verdict == inat::IdVerdict::NoName)
            continue;
        for (const inat::LinkedObservation &l : std::as_const(m_linked)) {
            if (l.observationId == obs && m_theirs.contains(obs))
                emit useInaturalistName(l.captureIds, m_theirs.value(obs));
        }
    }
}

void InatCheckIdsPage::keepSelected()
{
    QStringList kept = m_app.settings().inatKeptIdentifications();
    for (QTreeWidgetItem *item : selectedRows()) {
        const qint64 obs = item->data(PhotoColumn, kObservationRole).toLongLong();
        if (m_theirs.contains(obs))
            kept << keptKey(obs, m_theirs.value(obs).taxonInatId);
    }
    kept.removeDuplicates();
    m_app.settings().setInatKeptIdentifications(kept);
    fill();
}

void InatCheckIdsPage::openSelected()
{
    const QList<QTreeWidgetItem *> rows = selectedRows();
    for (QTreeWidgetItem *item : rows.mid(0, 10))
        QDesktopServices::openUrl(QUrl(QStringLiteral("https://www.inaturalist.org/observations/%1")
                                           .arg(item->data(PhotoColumn, kObservationRole).toLongLong())));
}

} // namespace pl
