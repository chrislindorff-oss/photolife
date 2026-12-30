#include "ui/PlanView.h"

#include "app/Application.h"
#include "settings/Settings.h"
#include "ui/ConfirmDialog.h"
#include "ui/DialogParts.h"
#include "ui/RowDelegate.h"
#include "ui/TargetsPage.h"

#include <QAction>
#include <QDate>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QMenu>
#include <QPushButton>
#include <QSplitter>
#include <QToolButton>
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

    auto *title = new QLabel(tr("Plans"), this);
    title->setObjectName(QStringLiteral("sectionTitle"));
    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("planList"));
    m_list->setUniformItemSizes(true);
    useRows(m_list);
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_list, &QListWidget::currentRowChanged, this, &PlanView::choose);
    connect(m_list, &QListWidget::itemDoubleClicked, this, &PlanView::renamePlan);
    connect(m_list, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        if (!m_list->itemAt(pos))
            return;
        QMenu menu(this);
        menu.addAction(tr("Rename…"), this, &PlanView::renamePlan);
        menu.addAction(tr("Delete…"), this, &PlanView::deletePlan);
        menu.exec(m_list->viewport()->mapToGlobal(pos));
    });
    auto *add = new QToolButton(this);
    add->setDefaultAction(m_newPlan);
    add->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_rename = new QPushButton(tr("Rename…"), this);
    connect(m_rename, &QPushButton::clicked, this, &PlanView::renamePlan);
    m_delete = new QPushButton(tr("Delete…"), this);
    m_delete->setObjectName(QStringLiteral("planDelete"));
    connect(m_delete, &QPushButton::clicked, this, &PlanView::deletePlan);

    auto *side = new QWidget(this);
    side->setMinimumWidth(240);
    auto *sideLayout = new QVBoxLayout(side);
    sideLayout->setContentsMargins(0, 0, 0, 0);
    auto *top = new QHBoxLayout;
    top->addWidget(title, 1);
    top->addWidget(add);
    sideLayout->addLayout(top);
    sideLayout->addWidget(m_list, 1);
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

void PlanView::reload()
{
    if (m_targets->isExporting())
        return;   // once it's saved
    const QString current = m_list->currentItem() ? m_list->currentItem()->text() : QString();
    m_trips = m_app.settings().lifeListTrips();
    const QLocale locale;
    const QDate today = QDate::currentDate();
    int select = -1;
    {
        const QSignalBlocker block(m_list);
        m_list->clear();
        for (const QString &line : std::as_const(m_trips)) {
            const plan::TripPlan p = plan::parseTrip(line);
            auto *item = new QListWidgetItem(p.name, m_list);
            // The place under the name; the dates, short, at the right.
            item->setData(RowDelegate::DetailRole, p.hasPlace ? p.placeLabel : tr("no place yet"));
            item->setData(RowDelegate::CountRole, shortDates(p.from, p.to, locale));
            item->setToolTip(QStringLiteral("%1\n%2 \u2013 %3").arg(p.name, locale.toString(p.from, QLocale::LongFormat),
                                                                    locale.toString(p.to, QLocale::LongFormat)));
            if (p.from.isValid() && p.from > today)
                item->setData(RowDelegate::ChipsRole, QStringList{tr("Upcoming") + QStringLiteral("|accent")});
            else if (p.from.isValid() && p.from <= today && (!p.to.isValid() || p.to >= today))
                item->setData(RowDelegate::ChipsRole, QStringList{tr("On now") + QStringLiteral("|ok")});
            if (p.name == current && select < 0)
                select = m_list->count() - 1;
        }
        if (select < 0 && m_list->count() > 0)
            select = 0;
        m_list->setCurrentRow(select);
    }
    choose(select);
}

void PlanView::choose(int row)
{
    updateButtons();
    if (row < 0 || row >= m_trips.size()) {
        if (m_targets->plan())
            m_targets->setPlan(std::nullopt);
        return;
    }
    const plan::TripPlan p = plan::parseTrip(m_trips.at(row));
    // Already showing it (reload() after its own save, or a new name): leave its targets.
    if (auto shown = m_targets->plan()) {
        shown->name = p.name;
        if (plan::formatTrip(*shown) == plan::formatTrip(p)) {
            m_targets->setPlanName(p.name);
            return;
        }
    }
    m_targets->setPlan(p);
}

void PlanView::save(const plan::TripPlan &plan)
{
    const int row = m_list->currentRow();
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
    m_trips.clear();
    {
        const QSignalBlocker block(m_list);
        m_list->setCurrentRow(-1);
    }
    reload();
    m_list->setCurrentRow(m_list->count() - 1);
    emit tripsChanged();
}

void PlanView::renamePlan()
{
    const int row = m_list->currentRow();
    if (row < 0 || row >= m_trips.size())
        return;
    plan::TripPlan p = plan::parseTrip(m_trips.at(row));
    bool ok = false;
    const QString name =
        QInputDialog::getText(this, tr("Rename Plan"), tr("Name:"), QLineEdit::Normal, p.name, &ok).simplified();
    if (!ok || name.isEmpty() || name == p.name)
        return;
    p.name = name;
    QStringList trips = m_trips;
    trips[row] = plan::formatTrip(p);
    m_app.settings().setLifeListTrips(trips);
    m_list->item(row)->setText(name);
    reload();
    emit tripsChanged();
}

void PlanView::deletePlan()
{
    const int row = m_list->currentRow();
    if (row < 0 || row >= m_trips.size())
        return;
    const plan::TripPlan p = plan::parseTrip(m_trips.at(row));
    Confirm c;
    c.title = tr("Delete Plan");
    c.text = tr("Delete the plan \u201c%1\u201d?").arg(p.name);
    c.detail = tr("It's a trip in Taken too: that goes as well. Your photos aren't touched.");
    c.accept = tr("Delete");
    c.risky = true;
    if (!ConfirmDialog::ask(this, c))
        return;
    QStringList trips = m_trips;
    trips.removeAt(row);
    m_app.settings().setLifeListTrips(trips);
    {
        const QSignalBlocker block(m_list);
        m_list->setCurrentRow(-1);
    }
    reload();
    emit tripsChanged();
}

void PlanView::updateButtons()
{
    const bool chosen = m_list->currentRow() >= 0 && !m_targets->isExporting();
    m_rename->setEnabled(chosen);
    m_delete->setEnabled(chosen);
}

} // namespace pl
