#include "ui/TargetsPage.h"

#include "app/Application.h"
#include "catalogue/SeenStore.h"
#include "coverage/Photographed.h"
#include "db/Database.h"
#include "geo/LatLon.h"
#include "geo/SavedPlaces.h"
#include "net/GeocodeClient.h"
#include "settings/Settings.h"
#include "taxonomy/TaxonomyStore.h"
#include "ui/EmptyCard.h"
#include "ui/TabHeader.h"
#include "ui/TaxonPickerDialog.h"

#include <QCheckBox>
#include <QToolButton>
#include <QComboBox>
#include <QCompleter>
#include <QDate>
#include <QDateEdit>
#include <QDesktopServices>
#include <QEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QSet>
#include <QSpinBox>
#include <QSqlQuery>
#include <QStackedWidget>
#include <QStringListModel>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <QtMath>

#include <cmath>

namespace pl {
namespace {
constexpr int kPerPage = 500;   // iNaturalist's most per page
constexpr int kLookForRole = Qt::UserRole;
const QString kAnyTaxon = QStringLiteral("pick:");   // "Any taxon..." in the Look for box

// Sorts by number where a column holds one (records, photos), else by text.
class TargetItem : public QTreeWidgetItem
{
public:
    using QTreeWidgetItem::QTreeWidgetItem;
    bool operator<(const QTreeWidgetItem &other) const override
    {
        const int column = treeWidget() ? treeWidget()->sortColumn() : 0;
        const QVariant a = data(column, Qt::UserRole), b = other.data(column, Qt::UserRole);
        if (a.isValid() && b.isValid())
            return a.toDouble() < b.toDouble();
        return text(column).localeAwareCompare(other.text(column)) < 0;
    }
};
} // namespace

QList<TargetsPage::Group> TargetsPage::groups()
{
    return {{3, QT_TR_NOOP("Birds")},          {47126, QT_TR_NOOP("Plants")},
            {47170, QT_TR_NOOP("Fungi")},      {47158, QT_TR_NOOP("Insects")},
            {40151, QT_TR_NOOP("Mammals")},    {26036, QT_TR_NOOP("Reptiles")},
            {20978, QT_TR_NOOP("Amphibians")}, {47178, QT_TR_NOOP("Ray-finned fishes")},
            {47119, QT_TR_NOOP("Spiders and kin")}, {47115, QT_TR_NOOP("Molluscs")}};
}

TargetsPage::TargetsPage(Application &app, QWidget *parent) : QWidget(parent), m_app(app)
{
    m_where = new QLineEdit(this);
    m_where->setObjectName(QStringLiteral("planWhere"));
    m_where->setPlaceholderText(tr("A place (Anakie, Victoria), coordinates (-37.90, 144.22), or a saved place"));
    m_where->setToolTip(tr("Places saved from the Map tab (Places → Save Area as Place…) are offered as you type: "
                           "the planner then looks around the middle of the area, as far as its corners."));
    m_where->setClearButtonEnabled(true);
    {
        auto *completer = new QCompleter(this);
        completer->setCaseSensitivity(Qt::CaseInsensitive);
        auto *names = new QStringListModel(completer);
        completer->setModel(names);
        m_where->setCompleter(completer);
        // Saved places may change while this page is open: refreshed on focus.
        m_where->installEventFilter(this);
        m_savedNames = names;
    }
    connect(m_where, &QLineEdit::returnPressed, this, &TargetsPage::findPlace);
    m_place = new QLabel(this);
    m_place->setObjectName(QStringLiteral("muted"));
    m_radius = new QSpinBox(this);
    m_radius->setObjectName(QStringLiteral("planRadius"));
    m_radius->setRange(1, 200);
    m_radius->setValue(25);
    m_radius->setSuffix(tr(" km"));
    m_radius->setToolTip(tr("How far from the place to count records."));
    m_from = new QDateEdit(this);
    m_from->setObjectName(QStringLiteral("planFrom"));
    m_to = new QDateEdit(this);
    m_to->setObjectName(QStringLiteral("planTo"));
    for (QDateEdit *d : {m_from, m_to}) {
        d->setCalendarPopup(true);
        d->setDisplayFormat(QStringLiteral("d MMM yyyy"));
        d->setToolTip(tr("The trip's dates: iNaturalist's records from those months, of any year, are counted."));
    }
    m_anyTime = new QCheckBox(tr("Any month"), this);
    m_anyTime->setObjectName(QStringLiteral("planAnyTime"));
    m_anyTime->setToolTip(tr("Count records from the whole year, not just the trip's months."));
    m_lookFor = new QComboBox(this);
    m_lookFor->setObjectName(QStringLiteral("planLookFor"));
    m_lookFor->setToolTip(tr("What to look for: all life, a group, any taxon, or the species of one of your trees."));
    refillLookFor();

    m_header = new TabHeader(tr("Filter by common or scientific name…"), this);
    m_hideSeen = m_header->addToggle(tr("Hide seen"), tr("Leave out species ticked in the Seen column (seen, not "
                                                         "photographed)."),
                                     false);
    m_includePhotographed = m_header->addToggle(
        tr("Photographed too"), tr("List the species you've already photographed as well, for better shots."), false);
    m_includePhotographed->setObjectName(QStringLiteral("planIncludePhotographed"));
    connect(m_hideSeen, &QAbstractButton::toggled, this, &TargetsPage::fill);
    connect(m_includePhotographed, &QAbstractButton::toggled, this, &TargetsPage::fill);
    connect(m_header->filter(), &QLineEdit::textChanged, this, &TargetsPage::fill);
    m_find = new QPushButton(tr("Find Targets"), this);
    m_find->setObjectName(QStringLiteral("planFind"));
    m_find->setDefault(true);
    connect(m_find, &QPushButton::clicked, this, &TargetsPage::findPlace);

    // Changing what's asked: saved in the plan, and asked again.
    connect(m_radius, &QSpinBox::editingFinished, this, [this] {
        if (m_plan && m_plan->radiusKm != m_radius->value()) {
            edited();
            find();
        }
    });
    for (QDateEdit *d : {m_from, m_to})
        connect(d, &QDateEdit::editingFinished, this, [this] {
            if (!m_plan || m_loading)
                return;
            if (m_to->date() < m_from->date())
                m_to->setDate(m_from->date());
            const QList<int> before = m_plan->months();
            edited();
            if (m_plan->months() != before)
                find();
            else {
                refreshPhotographed();   // the trip's photos: other dates
            }
        });
    connect(m_anyTime, &QCheckBox::toggled, this, [this] {
        if (m_loading || !m_plan)
            return;
        edited();
        find();
    });
    connect(m_lookFor, &QComboBox::activated, this, &TargetsPage::lookForChosen);

    auto *row = new QHBoxLayout;
    row->addWidget(new QLabel(tr("Near:"), this));
    row->addWidget(m_where, 1);
    row->addWidget(new QLabel(tr("within"), this));
    row->addWidget(m_radius);
    auto *row2 = new QHBoxLayout;
    row2->addWidget(new QLabel(tr("Dates:"), this));
    row2->addWidget(m_from);
    row2->addWidget(new QLabel(tr("to"), this));
    row2->addWidget(m_to);
    row2->addWidget(m_anyTime);
    row2->addSpacing(12);
    row2->addWidget(new QLabel(tr("Look for:"), this));
    row2->addWidget(m_lookFor);
    row2->addStretch(1);
    row2->addWidget(m_find);

    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("planStatus"));
    m_status->setWordWrap(true);
    m_status->setProperty("keyHint", true);   // muted, under the header
    m_tree = new QTreeWidget(this);
    m_tree->setObjectName(QStringLiteral("planTargets"));
    m_tree->setColumnCount(5);
    m_tree->setHeaderLabels({tr("Records nearby"), tr("Species"), tr("You"), tr("On the trip"), tr("Seen")});
    m_tree->headerItem()->setToolTip(YouColumn, tr("How many photos you have of it, anywhere"));
    m_tree->headerItem()->setToolTip(TripColumn, tr("Photographed between the trip's dates, within the circle"));
    m_tree->setRootIsDecorated(false);
    m_tree->setSortingEnabled(true);
    m_tree->header()->setSectionResizeMode(NameColumn, QHeaderView::Stretch);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
        emit showTaxon(item->data(NameColumn, kInatIdRole).toLongLong());
    });
    connect(m_tree, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        QTreeWidgetItem *item = m_tree->itemAt(pos);
        if (!item)
            return;
        const qint64 id = item->data(NameColumn, kInatIdRole).toLongLong();
        QMenu menu(this);
        menu.addAction(tr("Show in the Reference Tree"), this, [this, id] { emit showTaxon(id); });
        menu.addAction(tr("Open on iNaturalist"), this, [id] {
            QDesktopServices::openUrl(QUrl(QStringLiteral("https://www.inaturalist.org/taxa/%1").arg(id)));
        });
        if (m_plan && m_plan->hasPlace) {
            const plan::TripPlan p = *m_plan;
            menu.addAction(tr("Show Records Near Here on iNaturalist"), this, [p, id] {
                QDesktopServices::openUrl(QUrl(QStringLiteral("https://www.inaturalist.org/observations?"
                                                              "taxon_id=%1&lat=%2&lng=%3&radius=%4&verifiable=true")
                                                   .arg(id)
                                                   .arg(p.latitude, 0, 'f', 5)
                                                   .arg(p.longitude, 0, 'f', 5)
                                                   .arg(p.radiusKm)));
            });
        }
        menu.exec(m_tree->viewport()->mapToGlobal(pos));
    });

    m_more = new QPushButton(this);
    m_more->setObjectName(QStringLiteral("planMore"));
    m_more->hide();
    connect(m_more, &QPushButton::clicked, this, [this] { find(m_pagesFetched + 1); });

    // With nothing to list: why, and the next step.
    m_card = new EmptyCard(this);
    m_choosePlace = m_card->addButton(tr("Choose a Place…"));
    connect(m_choosePlace, &QPushButton::clicked, this, [this] {
        m_where->setFocus(Qt::OtherFocusReason);
        m_where->selectAll();
    });
    m_showSeen = m_card->addButton(tr("Show Seen"));
    connect(m_showSeen, &QPushButton::clicked, this, [this] { m_hideSeen->setChecked(false); });
    m_showPhotographed = m_card->addButton(tr("Show Photographed"));
    connect(m_showPhotographed, &QPushButton::clicked, this, [this] { m_includePhotographed->setChecked(true); });
    m_clearSearch = m_card->addButton(tr("Clear Filter"));
    connect(m_clearSearch, &QPushButton::clicked, m_header->filter(), &QLineEdit::clear);
    m_body = new QStackedWidget(this);
    m_body->addWidget(m_tree);
    m_body->addWidget(m_card);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(row);
    layout->addLayout(row2);
    layout->addWidget(m_place);
    layout->addWidget(m_header);
    layout->addWidget(m_status);
    layout->addWidget(m_body, 1);
    layout->addWidget(m_more, 0, Qt::AlignLeft);
    setPlan(std::nullopt);
}

void TargetsPage::setCardActions(QAction *newPlan)
{
    m_newPlan = newPlan ? m_card->addButton(newPlan) : nullptr;
    updateCard();
}

bool TargetsPage::isCardShown() const
{
    return m_body->currentWidget() == m_card;
}

void TargetsPage::refillLookFor()
{
    const QString current = m_plan ? m_plan->lookFor : QString();
    const QSignalBlocker block(m_lookFor);
    m_lookFor->clear();
    m_lookFor->addItem(tr("All life"), QString());
    for (const Group &g : groups())
        m_lookFor->addItem(tr(g.name), plan::TripPlan::taxonLookFor(g.inatId, QString::fromLatin1(g.name)));
    // A taxon chosen with Any taxon...: its own row.
    if (m_plan && m_plan->lookForTaxon() > 0 && m_lookFor->findData(current) < 0) {
        bool group = false;
        for (const Group &g : groups())
            group = group || g.inatId == m_plan->lookForTaxon();
        if (!group)
            m_lookFor->addItem(m_plan->lookForName(), current);
    }
    m_lookFor->addItem(tr("Any taxon…"), kAnyTaxon);
    if (m_app.database().isOpen()) {
        QSqlQuery q(QSqlDatabase::database(m_app.database().connectionName(), false));
        if (q.exec(QStringLiteral("SELECT id, name FROM project ORDER BY name"))) {
            bool first = true;
            while (q.next()) {
                if (first)
                    m_lookFor->insertSeparator(m_lookFor->count());
                first = false;
                m_lookFor->addItem(tr("Tree: %1").arg(q.value(1).toString()),
                                   plan::TripPlan::treeLookFor(q.value(0).toInt()));
            }
        }
    }
    // A group is saved with its English name: matched by the id.
    int index = m_lookFor->findData(current);
    if (index < 0 && m_plan && m_plan->lookForTaxon() > 0)
        for (int i = 0; i < m_lookFor->count() && index < 0; ++i)
        {
            plan::TripPlan item;
            item.lookFor = m_lookFor->itemData(i).toString();
            if (item.lookForTaxon() == m_plan->lookForTaxon())
                index = i;
        }
    m_lookFor->setCurrentIndex(std::max(0, index));
}

void TargetsPage::lookForChosen()
{
    if (!m_plan)
        return;
    QString lookFor = m_lookFor->currentData(kLookForRole).toString();
    if (lookFor == kAnyTaxon) {
        TaxonPickerDialog picker(m_app.database().connectionName(), this);
        qint64 id = 0;
        if (picker.exec() == QDialog::Accepted)
            id = picker.chosenTaxonInatId();
        if (id <= 0) {
            refillLookFor();   // back to what it was
            return;
        }
        const QHash<qint64, taxonomy::Taxon> taxa =
            taxonomy::TaxonomyStore(m_app.database().connectionName()).taxaByInatIds({id});
        const taxonomy::Taxon t = taxa.value(id);
        const QString name = t.name.isEmpty() ? QString::number(id)
                             : t.commonName.isEmpty() ? t.name
                                                      : QStringLiteral("%1 (%2)").arg(t.commonName, t.name);
        lookFor = plan::TripPlan::taxonLookFor(id, name);
    }
    if (lookFor == m_plan->lookFor)
        return;
    m_plan->lookFor = lookFor;
    refillLookFor();
    edited();
    find();
}

void TargetsPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    refillLookFor();   // the trees may have changed
}

void TargetsPage::setPlan(const std::optional<plan::TripPlan> &plan)
{
    m_plan = plan;
    ++m_generation;   // an answer for the last plan is dropped
    m_results.clear();
    m_total = 0;
    m_pagesFetched = 0;
    m_outsideTree = 0;
    m_searched = false;
    m_statusNote.clear();
    m_find->setEnabled(true);
    m_tree->clear();
    m_loading = true;
    const bool on = m_plan.has_value();
    for (QWidget *w : std::initializer_list<QWidget *>{m_where, m_radius, m_from, m_to, m_anyTime, m_lookFor, m_find})
        w->setEnabled(on);
    if (m_plan) {
        m_where->setText(m_plan->placeLabel);
        m_place->setText(m_plan->hasPlace ? tr("At %1, %2").arg(m_plan->latitude, 0, 'f', 4).arg(m_plan->longitude, 0, 'f', 4)
                                          : QString());
        m_radius->setValue(m_plan->radiusKm);
        const QDate today = QDate::currentDate();
        m_from->setDate(m_plan->from.isValid() ? m_plan->from : today);
        m_to->setDate(m_plan->to.isValid() ? m_plan->to : m_from->date());
        m_anyTime->setChecked(m_plan->anyTime);
    } else {
        m_where->clear();
        m_place->clear();
        m_anyTime->setChecked(false);
    }
    refillLookFor();
    m_loading = false;
    refreshPhotographed();
    if (m_plan && m_plan->hasPlace)
        find();
    else
        fill();
}

void TargetsPage::edited()
{
    if (!m_plan || m_loading)
        return;
    m_plan->radiusKm = m_radius->value();
    m_plan->from = m_from->date();
    m_plan->to = m_to->date();
    m_plan->anyTime = m_anyTime->isChecked();
    emit planEdited(*m_plan);
}

bool TargetsPage::tripStarted() const
{
    return m_plan && m_plan->hasPlace && m_plan->from.isValid() && m_plan->from <= QDate::currentDate();
}

int TargetsPage::photosBefore(qint64 species) const
{
    return m_photos.value(species) - m_tripPhotos.value(species);
}

void TargetsPage::refreshPhotographed()
{
    m_photos.clear();
    m_tripPhotos.clear();
    if (m_app.database().isOpen()) {
        const QString connection = m_app.database().connectionName();
        m_photos = coverage::photographedSpecies(connection);
        if (tripStarted()) {
            coverage::PhotoFilter trip;
            trip.from = m_plan->from;
            trip.to = m_plan->to.isValid() ? m_plan->to : m_plan->from;
            trip.area = m_plan->circleBox();
            m_tripPhotos = coverage::photographedSpecies(
                connection, trip, coverage::Circle{m_plan->latitude, m_plan->longitude, double(m_plan->radiusKm)});
        }
    }
    fill();
}

void TargetsPage::updateCard()
{
    const QString search = m_header->filter()->text().trimmed();
    bool card = true;
    if (!m_plan) {
        m_card->setMessage(tr("Plan a trip"),
                           tr("A plan is a place, how far around it, and your dates: the planner asks iNaturalist "
                              "what's been recorded there in those months that you haven't photographed yet. "
                              "Each plan is a trip too, for Taken above the reference tree."),
                           m_newPlan ? QList<QPushButton *>{m_newPlan} : QList<QPushButton *>{});
    } else if (!m_plan->hasPlace) {
        m_card->setMessage(tr("Where are you going?"),
                           tr("Type a place, coordinates or a saved place above: Find Targets lists what you could "
                              "photograph there, the most recorded first."),
                           {m_choosePlace});
    } else if (m_searched && m_results.isEmpty()) {
        m_card->setMessage(tr("Nothing recorded there"),
                           tr("iNaturalist has no records near %1 of what you're looking for, in those months. "
                              "Try further out, another month, or more to look for.")
                               .arg(m_plan->placeLabel.toHtmlEscaped()));
    } else if (!m_results.isEmpty() && m_tree->topLevelItemCount() == 0 && search.isEmpty()) {
        QList<QPushButton *> buttons;
        if (!m_includePhotographed->isChecked())
            buttons << m_showPhotographed;
        if (m_hideSeen->isChecked())
            buttons << m_showSeen;
        m_card->setMessage(tr("Nothing left to find there"),
                           tr("You've photographed every species recorded there, or ticked it as seen."), buttons);
    } else if (!m_results.isEmpty() && m_tree->topLevelItemCount() == 0) {
        m_card->setMessage(tr("No species match \u201C%1\u201D").arg(search), {}, {m_clearSearch});
    } else if (!m_searched) {
        // Asking iNaturalist: the empty list, with the status above it.
        card = false;
        m_card->clear();
    } else {
        card = false;
        m_card->clear();
    }
    const bool was = isCardShown();
    m_body->setCurrentWidget(card ? static_cast<QWidget *>(m_card) : m_tree);
    const int shown = m_tree->topLevelItemCount();
    m_header->setCount(m_results.isEmpty() ? tr("No targets") : tr("%n target(s)", nullptr, shown),
                       shown < m_results.size() ? tr("\u00B7 %1 hidden").arg(m_results.size() - shown) : QString());
    const int left = m_total - int(m_results.size()) - m_outsideTree;
    m_more->setVisible(m_searched && m_pagesFetched * kPerPage < m_total && left > 0);
    m_more->setText(tr("Look at the Next %1 Species").arg(std::min(kPerPage, std::max(0, m_total - m_pagesFetched * kPerPage))));
    if (was != card)
        emit cardShown(card);
}

bool TargetsPage::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_where && event->type() == QEvent::FocusIn) {
        QStringList names;
        for (const geo::SavedPlace &p : geo::parseSavedPlaces(m_app.settings().savedPlaces()))
            names << p.name;
        m_savedNames->setStringList(names);
    }
    return QWidget::eventFilter(watched, event);
}

void TargetsPage::findPlace()
{
    if (!m_plan)
        return;
    QString text = m_where->text().trimmed();
    if (text.isEmpty()) {
        m_place->setText(tr("Type a place, or paste coordinates."));
        return;
    }
    // Already found: ask again (the radius or dates may have changed).
    if (m_plan->hasPlace && text == m_plan->placeLabel) {
        edited();
        find();
        return;
    }
    auto found = [this](double lat, double lng, const QString &label, const QString &note) {
        m_plan->hasPlace = true;
        m_plan->latitude = lat;
        m_plan->longitude = lng;
        m_plan->placeLabel = label;
        {
            const QSignalBlocker block(m_where);
            m_where->setText(label);
        }
        m_place->setText(note);
        edited();
        refreshPhotographed();
        find();
    };
    // A place saved from the map: its middle, out to its corners.
    if (text.startsWith(QLatin1String("place:"), Qt::CaseInsensitive))
        text = text.mid(6).trimmed();
    if (const auto saved = geo::findSavedPlace(geo::parseSavedPlaces(m_app.settings().savedPlaces()), text)) {
        const geo::GeoBox &b = saved->box;
        const double midLat = (b.swLat + b.neLat) / 2.0;
        const double midLng = (b.swLng + b.neLng) / 2.0;
        const double northKm = std::abs(b.neLat - b.swLat) * 111.32;
        const double eastKm = std::abs(b.neLng - b.swLng) * 111.32 * std::cos(qDegreesToRadians(midLat));
        m_radius->setValue(qBound(1, int(std::ceil(std::hypot(northKm, eastKm) / 2.0)), m_radius->maximum()));
        found(midLat, midLng, saved->name, tr("%1 (saved place)").arg(saved->name));
        return;
    }
    if (const std::optional<QPointF> at = geo::parseLatLon(text)) {   // parseLatLon: x = longitude
        found(at->y(), at->x(), text, tr("At %1, %2").arg(at->y(), 0, 'f', 4).arg(at->x(), 0, 'f', 4));
        return;
    }
    m_place->setText(tr("Finding %1…").arg(text));
    QPointer<TargetsPage> self(this);
    const int generation = m_generation;
    m_app.geocoder().search(text, [self, text, generation, found](net::Outcome<QList<net::geocode::Place>> out) {
        if (!self || generation != self->m_generation || !self->m_plan)
            return;
        if (!out.ok() || out.value.isEmpty()) {
            self->m_place->setText(out.ok() ? tr("Nothing found for “%1”.").arg(text)
                                            : tr("The place couldn't be looked up (%1).").arg(out.error));
            return;
        }
        const net::geocode::Place &p = out.value.first();
        found(p.latitude, p.longitude, text, p.name);
    });
}

void TargetsPage::find(int page)
{
    if (!m_plan || !m_plan->hasPlace || !m_app.database().isOpen()) {
        fill();
        return;
    }
    if (page <= 1) {
        m_results.clear();
        m_total = 0;
        m_pagesFetched = 0;
        m_outsideTree = 0;
        m_searched = false;
        m_tree->clear();
    }
    const QString connection = m_app.database().connectionName();
    const taxonomy::TaxonomyStore store(connection);
    const int tree = m_plan->lookForTree();
    const qint64 root = tree > 0 ? store.projectRootTaxonInatId(tree).value_or(0) : m_plan->lookForTaxon();
    const int generation = ++m_generation;
    m_statusNote = tr("Asking iNaturalist…");
    updateStatus();
    updateCard();
    m_find->setEnabled(false);
    m_more->setEnabled(false);
    QPointer<TargetsPage> self(this);
    m_app.inat().speciesCountsNear(
        root, m_plan->latitude, m_plan->longitude, m_plan->radiusKm, m_plan->months(), page, kPerPage,
        [self, generation, tree, page](net::Outcome<net::SpeciesCountsPage> out) {
            if (!self || generation != self->m_generation)
                return;
            self->m_find->setEnabled(true);
            self->m_more->setEnabled(true);
            if (!out.ok()) {
                self->m_statusNote = tr("iNaturalist couldn't be asked: %1").arg(out.error);
                self->updateStatus();
                self->updateCard();
                return;
            }
            self->m_statusNote.clear();
            QSet<qint64> inTree;
            if (tree > 0) {
                const QList<qint64> ids =
                    taxonomy::TaxonomyStore(self->m_app.database().connectionName()).projectTaxonInatIds(tree);
                inTree = QSet<qint64>(ids.cbegin(), ids.cend());
            }
            for (const net::SpeciesCount &c : std::as_const(out.value.results)) {
                if (tree > 0 && !inTree.contains(c.taxon.inatId)) {
                    ++self->m_outsideTree;
                    continue;
                }
                Target t;
                t.count = c;
                // A subspecies counts for its species: the last of its ancestors.
                const bool below = c.taxon.rankLevel && *c.taxon.rankLevel < 10 && !c.ancestorIds.isEmpty();
                t.species = below ? c.ancestorIds.last() : c.taxon.inatId;
                self->m_results << t;
            }
            self->m_total = out.value.totalResults;
            self->m_pagesFetched = page;
            self->m_searched = true;
            self->fill();
        });
}

void TargetsPage::updateStatus()
{
    QString text = m_statusNote;
    if (text.isEmpty() && m_searched && m_plan) {
        int photographed = 0, onTrip = 0;
        for (const Target &t : std::as_const(m_results)) {
            if (photosBefore(t.species) > 0)
                ++photographed;
            else if (m_tripPhotos.value(t.species) > 0)
                ++onTrip;
        }
        const int fresh = int(m_results.size()) - photographed;
        text = tr("%n species recorded there", nullptr, int(m_results.size()));
        if (photographed > 0)
            text += m_includePhotographed->isChecked()
                        ? tr("; you've photographed %n of them", nullptr, photographed)
                        : tr("; %n you've photographed are left out", nullptr, photographed);
        if (m_outsideTree > 0)
            text += tr(" (%n more aren't in the tree)", nullptr, m_outsideTree);
        text += QStringLiteral(".");
        if (tripStarted())
            text += QLatin1Char(' ') + tr("On the trip you photographed %1 of the %n target(s).", nullptr, fresh).arg(onTrip);
        if (m_total > m_pagesFetched * kPerPage)
            text += QLatin1Char(' ')
                    + tr("Only the %1 most recorded of %2 were looked at.").arg(m_pagesFetched * kPerPage).arg(m_total);
    }
    m_status->setText(text);
    m_status->setVisible(!text.isEmpty() && m_plan && m_plan->hasPlace);
}

void TargetsPage::fill()
{
    m_tree->setSortingEnabled(false);
    m_tree->clear();
    const QSet<qint64> seen = m_results.isEmpty() ? QSet<qint64>{}
                                                  : catalogue::SeenStore(m_app.database().connectionName()).seenTaxa();
    const QString search = m_header->filter()->text().trimmed();
    const bool includePhotographed = m_includePhotographed->isChecked();
    const QLocale locale;
    for (const Target &t : std::as_const(m_results)) {
        const net::SpeciesCount &c = t.count;
        const int before = photosBefore(t.species);
        const int onTrip = m_tripPhotos.value(t.species);
        if (before > 0 && !includePhotographed)
            continue;
        const bool isSeen = seen.contains(c.taxon.inatId) || seen.contains(t.species);
        if (isSeen && m_hideSeen->isChecked() && m_photos.value(t.species) == 0)
            continue;
        if (!search.isEmpty() && !c.taxon.name.contains(search, Qt::CaseInsensitive)
            && !c.taxon.commonName.contains(search, Qt::CaseInsensitive))
            continue;
        auto *item = new TargetItem(m_tree);
        item->setData(CountColumn, Qt::DisplayRole, c.count);
        item->setData(CountColumn, Qt::UserRole, c.count);
        item->setTextAlignment(CountColumn, Qt::AlignRight | Qt::AlignVCenter);
        const bool hasCommon = !c.taxon.commonName.isEmpty();
        item->setText(NameColumn, hasCommon ? QStringLiteral("%1 (%2)").arg(c.taxon.commonName, c.taxon.name) : c.taxon.name);
        item->setData(NameColumn, kInatIdRole, c.taxon.inatId);
        const int yours = m_photos.value(t.species);
        item->setText(YouColumn, yours > 0 ? tr("%n photo(s)", nullptr, yours) : tr("New"));
        item->setData(YouColumn, Qt::UserRole, yours);
        item->setText(TripColumn, onTrip > 0 ? QStringLiteral("✓") : QString());
        item->setData(TripColumn, Qt::UserRole, onTrip);
        item->setTextAlignment(TripColumn, Qt::AlignCenter);
        item->setText(SeenColumn, isSeen ? QStringLiteral("✓") : QString());
        item->setTextAlignment(SeenColumn, Qt::AlignCenter);
    }
    m_tree->setColumnHidden(YouColumn, !includePhotographed);
    m_tree->setColumnHidden(TripColumn, !tripStarted());
    m_tree->setSortingEnabled(true);
    m_tree->sortByColumn(CountColumn, Qt::DescendingOrder);
    m_tree->resizeColumnToContents(CountColumn);
    updateStatus();
    updateCard();
}

TaxonPanel::Info TargetsPage::info(qint64 inatId) const
{
    TaxonPanel::Info info;
    info.inatId = inatId;
    for (const Target &t : m_results) {
        if (t.count.taxon.inatId != inatId)
            continue;
        info.name = t.count.taxon.name;
        info.commonName = t.count.taxon.commonName;
        info.rank = t.count.taxon.rank;
        info.photoUrl = t.count.taxon.photoUrl;
        info.attribution = t.count.taxon.photoAttribution;
        info.photoCount = m_photos.value(t.species);
        break;
    }
    return info;
}

} // namespace pl
