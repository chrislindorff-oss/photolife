#pragma once

#include "net/EbirdClient.h"
#include "plan/EbirdNames.h"
#include "plan/HotspotFinder.h"
#include "plan/TripPlan.h"

#include <QDialog>
#include <QSet>

class QDialogButtonBox;
class QLabel;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace pl {

class Application;
class DialogMessage;

// Suggest Hotspots: the parks and reserves iNaturalist knows inside a trip's
// circle, and the busiest spots its observations cluster at, each with how
// many species (of what the trip looks for) were recorded there in its
// search months. When birds are looked for, eBird's birding hotspots too,
// with the birds ever recorded at each and how many you haven't photographed.
// Tick the ones to visit; Add Chosen returns them. Only reads: each service
// is asked one thing a second or so, with a Stop.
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
    bool isRunning() const { return m_run > 0 || m_ebirdRun > 0; }
    bool isAskingEbird() const { return m_ebirdRun > 0; }
    QList<plan::Candidate> candidates() const { return m_candidates; }
    QTreeWidget *list() const { return m_list; }
    // The ticked ones, as hotspots (a park's outline kept on disk).
    QList<plan::Hotspot> chosen() const;

    enum Column { NameColumn, KindColumn, SpeciesColumn, ToPhotographColumn, DistanceColumn };
    static constexpr int kEbirdShown = 15;   // eBird hotspots listed at a time

protected:
    void showEvent(QShowEvent *event) override;

private:
    void foundPlaces(const QList<taxonomy::Place> &places);
    void nextTile(int run, int at);
    void countSpecies(int run, int at);
    void addRow(int index);
    QTreeWidgetItem *itemOf(int index) const;
    // eBird's: whether birds are looked for, then its hotspots, then what's at each.
    void startEbird();
    void askEbird();
    void showMoreEbird();
    void withNames(int run);
    void countBirds(int run, int at);
    void finishEbird(const QString &problem = {});
    void updateEbirdLine(const QString &doing = {});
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
    // eBird
    bool m_birds = false;            // birds are looked for
    int m_ebirdRun = 0;
    QList<net::EbirdHotspot> m_ebirdSpots;   // in the circle, the most species first
    int m_ebirdShown = 0;            // of those, listed
    plan::EbirdNames m_names;
    bool m_namesTried = false;
    QSet<QString> m_photographed;    // eBird codes
    QString m_ebirdProblem;
    bool m_keyRefused = false;
    QLabel *m_ebirdLine = nullptr;
    QPushButton *m_more = nullptr;
    QPushButton *m_connect = nullptr;
};

} // namespace pl
