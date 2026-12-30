#pragma once

#include "plan/TripPlan.h"

#include <QWidget>

class QAction;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace pl {

class Application;
class TargetsPage;

// The Trip Planner view: your plans down the left, each with its hotspots
// under it (in visiting order), and the chosen one's targets on the right
// (TargetsPage, inside `targetsTab`, its list-and-panel page). A plan is a
// trip -- Settings::lifeListTrips(), the trips Taken offers -- with a place
// and what to look for besides; trips made in the Trips editor show here too,
// as plans with no place yet.
class PlanView : public QWidget
{
    Q_OBJECT

public:
    PlanView(Application &app, TargetsPage *targets, QWidget *targetsTab, QWidget *parent = nullptr);

    // The trips again, from the settings (the Trips editor changed them).
    void reload();
    QAction *newPlanAction() const { return m_newPlan; }
    QAction *addHotspotAction() const { return m_addHotspot; }
    QAction *suggestHotspotsAction() const { return m_suggest; }
    QTreeWidget *plans() const { return m_list; }
    // Adds a plan and chooses it; its name is asked for unless given.
    void newPlan(const QString &name = {});
    // Adds a hotspot to the chosen trip (a 2 km circle at its middle, to move
    // on the map) and chooses it; its name is asked for unless given.
    void addHotspot(const QString &name = {});
    // Adds these to the chosen trip (Suggest Hotspots...).
    void addHotspots(const QList<plan::Hotspot> &hotspots);
    // Chooses the trip at `row` (in the settings' order), or one of its hotspots.
    void choosePlan(int row, int hotspot = -1);
    int currentTrip() const;     // -1: none
    int currentHotspot() const;  // -1: the trip itself

    static constexpr int kTripRole = Qt::UserRole + 20;
    static constexpr int kHotspotRole = Qt::UserRole + 21;

signals:
    // The trips were changed here (Taken's list follows).
    void tripsChanged();

protected:
    void showEvent(QShowEvent *event) override;

private:
    void choose();
    void save(const plan::TripPlan &plan);
    void suggestHotspots();
    void renameChosen();
    void deleteChosen();
    void updateButtons();
    void writeTrip(int row, const plan::TripPlan &plan);

    Application &m_app;
    TargetsPage *m_targets = nullptr;
    QTreeWidget *m_list = nullptr;
    QAction *m_newPlan = nullptr;
    QAction *m_addHotspot = nullptr;
    QAction *m_suggest = nullptr;
    QPushButton *m_rename = nullptr;
    QPushButton *m_delete = nullptr;
    QStringList m_trips;   // as last read or written
    bool m_holdChoice = false;   // reload() leaves choosing to the caller
};

} // namespace pl
