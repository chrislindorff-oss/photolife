#pragma once

#include "plan/TripPlan.h"

#include <QWidget>

class QAction;
class QListWidget;
class QPushButton;

namespace pl {

class Application;
class TargetsPage;

// The Trip Planner view: your plans down the left, the chosen one's targets
// on the right (TargetsPage, inside `targetsTab`, its list-and-panel page).
// A plan is a trip -- Settings::lifeListTrips(), the trips Taken offers --
// with a place and what to look for besides; trips made in the Trips editor
// show here too, as plans with no place yet.
class PlanView : public QWidget
{
    Q_OBJECT

public:
    PlanView(Application &app, TargetsPage *targets, QWidget *targetsTab, QWidget *parent = nullptr);

    // The trips again, from the settings (the Trips editor changed them).
    void reload();
    QAction *newPlanAction() const { return m_newPlan; }
    QListWidget *plans() const { return m_list; }
    // Adds a plan and chooses it; its name is asked for unless given.
    void newPlan(const QString &name = {});

signals:
    // The trips were changed here (Taken's list follows).
    void tripsChanged();

protected:
    void showEvent(QShowEvent *event) override;

private:
    void choose(int row);
    void save(const plan::TripPlan &plan);
    void renamePlan();
    void deletePlan();
    void updateButtons();

    Application &m_app;
    TargetsPage *m_targets = nullptr;
    QListWidget *m_list = nullptr;
    QAction *m_newPlan = nullptr;
    QPushButton *m_rename = nullptr;
    QPushButton *m_delete = nullptr;
    QStringList m_trips;   // as last read or written
};

} // namespace pl
