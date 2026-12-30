#include "ui/HotspotSuggestDialog.h"

#include "app/Application.h"
#include "net/INatClient.h"
#include "plan/PlaceOutlines.h"
#include "ui/DialogParts.h"

#include <QDialogButtonBox>
#include <QHeaderView>
#include <QPointer>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace pl {
namespace {
constexpr int kIndexRole = Qt::UserRole + 1;   // into m_candidates

// Sorted by the number in UserRole where there is one.
class SuggestItem : public QTreeWidgetItem
{
public:
    using QTreeWidgetItem::QTreeWidgetItem;
    bool operator<(const QTreeWidgetItem &other) const override
    {
        const int column = treeWidget() ? treeWidget()->sortColumn() : 0;
        const QVariant a = data(column, Qt::UserRole), b = other.data(column, Qt::UserRole);
        if (a.isValid() && b.isValid())
            return a.toDouble() < b.toDouble();
        return QTreeWidgetItem::operator<(other);
    }
};
} // namespace

HotspotSuggestDialog::HotspotSuggestDialog(Application &app, const plan::TripPlan &trip, qint64 root, QWidget *parent)
    : QDialog(parent), m_app(app), m_trip(trip), m_root(root)
{
    setWindowTitle(tr("Suggest Hotspots"));
    setObjectName(QStringLiteral("hotspotSuggestDialog"));
    auto *intro = dialogIntro(tr("Parks and reserves iNaturalist knows inside %1's circle, and the busiest spots its "
                                 "records cluster at, with how many species were recorded at each in the trip's "
                                 "search months. Tick the ones you'll visit.")
                                  .arg(trip.name),
                              this);
    m_list = new QTreeWidget(this);
    m_list->setObjectName(QStringLiteral("hotspotSuggestions"));
    m_list->setHeaderLabels({tr("Where"), tr("Kind"), tr("Species"), tr("From the middle")});
    m_list->setRootIsDecorated(false);
    m_list->setUniformRowHeights(true);
    m_list->header()->setSectionResizeMode(NameColumn, QHeaderView::Stretch);
    m_list->header()->setStretchLastSection(false);
    m_list->setSortingEnabled(true);
    m_list->sortByColumn(SpeciesColumn, Qt::DescendingOrder);
    connect(m_list, &QTreeWidget::itemChanged, this, &HotspotSuggestDialog::updateButtons);
    m_message = new DialogMessage(this);
    m_stop = new QPushButton(tr("Stop"), this);
    m_stop->setObjectName(QStringLiteral("hotspotSuggestStop"));
    connect(m_stop, &QPushButton::clicked, this, &HotspotSuggestDialog::stop);
    m_buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    m_add = m_buttons->addButton(tr("Add Chosen"), QDialogButtonBox::AcceptRole);
    m_add->setObjectName(QStringLiteral("hotspotSuggestAdd"));
    connect(m_buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *bottom = new QHBoxLayout;
    bottom->addWidget(m_stop);
    bottom->addStretch(1);
    bottom->addWidget(m_buttons);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(intro);
    layout->addWidget(m_list, 1);
    layout->addWidget(m_message);
    layout->addLayout(bottom);
    resize(620, 460);
    updateButtons();
}

HotspotSuggestDialog::~HotspotSuggestDialog()
{
    m_run = 0;
}

void HotspotSuggestDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    if (!m_started)
        start();
}

void HotspotSuggestDialog::start()
{
    if (m_started || !m_trip.hasPlace)
        return;
    m_started = true;
    const int run = ++m_runs;
    m_run = run;
    updateButtons();
    m_message->show(tr("Asking iNaturalist about the places inside the circle…"));
    const geo::GeoBox box = plan::boxAround(m_trip.latitude, m_trip.longitude, m_trip.radiusKm);
    QPointer<HotspotSuggestDialog> self(this);
    m_app.inat().placesNearby(box.swLat, box.swLng, box.neLat, box.neLng,
                              [self, run](net::Outcome<QList<taxonomy::Place>> out) {
                                  if (!self || self->m_run != run)
                                      return;
                                  if (!out.ok()) {
                                      self->finish(tr("iNaturalist couldn't be asked: %1").arg(out.error));
                                      return;
                                  }
                                  self->foundPlaces(out.value);
                              });
}

void HotspotSuggestDialog::foundPlaces(const QList<taxonomy::Place> &places)
{
    m_places = places;
    // Not the parks already hotspots of the trip.
    for (const plan::Candidate &c : plan::placeCandidates(places, m_trip.latitude, m_trip.longitude, m_trip.radiusKm)) {
        const bool already = std::any_of(m_trip.hotspots.cbegin(), m_trip.hotspots.cend(),
                                         [&](const plan::Hotspot &h) { return h.placeId == c.placeId; });
        if (already)
            continue;
        m_candidates << c;
        addRow(int(m_candidates.size()) - 1);
    }
    m_tiles = plan::gridTiles(m_trip.latitude, m_trip.longitude, m_trip.radiusKm);
    nextTile(m_run, 0);
}

void HotspotSuggestDialog::nextTile(int run, int at)
{
    if (m_run != run)
        return;
    if (at >= m_tiles.size()) {
        // The busy spots, away from the parks and the hotspots there are.
        QList<plan::Candidate> avoid = m_candidates;
        for (const plan::Hotspot &h : std::as_const(m_trip.hotspots)) {
            plan::Candidate c;
            c.latitude = h.latitude;
            c.longitude = h.longitude;
            c.radiusKm = h.radiusKm;
            avoid << c;
        }
        for (const plan::Candidate &c :
             plan::busySpots(m_cells, m_trip.latitude, m_trip.longitude, m_trip.radiusKm, avoid, m_places)) {
            m_candidates << c;
            addRow(int(m_candidates.size()) - 1);
        }
        countSpecies(run, 0);
        return;
    }
    m_message->show(tr("Looking for where the records cluster: %1 of %2…").arg(at + 1).arg(m_tiles.size()));
    const plan::GridTile tile = m_tiles.at(at);
    QPointer<HotspotSuggestDialog> self(this);
    m_app.inat().observationGrid(tile.zoom, tile.x, tile.y, m_root, m_trip.months(),
                                 [self, run, at](net::Outcome<QList<net::GridCell>> out) {
                                     if (!self || self->m_run != run)
                                         return;
                                     // Each cell once (tiles meet at their edges).
                                     if (out.ok())
                                         for (const net::GridCell &c : std::as_const(out.value)) {
                                             const QString key = QStringLiteral("%1,%2").arg(c.latitude, 0, 'f', 6).arg(c.longitude, 0, 'f', 6);
                                             if (self->m_cellsSeen.contains(key))
                                                 continue;
                                             self->m_cellsSeen.insert(key);
                                             self->m_cells << plan::BusyCell{c.latitude, c.longitude, c.count};
                                         }
                                     self->nextTile(run, at + 1);
                                 });
}

void HotspotSuggestDialog::countSpecies(int run, int at)
{
    if (m_run != run)
        return;
    if (at >= m_candidates.size()) {
        finish(m_candidates.isEmpty() ? tr("Nothing found: iNaturalist knows no parks inside the circle, and has "
                                           "too few records there to find busy spots.")
                                      : tr("%n place(s) found, the most species first.", nullptr,
                                           int(m_candidates.size())));
        return;
    }
    m_message->show(tr("Counting the species at each: %1 of %2 (about %n second(s) left)…", nullptr,
                       int(m_candidates.size()) - at)
                        .arg(at + 1)
                        .arg(m_candidates.size()));
    const plan::Candidate c = m_candidates.at(at);
    QPointer<HotspotSuggestDialog> self(this);
    auto answered = [self, run, at](net::Outcome<net::SpeciesCountsPage> out) {
        if (!self || self->m_run != run)
            return;
        if (out.ok()) {
            self->m_candidates[at].species = out.value.totalResults;
            for (int i = 0; i < self->m_list->topLevelItemCount(); ++i) {
                QTreeWidgetItem *item = self->m_list->topLevelItem(i);
                if (item->data(NameColumn, kIndexRole).toInt() != at)
                    continue;
                const QSignalBlocker block(self->m_list);
                item->setText(SpeciesColumn, QString::number(out.value.totalResults));
                item->setData(SpeciesColumn, Qt::UserRole, out.value.totalResults);
            }
            self->m_list->sortItems(SpeciesColumn, Qt::DescendingOrder);
        }
        self->countSpecies(run, at + 1);
    };
    if (c.isPlace())
        m_app.inat().speciesCountsInPlace(m_root, c.placeId, m_trip.months(), 1, 1, answered);
    else
        m_app.inat().speciesCountsNear(m_root, c.latitude, c.longitude, c.radiusKm, m_trip.months(), 1, 1, answered);
}

void HotspotSuggestDialog::addRow(int index)
{
    const plan::Candidate &c = m_candidates.at(index);
    const QSignalBlocker block(m_list);
    auto *item = new SuggestItem(m_list);
    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
    item->setCheckState(NameColumn, Qt::Unchecked);
    item->setText(NameColumn, c.name);
    item->setData(NameColumn, kIndexRole, index);
    item->setText(KindColumn, c.isPlace() ? tr("Park or reserve") : tr("Busy spot (%n km)", nullptr, c.radiusKm));
    item->setToolTip(KindColumn, c.isPlace() ? tr("iNaturalist's place: searched inside its boundary")
                                             : tr("%n observation(s) in the grid there", nullptr, c.observations));
    item->setText(SpeciesColumn, QStringLiteral("…"));
    item->setData(SpeciesColumn, Qt::UserRole, -1);
    item->setTextAlignment(SpeciesColumn, Qt::AlignRight | Qt::AlignVCenter);
    item->setText(DistanceColumn, tr("%1 km").arg(c.distanceKm, 0, 'f', 1));
    item->setData(DistanceColumn, Qt::UserRole, c.distanceKm);
    item->setTextAlignment(DistanceColumn, Qt::AlignRight | Qt::AlignVCenter);
    for (int col : {KindColumn, SpeciesColumn, DistanceColumn})
        m_list->resizeColumnToContents(col);
}

void HotspotSuggestDialog::stop()
{
    if (!m_run)
        return;
    finish(tr("Stopped: %n place(s) found so far.", nullptr, int(m_candidates.size())));
}

void HotspotSuggestDialog::finish(const QString &note)
{
    m_run = 0;
    m_message->show(note);
    updateButtons();
}

void HotspotSuggestDialog::updateButtons()
{
    bool any = false;
    for (int i = 0; i < m_list->topLevelItemCount(); ++i)
        any = any || m_list->topLevelItem(i)->checkState(NameColumn) == Qt::Checked;
    m_add->setEnabled(any);
    m_stop->setEnabled(m_run > 0);
}

QList<plan::Hotspot> HotspotSuggestDialog::chosen() const
{
    QList<plan::Hotspot> out;
    for (int i = 0; i < m_list->topLevelItemCount(); ++i) {
        const QTreeWidgetItem *item = m_list->topLevelItem(i);
        if (item->checkState(NameColumn) != Qt::Checked)
            continue;
        const plan::Candidate &c = m_candidates.at(item->data(NameColumn, kIndexRole).toInt());
        plan::Hotspot h;
        h.name = c.name;
        h.placeId = c.placeId;
        h.latitude = c.latitude;
        h.longitude = c.longitude;
        h.radiusKm = c.radiusKm;
        if (c.isPlace())
            plan::keepPlaceOutline(c.placeId, c.outline);
        out << h;
    }
    return out;
}

} // namespace pl
