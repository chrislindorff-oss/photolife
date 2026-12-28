#include "ui/TargetsPage.h"

#include "app/Application.h"
#include "catalogue/SeenStore.h"
#include "coverage/LifeList.h"
#include "db/Database.h"
#include "geo/LatLon.h"
#include "geo/SavedPlaces.h"
#include "net/GeocodeClient.h"
#include "settings/Settings.h"
#include "taxonomy/TaxonomyStore.h"
#include "ui/Theme.h"
#include "ui/EmptyCard.h"
#include "ui/TabHeader.h"

#include <QToolButton>

#include <QStackedWidget>
#include <QCompleter>
#include <QEvent>
#include <QStringListModel>
#include <QtMath>

#include <cmath>
#include <QComboBox>
#include <QDate>
#include <QDesktopServices>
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
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace pl {
namespace {
enum Column { CountColumn, NameColumn, SeenColumn };
static_assert(NameColumn == TargetsPage::kNameColumn);
constexpr int kPerPage = 500;   // iNaturalist's most per page: the most recorded 500 are plenty
} // namespace

TargetsPage::TargetsPage(Application &app, QWidget *parent) : QWidget(parent), m_app(app)
{
    auto *intro = new QLabel(tr("What could you photograph there? The species of this tree that iNaturalist has "
                                "records of near a place, in a month, that you haven't photographed yet — the most "
                                "recorded first."),
                             this);
    intro->setWordWrap(true);
    m_where = new QLineEdit(this);
    m_where->setPlaceholderText(tr("A place (Anakie, Victoria), coordinates (-37.90, 144.22), or a saved place"));
    m_where->setToolTip(tr("Places saved from the Map tab (Places → Save Area as Place…) are offered as you type: "
                           "Targets then looks around the middle of the area, as far as its corners."));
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
    m_radius->setRange(1, 200);
    m_radius->setValue(25);
    m_radius->setSuffix(tr(" km"));
    m_radius->setToolTip(tr("How far from the place to count records."));
    m_month = new QComboBox(this);
    m_month->addItem(tr("Any month"), 0);
    for (int m = 1; m <= 12; ++m)
        m_month->addItem(QLocale().standaloneMonthName(m), m);
    m_month->setCurrentIndex(QDate::currentDate().month());
    m_header = new TabHeader(tr("Filter by common or scientific name…"), this);
    m_hideSeen = m_header->addToggle(tr("Hide seen"), tr("Leave out species ticked in the Seen column (seen, not "
                                                         "photographed)."),
                                     false);
    connect(m_hideSeen, &QAbstractButton::toggled, this, &TargetsPage::fill);
    connect(m_header->filter(), &QLineEdit::textChanged, this, &TargetsPage::fill);
    m_find = new QPushButton(tr("Find Targets"), this);
    m_find->setDefault(true);
    connect(m_find, &QPushButton::clicked, this, &TargetsPage::findPlace);

    auto *row = new QHBoxLayout;
    row->addWidget(new QLabel(tr("Near:"), this));
    row->addWidget(m_where, 1);
    row->addWidget(new QLabel(tr("within"), this));
    row->addWidget(m_radius);
    row->addWidget(new QLabel(tr("in"), this));
    row->addWidget(m_month);
    row->addWidget(m_find);

    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    m_tree = new QTreeWidget(this);
    m_tree->setColumnCount(3);
    m_tree->setHeaderLabels({tr("Records nearby"), tr("Species"), tr("Seen")});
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
        menu.exec(m_tree->viewport()->mapToGlobal(pos));
    });

    m_status->setProperty("keyHint", true);   // muted, under the header

    // With nothing to list: why, and the next step.
    m_card = new EmptyCard(this);
    m_choosePlace = m_card->addButton(tr("Choose a Place…"));
    connect(m_choosePlace, &QPushButton::clicked, this, [this] {
        m_where->setFocus(Qt::OtherFocusReason);
        m_where->selectAll();
    });
    m_showSeen = m_card->addButton(tr("Show Seen"));
    connect(m_showSeen, &QPushButton::clicked, this, [this] { m_hideSeen->setChecked(false); });
    m_clearSearch = m_card->addButton(tr("Clear Filter"));
    connect(m_clearSearch, &QPushButton::clicked, m_header->filter(), &QLineEdit::clear);
    m_body = new QStackedWidget(this);
    m_body->addWidget(m_tree);
    m_body->addWidget(m_card);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(intro);
    layout->addLayout(row);
    layout->addWidget(m_place);
    layout->addWidget(m_header);
    layout->addWidget(m_status);
    layout->addWidget(m_body, 1);
    fill();
}

void TargetsPage::setCardActions(QAction *chooseTree, QAction *newTree)
{
    m_chooseTree = chooseTree ? m_card->addButton(chooseTree) : nullptr;
    m_newTree = newTree ? m_card->addButton(newTree) : nullptr;
    updateCard();
}

bool TargetsPage::isCardShown() const
{
    return m_body->currentWidget() == m_card;
}

void TargetsPage::updateCard()
{
    const QString search = m_header->filter()->text().trimmed();
    bool card = true;
    if (m_projectId <= 0) {
        QList<QPushButton *> buttons;
        for (QPushButton *b : {m_chooseTree, m_newTree})
            if (b)
                buttons << b;
        const bool any = m_card->anyTrees(m_chooseTree);
        m_card->setMessage(EmptyCard::noTreeTitle(any),
                           tr("Targets looks for a tree's species, near a place, that you haven't photographed yet.")
                               + QLatin1Char(' ') + EmptyCard::noTreeEnding(any),
                           buttons);
    } else if (!m_at) {
        m_card->setMessage(tr("Where are you going?"),
                           tr("Type a place, coordinates or a saved place above: Find Targets lists what you could "
                              "photograph there, the most recorded first."),
                           {m_choosePlace});
    } else if (m_searched && m_results.isEmpty()) {
        m_card->setMessage(tr("Nothing left to find there"),
                           tr("iNaturalist has no records near %1 of this tree's species you haven't photographed. "
                              "Try further out, or another month.")
                               .arg(m_place->text().toHtmlEscaped()));
    } else if (!m_results.isEmpty() && m_tree->topLevelItemCount() == 0 && search.isEmpty()) {
        m_card->setMessage(tr("You've seen them all"),
                           tr("Every species left to find there is ticked as seen."), {m_showSeen});
    } else if (!m_results.isEmpty() && m_tree->topLevelItemCount() == 0) {
        m_card->setMessage(tr("No species match \u201C%1\u201D").arg(search), {}, {m_clearSearch});
    } else {
        card = false;
        m_card->clear();
    }
    const bool was = isCardShown();
    m_body->setCurrentWidget(card ? static_cast<QWidget *>(m_card) : m_tree);
    m_status->setVisible(!m_status->text().isEmpty() && !(card && m_projectId <= 0));
    const int shown = m_tree->topLevelItemCount();
    m_header->setCount(m_results.isEmpty() ? tr("No targets") : tr("%n target(s)", nullptr, shown),
                       shown < m_results.size() ? tr("\u00B7 %1 hidden").arg(m_results.size() - shown) : QString());
    if (was != card)
        emit cardShown(card);
}

void TargetsPage::setProject(int projectId)
{
    if (projectId == m_projectId)
        return;
    m_projectId = projectId;
    m_results.clear();
    m_searched = false;
    m_tree->clear();
    m_status->clear();
    updateCard();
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
    QString text = m_where->text().trimmed();
    if (text.isEmpty()) {
        m_place->setText(tr("Type a place, or paste coordinates."));
        return;
    }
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
        m_at = QPointF(midLat, midLng);
        m_place->setText(tr("%1 (saved place)").arg(saved->name));
        find();
        return;
    }
    if (const std::optional<QPointF> at = geo::parseLatLon(text)) {
        m_at = QPointF(at->y(), at->x());   // parseLatLon: x = longitude
        m_place->setText(tr("At %1, %2").arg(m_at->x(), 0, 'f', 4).arg(m_at->y(), 0, 'f', 4));
        find();
        return;
    }
    m_place->setText(tr("Finding %1…").arg(text));
    QPointer<TargetsPage> self(this);
    m_app.geocoder().search(text, [self, text](net::Outcome<QList<net::geocode::Place>> out) {
        if (!self)
            return;
        if (!out.ok() || out.value.isEmpty()) {
            self->m_place->setText(out.ok() ? tr("Nothing found for “%1”.").arg(text)
                                            : tr("The place couldn't be looked up (%1).").arg(out.error));
            return;
        }
        const net::geocode::Place &p = out.value.first();
        self->m_at = QPointF(p.latitude, p.longitude);
        self->m_place->setText(p.name);
        self->find();
    });
}

void TargetsPage::find()
{
    if (!m_at || m_projectId <= 0 || !m_app.database().isOpen()) {
        updateCard();
        return;
    }
    m_searched = false;
    const taxonomy::TaxonomyStore store(m_app.database().connectionName());
    const qint64 root = store.projectRootTaxonInatId(m_projectId).value_or(0);
    const int generation = ++m_generation;
    m_status->setText(tr("Asking iNaturalist…"));
    updateCard();
    m_find->setEnabled(false);
    QPointer<TargetsPage> self(this);
    m_app.inat().speciesCountsNear(
        root, m_at->x(), m_at->y(), m_radius->value(), m_month->currentData().toInt(), 1, kPerPage,
        [self, generation](net::Outcome<net::SpeciesCountsPage> out) {
            if (!self || generation != self->m_generation)
                return;
            self->m_find->setEnabled(true);
            if (!out.ok()) {
                self->m_status->setText(tr("iNaturalist couldn't be asked: %1").arg(out.error));
                self->updateCard();
                return;
            }
            // The tree's species only, not photographed: a photo of a
            // subspecies counts for its species.
            const QString connection = self->m_app.database().connectionName();
            const QList<qint64> inTree = taxonomy::TaxonomyStore(connection).projectTaxonInatIds(self->m_projectId);
            const QSet<qint64> tree(inTree.cbegin(), inTree.cend());
            QSet<qint64> photographed;
            for (const coverage::LifeListEntry &e : coverage::loadLifeList(connection, self->m_projectId))
                photographed.insert(e.inatId);
            self->m_results.clear();
            int alreadyHave = 0, outside = 0;
            for (const net::SpeciesCount &c : std::as_const(out.value.results)) {
                if (!tree.contains(c.taxon.inatId)) {
                    ++outside;
                    continue;
                }
                if (photographed.contains(c.taxon.inatId)) {
                    ++alreadyHave;
                    continue;
                }
                self->m_results << c;
            }
            self->m_searched = true;
            self->m_status->setText(
                tr("%n species recorded there that you haven't photographed", nullptr, int(self->m_results.size()))
                + tr("; you've photographed %n of the tree's others there", nullptr, alreadyHave)
                + (outside > 0 ? tr(" (%n more aren't in this tree)", nullptr, outside) : QString())
                + (out.value.totalResults > kPerPage
                       ? QStringLiteral(". ")
                             + tr("Only the %1 most recorded of %2 were looked at.").arg(kPerPage).arg(out.value.totalResults)
                       : QStringLiteral(".")));
            self->fill();
        });
}

void TargetsPage::fill()
{
    m_tree->setSortingEnabled(false);
    m_tree->clear();
    const QSet<qint64> seen = m_results.isEmpty() ? QSet<qint64>{}
                                                  : catalogue::SeenStore(m_app.database().connectionName()).seenTaxa();
    const QString search = m_header->filter()->text().trimmed();
    for (const net::SpeciesCount &c : std::as_const(m_results)) {
        const bool isSeen = seen.contains(c.taxon.inatId);
        if (isSeen && m_hideSeen->isChecked())
            continue;
        if (!search.isEmpty() && !c.taxon.name.contains(search, Qt::CaseInsensitive)
            && !c.taxon.commonName.contains(search, Qt::CaseInsensitive))
            continue;
        auto *item = new QTreeWidgetItem(m_tree);
        item->setData(CountColumn, Qt::DisplayRole, c.count);
        item->setTextAlignment(CountColumn, Qt::AlignRight | Qt::AlignVCenter);
        const bool hasCommon = !c.taxon.commonName.isEmpty();
        item->setText(NameColumn, hasCommon ? QStringLiteral("%1 (%2)").arg(c.taxon.commonName, c.taxon.name) : c.taxon.name);
        item->setData(NameColumn, kInatIdRole, c.taxon.inatId);
        item->setText(SeenColumn, isSeen ? QStringLiteral("✓") : QString());
        item->setTextAlignment(SeenColumn, Qt::AlignCenter);
    }
    m_tree->setSortingEnabled(true);
    m_tree->sortByColumn(CountColumn, Qt::DescendingOrder);
    m_tree->resizeColumnToContents(CountColumn);
    updateCard();
}

} // namespace pl
