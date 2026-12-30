#pragma once

#include "plan/HotspotFinder.h"
#include "plan/TripPlan.h"

#include <QDialog>
#include <QSet>

class QDialogButtonBox;
class QPushButton;
class QTreeWidget;

namespace pl {

class Application;
class DialogMessage;

// Suggest Hotspots: the parks and reserves iNaturalist knows inside a trip's
// circle, and the busiest spots its observations cluster at, each with how
// many species (of what the trip looks for) were recorded there in its
// search months. Tick the ones to visit; Add Chosen returns them. Only reads
// from iNaturalist: one request a second or so, with a Stop.
class HotspotSuggestDialog : public QDialog
{
    Q_OBJECT

public:
    // `root`: the taxon looked for (0: all life).
    HotspotSuggestDialog(Application &app, const plan::TripPlan &trip, qint64 root, QWidget *parent = nullptr);
    ~HotspotSuggestDialog() override;

    // Asks iNaturalist (the dialog does it when shown; tests call it).
    void start();
    void stop();
    bool isRunning() const { return m_run > 0; }
    QList<plan::Candidate> candidates() const { return m_candidates; }
    QTreeWidget *list() const { return m_list; }
    // The ticked ones, as hotspots (a park's outline kept on disk).
    QList<plan::Hotspot> chosen() const;

    enum Column { NameColumn, KindColumn, SpeciesColumn, DistanceColumn };

protected:
    void showEvent(QShowEvent *event) override;

private:
    void foundPlaces(const QList<taxonomy::Place> &places);
    void nextTile(int run, int at);
    void countSpecies(int run, int at);
    void addRow(int index);
    void finish(const QString &note);
    void updateButtons();

    Application &m_app;
    plan::TripPlan m_trip;
    qint64 m_root = 0;
    QTreeWidget *m_list = nullptr;
    DialogMessage *m_message = nullptr;
    QPushButton *m_stop = nullptr;
    QPushButton *m_add = nullptr;
    QDialogButtonBox *m_buttons = nullptr;
    QList<plan::Candidate> m_candidates;
    QList<taxonomy::Place> m_places;
    QList<plan::GridTile> m_tiles;
    QList<plan::BusyCell> m_cells;
    QSet<QString> m_cellsSeen;
    int m_run = 0;    // the search running (0: none)
    int m_runs = 0;
    bool m_started = false;
};

} // namespace pl
