#include "ui/PlanView.h"

#include "app/Application.h"
#include "net/EbirdClient.h"
#include "settings/Settings.h"
#include "ui/ConfirmDialog.h"
#include "ui/DialogParts.h"
#include "ui/HotspotSuggestDialog.h"
#include "ui/RowDelegate.h"
#include "ui/TargetsPage.h"

#include <QAction>
#include <QDate>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QPushButton>
#include <QSplitter>
#include <QToolButton>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace pl {
namespace {
// "19–21 Dec", "28 Nov – 3 Dec", "28 Dec – 3 Jan 2027": the year only when
// it isn't this one.
QString shortDates(const QDate &from, const QDate &to, const QLocale &locale)
{
    if (!from.isValid() || !to.isValid())
        return {};
    const int thisYear = QDate::currentDate().year();
    const QString year = to.year() != thisYear ? QStringLiteral(" %1").arg(to.year()) : QString();
    if (from == to)
        return locale.toString(from, QStringLiteral("d MMM")) + year;
    if (from.year() == to.year() && from.month() == to.month())
        return QStringLiteral("%1\u2013%2").arg(from.day()).arg(locale.toString(to, QStringLiteral("d MMM"))) + year;
    return QStringLiteral("%1 \u2013 %2").arg(locale.toString(from, QStringLiteral("d MMM")),
                                               locale.toString(to, QStringLiteral("d MMM")))
           + year;
}
} // namespace

PlanView::PlanView(Application &app, TargetsPage *targets, QWidget *targetsTab, QWidget *parent)
    : QWidget(parent), m_app(app), m_targets(targets)
{
    m_newPlan = new QAction(tr("New Plan…"), this);
    m_newPlan->setObjectName(QStringLiteral("planNewAction"));
    m_newPlan->setToolTip(tr("Plan a trip: a name, then the place and dates"));
    connect(m_newPlan, &QAction::triggered, this, [this] { newPlan(); });
    targets->setCardActions(m_newPlan);
    m_addHotspot = new QAction(tr("Add Hotspot…"), this);
    m_addHotspot->setObjectName(QStringLiteral("planAddHotspotAction"));
    m_addHotspot->setToolTip(tr("A smaller place you'll visit on the trip: searched the same way, over its own area"));
    connect(m_addHotspot, &QAction::triggered, this, [this] { addHotspot(); });
    m_suggest = new QAction(tr("Suggest Hotspots…"), this);
    m_suggest->setObjectName(QStringLiteral("planSuggestHotspotsAction"));
    m_suggest->setToolTip(tr("Find the parks and the busiest spots inside the trip's circle on iNaturalist"));
    connect(m_suggest, &QAction::triggered, this, &PlanView::suggestHotspots);

    auto *title = new QLabel(tr("Plans"), this);
    title->setObjectName(QStringLiteral("sectionTitle"));
    m_list = new QTreeWidget(this);
    m_list->setObjectName(QStringLiteral("planList"));
    m_list->setHeaderHidden(true);
    m_list->setColumnCount(1);
    m_list->setIndentation(14);
    m_list->setUniformRowHeights(true);
    useRows(m_list);
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_list, &QTreeWidget::currentItemChanged, this, [this] { choose(); });
    connect(m_list, &QTreeWidget::itemDoubleClicked, this, &PlanView::renameChosen);
    connect(m_list, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        if (!m_list->itemAt(pos))
            return;
        QMenu menu(this);
        menu.addAction(m_addHotspot);
        menu.addAction(m_suggest);
        if (const int row = currentTrip(); row >= 0 && row < m_trips.size()) {
            const plan::TripPlan p = plan::parseTrip(m_trips.at(row));
            if (const int spot = currentHotspot(); spot >= 0 && spot < p.hotspots.size() && p.hotspots.at(spot).isEbird())
                menu.addAction(tr("Open on eBird"), this, [id = p.hotspots.at(spot).ebirdId] {
                    QDesktopServices::openUrl(QUrl(net::ebirdHotspotUrl(id)));
                });
        }
        menu.addSeparator();
        menu.addAction(tr("Rename…"), this, &PlanView::renameChosen);
        menu.addAction(tr("Delete…"), this, &PlanView::deleteChosen);
        menu.exec(m_list->viewport()->mapToGlobal(pos));
    });
    auto *add = new QToolButton(this);
    add->setDefaultAction(m_newPlan);
    add->setToolButtonStyle(Qt::ToolButtonTextOnly);
    auto *addSpot = new QToolButton(this);
    addSpot->setDefaultAction(m_addHotspot);
    addSpot->setToolButtonStyle(Qt::ToolButtonTextOnly);
    auto *suggest = new QToolButton(this);
    suggest->setDefaultAction(m_suggest);
    suggest->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_rename = new QPushButton(tr("Rename…"), this);
    connect(m_rename, &QPushButton::clicked, this, &PlanView::renameChosen);
    m_delete = new QPushButton(tr("Delete…"), this);
    m_delete->setObjectName(QStringLiteral("planDelete"));
    connect(m_delete, &QPushButton::clicked, this, &PlanView::deleteChosen);

    auto *side = new QWidget(this);
    side->setMinimumWidth(240);
    auto *sideLayout = new QVBoxLayout(side);
    sideLayout->setContentsMargins(0, 0, 0, 0);
    auto *top = new QHBoxLayout;
    top->addWidget(title, 1);
    top->addWidget(add);
    sideLayout->addLayout(top);
    sideLayout->addWidget(m_list, 1);
    auto *spots = new QHBoxLayout;
    spots->addWidget(addSpot);
    spots->addWidget(suggest);
    spots->addStretch(1);
    sideLayout->addLayout(spots);
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(m_rename);
    buttons->addWidget(m_delete);
    buttons->addStretch(1);
    sideLayout->addLayout(buttons);

    connect(targets, &TargetsPage::planEdited, this, &PlanView::save);
    // Exporting: the plan stays chosen until it's saved (or stopped).
    connect(targets, &TargetsPage::exportingChanged, this, [this](bool exporting) {
        m_list->setEnabled(!exporting);
        m_newPlan->setEnabled(!exporting);
        updateButtons();
        if (!exporting && m_app.settings().lifeListTrips() != m_trips)
            reload();   // changed meanwhile
    });

    auto *split = new QSplitter(Qt::Horizontal, this);
    split->setObjectName(QStringLiteral("planSplit"));
    split->setChildrenCollapsible(false);
    split->addWidget(side);
    split->addWidget(targetsTab);
    split->setStretchFactor(0, 0);
    split->setStretchFactor(1, 1);
    split->setSizes({260, 900});
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->addWidget(split);
    reload();
}

void PlanView::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (m_app.settings().lifeListTrips() != m_trips)
        reload();
}

int PlanView::currentTrip() const
{
    const QTreeWidgetItem *item = m_list->currentItem();
    return item ? item->data(0, kTripRole).toInt() : -1;
}

int PlanView::currentHotspot() const
{
    const QTreeWidgetItem *item = m_list->currentItem();
    return item ? item->data(0, kHotspotRole).toInt() : -1;
}

void PlanView::reload()
{
    if (m_targets->isExporting())
        return;   // once it's saved
    // Kept chosen: the same trip (by name) and hotspot.
    QString currentName;
    const int hotspot = currentHotspot();
    if (const int row = currentTrip(); row >= 0 && row < m_trips.size())
        currentName = plan::parseTrip(m_trips.at(row)).name;
    m_trips = m_app.settings().lifeListTrips();
    const QLocale locale;
    const QDate today = QDate::currentDate();
    QTreeWidgetItem *select = nullptr;
    {
        const QSignalBlocker block(m_list);
        m_list->clear();
        for (int row = 0; row < m_trips.size(); ++row) {
            const plan::TripPlan p = plan::parseTrip(m_trips.at(row));
            auto *item = new QTreeWidgetItem(m_list, {p.name});
            item->setData(0, kTripRole, row);
            item->setData(0, kHotspotRole, -1);
            // The place under the name; the dates, short, at the right.
            item->setData(0, RowDelegate::DetailRole,
                          !p.hasPlace           ? tr("no place yet")
                          : p.hotspots.isEmpty() ? p.placeLabel
                                                 : tr("%1 · %n hotspot(s)", nullptr, int(p.hotspots.size())).arg(p.placeLabel));
            item->setData(0, RowDelegate::CountRole, shortDates(p.from, p.to, locale));
            item->setToolTip(0, QStringLiteral("%1\n%2 \u2013 %3").arg(p.name, locale.toString(p.from, QLocale::LongFormat),
                                                                       locale.toString(p.to, QLocale::LongFormat)));
            if (p.from.isValid() && p.from > today)
                item->setData(0, RowDelegate::ChipsRole, QStringList{tr("Upcoming") + QStringLiteral("|accent")});
            else if (p.from.isValid() && p.from <= today && (!p.to.isValid() || p.to >= today))
                item->setData(0, RowDelegate::ChipsRole, QStringList{tr("On now") + QStringLiteral("|ok")});
            const bool chosenTrip = p.name == currentName && !select;
            if (chosenTrip && hotspot < 0)
                select = item;
            // Its hotspots, in visiting order.
            for (int i : p.itinerary()) {
                const plan::Hotspot &h = p.hotspots.at(i);
                auto *child = new QTreeWidgetItem(item, {QStringLiteral("%1. %2").arg(p.hotspotNumber(i)).arg(h.name)});
                child->setData(0, kTripRole, row);
                child->setData(0, kHotspotRole, i);
                child->setData(0, RowDelegate::DetailRole,
                               h.isPlace()   ? tr("park (iNaturalist place)")
                               : h.isEbird() ? tr("eBird hotspot, %n km circle", nullptr, h.radiusKm)
                                             : tr("%n km circle", nullptr, h.radiusKm));
                child->setData(0, RowDelegate::CountRole,
                               h.day.isValid() ? locale.toString(h.day, QStringLiteral("d MMM")) : QString());
                child->setToolTip(0, h.isEbird() ? tr("%1\nFrom eBird.org").arg(h.name) : h.name);
                if (chosenTrip && i == hotspot)
                    select = child;
            }
            if (chosenTrip && hotspot >= 0 && !select)
                select = item;   // that hotspot went
        }
        m_list->expandAll();
        if (!select && m_list->topLevelItemCount() > 0)
            select = m_list->topLevelItem(0);
        m_list->setCurrentItem(select);
    }
    if (!m_holdChoice)
        choose();
}

void PlanView::choosePlan(int row, int hotspot)
{
    for (int i = 0; i < m_list->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = m_list->topLevelItem(i);
        if (item->data(0, kTripRole).toInt() != row)
            continue;
        QTreeWidgetItem *target = item;
        for (int c = 0; c < item->childCount(); ++c)
            if (item->child(c)->data(0, kHotspotRole).toInt() == hotspot)
                target = item->child(c);
        {
            const QSignalBlocker block(m_list);
            m_list->setCurrentItem(target);
        }
        choose();
        return;
    }
}

void PlanView::choose()
{
    updateButtons();
    const int row = currentTrip();
    if (row < 0 || row >= m_trips.size()) {
        if (m_targets->plan())
            m_targets->setPlan(std::nullopt);
        return;
    }
    const plan::TripPlan p = plan::parseTrip(m_trips.at(row));
    const int hotspot = currentHotspot();
    // Already showing it (reload() after its own save, or a new name): leave its targets.
    if (auto shown = m_targets->plan(); shown && m_targets->hotspot() == hotspot) {
        shown->name = p.name;
        if (plan::formatTrip(*shown) == plan::formatTrip(p)) {
            m_targets->setPlanName(p.name);
            return;
        }
    }
    m_targets->setPlan(p, hotspot);
}

void PlanView::writeTrip(int row, const plan::TripPlan &plan)
{
    QStringList trips = m_app.settings().lifeListTrips();
    if (row < 0 || row >= trips.size())
        return;
    trips[row] = plan::formatTrip(plan);
    m_app.settings().setLifeListTrips(trips);
}

void PlanView::save(const plan::TripPlan &plan)
{
    const int row = currentTrip();
    QStringList trips = m_app.settings().lifeListTrips();
    if (row < 0 || row >= trips.size() || trips != m_trips) {
        // Changed elsewhere meanwhile: put this one back by name.
        const int at = [&] {
            for (int i = 0; i < trips.size(); ++i)
                if (plan::parseTrip(trips.at(i)).name == plan.name)
                    return i;
            return -1;
        }();
        if (at < 0)
            return;
        trips[at] = plan::formatTrip(plan);
    } else {
        trips[row] = plan::formatTrip(plan);
    }
    m_app.settings().setLifeListTrips(trips);
    reload();
    emit tripsChanged();
}

void PlanView::newPlan(const QString &givenName)
{
    QString name = givenName;
    if (name.isEmpty()) {
        bool ok = false;
        name = QInputDialog::getText(this, tr("New Plan"), tr("What's the trip called?"), QLineEdit::Normal,
                                     tr("Trip"), &ok)
                   .simplified();
        if (!ok || name.isEmpty())
            return;
    }
    plan::TripPlan p;
    p.name = name;
    const QDate today = QDate::currentDate();
    p.from = today.addDays(7);
    p.to = today.addDays(9);
    QStringList trips = m_app.settings().lifeListTrips();
    trips << plan::formatTrip(p);
    m_app.settings().setLifeListTrips(trips);
    m_holdChoice = true;
    reload();
    m_holdChoice = false;
    choosePlan(int(trips.size()) - 1);
    emit tripsChanged();
}

void PlanView::addHotspot(const QString &givenName)
{
    const int row = currentTrip();
    if (row < 0 || row >= m_trips.size())
        return;
    plan::TripPlan p = plan::parseTrip(m_trips.at(row));
    if (!p.hasPlace)
        return;
    QString name = givenName;
    if (name.isEmpty()) {
        bool ok = false;
        name = QInputDialog::getText(this, tr("Add Hotspot"),
                                     tr("What's it called? It starts at the trip's middle: click the map, or type a "
                                        "place, to put it where it is."),
                                     QLineEdit::Normal, tr("Hotspot %1").arg(p.hotspots.size() + 1), &ok)
                   .simplified();
        if (!ok || name.isEmpty())
            return;
    }
    plan::Hotspot h;
    h.name = name;
    h.latitude = p.latitude;
    h.longitude = p.longitude;
    h.radiusKm = 2;
    p.hotspots << h;
    writeTrip(row, p);
    m_holdChoice = true;   // straight to the new hotspot
    reload();
    m_holdChoice = false;
    choosePlan(row, int(p.hotspots.size()) - 1);
    emit tripsChanged();
}

void PlanView::addHotspots(const QList<plan::Hotspot> &hotspots)
{
    const int row = currentTrip();
    if (row < 0 || row >= m_trips.size() || hotspots.isEmpty())
        return;
    plan::TripPlan p = plan::parseTrip(m_trips.at(row));
    p.hotspots << hotspots;
    writeTrip(row, p);
    m_holdChoice = true;
    reload();
    m_holdChoice = false;
    choosePlan(row);
    emit tripsChanged();
}

void PlanView::suggestHotspots()
{
    const int row = currentTrip();
    if (row < 0 || row >= m_trips.size())
        return;
    const plan::TripPlan p = plan::parseTrip(m_trips.at(row));
    if (!p.hasPlace)
        return;
    choosePlan(row);   // its targets, under the dialog
    m_app.ebird();   // its key read now, not while the window is being shown
    HotspotSuggestDialog dialog(m_app, p, m_targets->lookForRoot(), this);
    if (dialog.exec() == QDialog::Accepted)
        addHotspots(dialog.chosen());
}

void PlanView::renameChosen()
{
    const int row = currentTrip();
    if (row < 0 || row >= m_trips.size())
        return;
    plan::TripPlan p = plan::parseTrip(m_trips.at(row));
    const int hotspot = currentHotspot();
    const bool spot = hotspot >= 0 && hotspot < p.hotspots.size();
    const QString old = spot ? p.hotspots.at(hotspot).name : p.name;
    bool ok = false;
    const QString name = QInputDialog::getText(this, spot ? tr("Rename Hotspot") : tr("Rename Plan"), tr("Name:"),
                                               QLineEdit::Normal, old, &ok)
                             .simplified();
    if (!ok || name.isEmpty() || name == old)
        return;
    if (spot)
        p.hotspots[hotspot].name = name;
    else
        p.name = name;
    writeTrip(row, p);
    m_list->currentItem()->setText(0, name);
    if (!spot)
        m_targets->setPlanName(name);
    reload();
    emit tripsChanged();
}

void PlanView::deleteChosen()
{
    const int row = currentTrip();
    if (row < 0 || row >= m_trips.size())
        return;
    plan::TripPlan p = plan::parseTrip(m_trips.at(row));
    const int hotspot = currentHotspot();
    if (hotspot >= 0 && hotspot < p.hotspots.size()) {
        Confirm c;
        c.title = tr("Delete Hotspot");
        c.text = tr("Delete the hotspot \u201c%1\u201d from %2?").arg(p.hotspots.at(hotspot).name, p.name);
        c.detail = tr("Only the hotspot goes: the trip and your photos stay.");
        c.accept = tr("Delete");
        c.risky = true;
        if (!ConfirmDialog::ask(this, c))
            return;
        p.hotspots.removeAt(hotspot);
        writeTrip(row, p);
        m_holdChoice = true;
        reload();
        m_holdChoice = false;
        choosePlan(row);
        emit tripsChanged();
        return;
    }
    Confirm c;
    c.title = tr("Delete Plan");
    c.text = tr("Delete the plan \u201c%1\u201d?").arg(p.name);
    c.detail = p.hotspots.isEmpty()
                   ? tr("It's a trip in Taken too: that goes as well. Your photos aren't touched.")
                   : tr("Its %n hotspot(s) go with it, and it's a trip in Taken too: that goes as well. Your photos "
                        "aren't touched.",
                        nullptr, int(p.hotspots.size()));
    c.accept = tr("Delete");
    c.risky = true;
    if (!ConfirmDialog::ask(this, c))
        return;
    QStringList trips = m_app.settings().lifeListTrips();
    if (row < trips.size())
        trips.removeAt(row);
    m_app.settings().setLifeListTrips(trips);
    {
        const QSignalBlocker block(m_list);
        m_list->setCurrentItem(nullptr);
    }
    reload();
    emit tripsChanged();
}

void PlanView::updateButtons()
{
    const bool exporting = m_targets->isExporting();
    const int row = currentTrip();
    const bool chosen = row >= 0 && !exporting;
    m_rename->setEnabled(chosen);
    m_delete->setEnabled(chosen);
    const bool placed = chosen && row < m_trips.size() && plan::parseTrip(m_trips.at(row)).hasPlace;
    m_addHotspot->setEnabled(placed);
    m_suggest->setEnabled(placed);
}

} // namespace pl
