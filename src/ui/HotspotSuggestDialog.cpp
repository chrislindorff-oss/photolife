#include "ui/HotspotSuggestDialog.h"

#include "app/Application.h"
#include "db/Database.h"
#include "geo/GeoShape.h"
#include "net/INatClient.h"
#include "plan/EbirdSightings.h"
#include "plan/PlaceOutlines.h"
#include "ui/DialogParts.h"
#include "ui/EbirdKeyBox.h"

#include <QDialogButtonBox>
#include <QHeaderView>
#include <QPointer>
#include <QLabel>
#include <QPushButton>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace pl {
namespace {
constexpr int kIndexRole = Qt::UserRole + 1;   // into m_candidates

constexpr int kEbirdFirstRole = Qt::UserRole + 2;   // on the Species column: 1 first, 2 after (never mixed)

// Sorted by the number in UserRole where there is one. Species are counted
// differently by eBird (ever) and iNaturalist (the search months), so each
// one's places are kept together.
class SuggestItem : public QTreeWidgetItem
{
public:
    using QTreeWidgetItem::QTreeWidgetItem;
    bool operator<(const QTreeWidgetItem &other) const override
    {
        const int column = treeWidget() ? treeWidget()->sortColumn() : 0;
        if (column == HotspotSuggestDialog::SpeciesColumn || column == HotspotSuggestDialog::ToPhotographColumn) {
            const int g = data(HotspotSuggestDialog::SpeciesColumn, kEbirdFirstRole).toInt();
            const int h = other.data(HotspotSuggestDialog::SpeciesColumn, kEbirdFirstRole).toInt();
            if (g != h)
                return treeWidget()->header()->sortIndicatorOrder() == Qt::AscendingOrder ? g < h : g > h;
        }
        const QVariant a = data(column, Qt::UserRole), b = other.data(column, Qt::UserRole);
        if (a.isValid() && b.isValid())
            return a.toDouble() < b.toDouble();
        return QTreeWidgetItem::operator<(other);
    }
};
// The parks and busy spots: iNaturalist's.
int inatCount(const QList<plan::Candidate> &candidates)
{
    return int(std::count_if(candidates.cbegin(), candidates.cend(),
                             [](const plan::Candidate &c) { return !c.isEbird(); }));
}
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
    m_list->setHeaderLabels({tr("Where"), tr("Kind"), tr("Species"), tr("To photograph"), tr("From the middle")});
    m_list->setColumnHidden(ToPhotographColumn, true);   // until there's an eBird hotspot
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
    m_ebirdLine = new QLabel(this);
    m_ebirdLine->setObjectName(QStringLiteral("ebirdLine"));
    m_ebirdLine->setProperty("keyHint", true);   // muted
    m_ebirdLine->setWordWrap(true);
    m_ebirdLine->setTextFormat(Qt::RichText);
    m_ebirdLine->setTextInteractionFlags(Qt::TextBrowserInteraction);
    m_ebirdLine->setOpenExternalLinks(true);
    m_more = new QPushButton(tr("Show More"), this);
    m_more->setObjectName(QStringLiteral("ebirdMore"));
    m_more->setAutoDefault(false);
    connect(m_more, &QPushButton::clicked, this, &HotspotSuggestDialog::showMoreEbird);
    m_connect = new QPushButton(tr("Connect eBird…"), this);
    m_connect->setObjectName(QStringLiteral("ebirdConnect"));
    m_connect->setAutoDefault(false);
    connect(m_connect, &QPushButton::clicked, this, [this] {
        EbirdConnectDialog connectEbird(m_app, this);
        if (connectEbird.exec() == QDialog::Accepted)
            askEbird();
    });
    for (QWidget *w : std::initializer_list<QWidget *>{m_ebirdLine, m_more, m_connect})
        w->hide();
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
    auto *ebirdRow = new QHBoxLayout;
    ebirdRow->addWidget(m_ebirdLine, 1);
    ebirdRow->addWidget(m_more);
    ebirdRow->addWidget(m_connect);
    layout->addLayout(ebirdRow);
    layout->addLayout(bottom);
    resize(720, 520);
    updateButtons();
}

HotspotSuggestDialog::~HotspotSuggestDialog()
{
    m_run = 0;
    m_ebirdRun = 0;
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
    startEbird();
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
        QList<plan::Candidate> avoid;
        for (const plan::Candidate &c : std::as_const(m_candidates))
            if (!c.isEbird())
                avoid << c;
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
    while (at < m_candidates.size() && m_candidates.at(at).isEbird())
        ++at;   // counted by eBird
    const int found = inatCount(m_candidates);
    if (at >= m_candidates.size()) {
        finish(found == 0 ? tr("Nothing found: iNaturalist knows no parks inside the circle, and has "
                                           "too few records there to find busy spots.")
                                      : (found == 1 ? tr("1 place found.") : tr("%1 places found, the most species first.").arg(found)));
        return;
    }
    m_message->show(tr("Counting the species at each: %1 of %2 (about %n second(s) left)…", nullptr,
                       found - inatCount(m_candidates.mid(0, at)))
                        .arg(inatCount(m_candidates.mid(0, at)) + 1)
                        .arg(found));
    const plan::Candidate c = m_candidates.at(at);
    QPointer<HotspotSuggestDialog> self(this);
    auto answered = [self, run, at](net::Outcome<net::SpeciesCountsPage> out) {
        if (!self || self->m_run != run)
            return;
        if (out.ok()) {
            self->m_candidates[at].species = out.value.totalResults;
            if (QTreeWidgetItem *item = self->itemOf(at)) {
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
    item->setText(KindColumn, c.isEbird()   ? tr("eBird hotspot")
                              : c.isPlace() ? tr("Park or reserve")
                                            : tr("Busy spot (%n km)", nullptr, c.radiusKm));
    item->setToolTip(KindColumn, c.isEbird()
                                     ? tr("A birding hotspot from eBird.org: added as a 1 km circle")
                                     : c.isPlace() ? tr("iNaturalist's place: searched inside its boundary")
                                             : tr("%n observation(s) in the grid there", nullptr, c.observations));
    if (c.isEbird()) {
        item->setText(SpeciesColumn, c.ebirdSpecies == 1 ? tr("1 bird") : tr("%1 birds").arg(c.ebirdSpecies));
        item->setData(SpeciesColumn, Qt::UserRole, c.ebirdSpecies);
        item->setToolTip(SpeciesColumn, tr("Bird species ever recorded there on eBird, in any month"));
        item->setText(ToPhotographColumn, QStringLiteral("…"));
        item->setToolTip(ToPhotographColumn, tr("Birds on eBird's list there that you have no photo of"));
    } else {
        item->setText(SpeciesColumn, QStringLiteral("…"));
        item->setData(SpeciesColumn, Qt::UserRole, -1);
        item->setToolTip(SpeciesColumn, tr("Species recorded there on iNaturalist in the trip's search months"));
        item->setText(ToPhotographColumn, QStringLiteral("\u2013"));
    }
    item->setData(ToPhotographColumn, Qt::UserRole, -1);
    item->setTextAlignment(ToPhotographColumn, Qt::AlignRight | Qt::AlignVCenter);
    // For a birding trip eBird's come first, otherwise after the parks.
    const bool birdTrip = m_root != 0;
    item->setData(SpeciesColumn, kEbirdFirstRole, c.isEbird() == birdTrip ? 1 : 2);
    item->setTextAlignment(SpeciesColumn, Qt::AlignRight | Qt::AlignVCenter);
    item->setText(DistanceColumn, tr("%1 km").arg(c.distanceKm, 0, 'f', 1));
    item->setData(DistanceColumn, Qt::UserRole, c.distanceKm);
    item->setTextAlignment(DistanceColumn, Qt::AlignRight | Qt::AlignVCenter);
    for (int col : {KindColumn, SpeciesColumn, ToPhotographColumn, DistanceColumn})
        m_list->resizeColumnToContents(col);
}

QTreeWidgetItem *HotspotSuggestDialog::itemOf(int index) const
{
    for (int i = 0; i < m_list->topLevelItemCount(); ++i)
        if (m_list->topLevelItem(i)->data(NameColumn, kIndexRole).toInt() == index)
            return m_list->topLevelItem(i);
    return nullptr;
}

void HotspotSuggestDialog::startEbird()
{
    auto decided = [this](bool birds) {
        m_birds = birds;
        if (birds)
            askEbird();
    };
    if (const auto birds = plan::hasBirds(m_app.database().connectionName(), m_root)) {
        decided(*birds);
        return;
    }
    // Not in a tree: iNaturalist knows.
    QPointer<HotspotSuggestDialog> self(this);
    m_app.inat().fetchTaxon(m_root, [self, decided](net::Outcome<net::TaxonDetail> out) {
        if (self && out.ok())
            decided(std::any_of(out.value.ancestors.cbegin(), out.value.ancestors.cend(),
                                [](const taxonomy::Taxon &t) { return t.inatId == plan::kBirds; }));
    });
}

void HotspotSuggestDialog::askEbird()
{
    m_ebirdProblem.clear();
    m_keyRefused = false;
    if (!m_app.ebird().hasApiKey()) {
        updateEbirdLine();
        return;
    }
    const int run = ++m_runs;
    m_ebirdRun = run;
    updateButtons();
    updateEbirdLine(tr("Asking eBird for the birding hotspots…"));
    QPointer<HotspotSuggestDialog> self(this);
    m_app.ebird().hotspotsNear(
        m_trip.latitude, m_trip.longitude, m_trip.radiusKm + 1,   // it's told the middle to 1 km
        [self, run](net::Outcome<QList<net::EbirdHotspot>> out) {
            if (!self || self->m_ebirdRun != run)
                return;
            if (!out.ok()) {
                self->m_keyRefused = out.error == net::EbirdClient::keyRefused();
                self->finishEbird(out.error);
                return;
            }
            const plan::TripPlan &trip = self->m_trip;
            self->m_ebirdSpots.clear();
            for (const net::EbirdHotspot &h : std::as_const(out.value)) {
                const bool already = std::any_of(trip.hotspots.cbegin(), trip.hotspots.cend(),
                                                 [&](const plan::Hotspot &t) { return t.ebirdId == h.id; });
                if (!already && h.species > 0
                    && plan::distanceKm(trip.latitude, trip.longitude, h.latitude, h.longitude) <= trip.radiusKm)
                    self->m_ebirdSpots << h;
            }
            self->m_ebirdRun = 0;
            self->showMoreEbird();
        });
}

void HotspotSuggestDialog::showMoreEbird()
{
    if (m_ebirdRun)
        return;
    const int first = int(m_candidates.size());
    const int end = int(std::min<qsizetype>(m_ebirdSpots.size(), m_ebirdShown + kEbirdShown));
    for (; m_ebirdShown < end; ++m_ebirdShown) {
        const net::EbirdHotspot &h = m_ebirdSpots.at(m_ebirdShown);
        plan::Candidate c;
        c.name = h.name;
        c.ebirdId = h.id;
        c.latitude = h.latitude;
        c.longitude = h.longitude;
        c.radiusKm = 1;
        c.distanceKm = plan::distanceKm(m_trip.latitude, m_trip.longitude, h.latitude, h.longitude);
        c.ebirdSpecies = h.species;
        m_candidates << c;
        addRow(int(m_candidates.size()) - 1);
    }
    m_list->setColumnHidden(ToPhotographColumn, m_ebirdShown == 0);
    m_list->resizeColumnToContents(ToPhotographColumn);   // hidden till now: no width yet
    m_list->sortItems(m_list->sortColumn(), m_list->header()->sortIndicatorOrder());
    if (m_candidates.size() == first) {
        finishEbird();
        return;
    }
    m_ebirdRun = ++m_runs;
    updateButtons();
    withNames(m_ebirdRun);
}

void HotspotSuggestDialog::withNames(int run)
{
    auto next = [this, run] {
        if (!m_names.isEmpty())
            m_photographed = plan::photographedEbirdCodes(m_app.database().connectionName(), m_names);
        countBirds(run, 0);
    };
    if (m_namesTried) {
        next();
        return;
    }
    m_namesTried = true;
    m_names.load();
    if (!m_names.isEmpty() && plan::EbirdNames::isFresh()) {
        next();
        return;
    }
    updateEbirdLine(tr("Getting eBird's bird names (once every few months)…"));
    QPointer<HotspotSuggestDialog> self(this);
    m_app.ebird().taxonomy([self, run, next](net::Outcome<QByteArray> out) {
        if (!self)
            return;
        // Kept even if stopped meanwhile. Not got: the old ones, if any, still do.
        if (!out.ok() || !self->m_names.take(out.value))
            self->m_namesTried = !self->m_names.isEmpty();
        if (self->m_ebirdRun == run)
            next();
    });
}

void HotspotSuggestDialog::countBirds(int run, int at)
{
    if (m_ebirdRun != run)
        return;
    while (at < m_candidates.size() && (!m_candidates.at(at).isEbird() || m_candidates.at(at).toPhotograph >= 0))
        ++at;
    if (m_names.isEmpty()) {
        finishEbird(tr("eBird's bird names couldn't be fetched, so the birds you have yet to photograph aren't counted"));
        return;
    }
    if (at >= m_candidates.size()) {
        finishEbird();
        return;
    }
    int left = 0;
    for (const plan::Candidate &c : std::as_const(m_candidates))
        left += c.isEbird() && c.toPhotograph < 0;
    updateEbirdLine(tr("Comparing eBird's lists with your photos, hotspots left: %1…").arg(left));
    QPointer<HotspotSuggestDialog> self(this);
    m_app.ebird().speciesAt(m_candidates.at(at).ebirdId, [self, run, at](net::Outcome<QStringList> out) {
        if (!self || self->m_ebirdRun != run)
            return;
        if (!out.ok()) {
            self->finishEbird(out.error);
            return;
        }
        plan::Candidate &c = self->m_candidates[at];
        c.toPhotograph = int(std::count_if(out.value.cbegin(), out.value.cend(), [&](const QString &code) {
            return !self->m_photographed.contains(code);
        }));
        if (QTreeWidgetItem *item = self->itemOf(at)) {
            const QSignalBlocker block(self->m_list);
            item->setText(ToPhotographColumn, QString::number(c.toPhotograph));
            item->setData(ToPhotographColumn, Qt::UserRole, c.toPhotograph);
        }
        self->countBirds(run, at + 1);
    });
}

void HotspotSuggestDialog::finishEbird(const QString &problem)
{
    m_ebirdRun = 0;
    m_ebirdProblem = problem;
    const QSignalBlocker block(m_list);
    for (int i = 0; i < m_candidates.size(); ++i) {
        const plan::Candidate &c = m_candidates.at(i);
        QTreeWidgetItem *item = c.isEbird() ? itemOf(i) : nullptr;
        if (!item)
            continue;
        if (c.toPhotograph < 0)
            item->setText(ToPhotographColumn, QStringLiteral("\u2013"));   // not counted
        // The park it's in, if one was found.
        for (const plan::Candidate &park : std::as_const(m_candidates)) {
            const auto shape = park.isPlace() ? geo::parseGeoJsonShape(park.outline) : std::nullopt;
            if (shape && geo::shapeContains(*shape, c.longitude, c.latitude)) {
                item->setToolTip(NameColumn, tr("In %1").arg(park.name));
                break;
            }
        }
    }
    m_list->sortItems(m_list->sortColumn(), m_list->header()->sortIndicatorOrder());
    updateEbirdLine();
    updateButtons();
}

void HotspotSuggestDialog::updateEbirdLine(const QString &doing)
{
    const bool has = m_app.ebird().hasApiKey();
    QString text;
    if (!has) {
        text = tr("eBird's birding hotspots can be listed here too, with a free key of your own.");
    } else if (!doing.isEmpty()) {
        text = doing.toHtmlEscaped();
    } else {
        if (!m_ebirdProblem.isEmpty())
            text = tr("%1.").arg(m_ebirdProblem.toHtmlEscaped());
        else if (m_ebirdSpots.isEmpty())
            text = tr("eBird has no other birding hotspots inside the circle.");
        if (!m_ebirdSpots.isEmpty()) {
            if (!text.isEmpty())
                text += QLatin1Char(' ');
            text += m_ebirdShown < m_ebirdSpots.size()
                        ? tr("%1 of eBird's %2 birding hotspots here, those with the most birds.")
                              .arg(m_ebirdShown)
                              .arg(m_ebirdSpots.size())
                        : (m_ebirdSpots.size() == 1 ? tr("1 birding hotspot from eBird.") : tr("%1 birding hotspots from eBird.").arg(m_ebirdSpots.size()));
            text += QLatin1Char(' ')
                    + tr("Its birds are of all years and months; iNaturalist's species are the search months'.");
        }
        if (m_trip.radiusKm > net::EbirdClient::kMaxRadiusKm)
            text += QLatin1Char(' ') + tr("eBird looks up to %1 km from the middle.").arg(net::EbirdClient::kMaxRadiusKm);
    }
    if (m_ebirdShown > 0)
        text += QLatin1Char(' ') + ebirdCredit() + QLatin1Char('.');
    m_ebirdLine->setText(text);
    m_ebirdLine->show();
    m_connect->setText(has ? tr("Change Key…") : tr("Connect eBird…"));
    m_connect->setVisible(!has || m_keyRefused);
    m_more->setVisible(has && m_ebirdShown < m_ebirdSpots.size());
}

void HotspotSuggestDialog::stop()
{
    if (m_ebirdRun)
        finishEbird(tr("Stopped"));
    if (!m_run)
        return;
    finish(tr("Stopped. Places found so far: %1.").arg(inatCount(m_candidates)));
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
    m_stop->setEnabled(isRunning());
    m_more->setEnabled(!m_ebirdRun);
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
        h.ebirdId = c.ebirdId;
        if (c.isPlace())
            plan::keepPlaceOutline(c.placeId, c.outline);
        out << h;
    }
    return out;
}

} // namespace pl
