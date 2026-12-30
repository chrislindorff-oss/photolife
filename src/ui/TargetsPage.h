#pragma once

#include "net/INatClient.h"
#include "plan/TripPlan.h"
#include "ui/TaxonPanel.h"

#include <QHash>
#include <QWidget>

#include <optional>

class QAbstractButton;
class QAction;
class QCheckBox;
class QComboBox;
class QDateEdit;
class QStackedWidget;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QStringListModel;
class QTreeWidget;

namespace pl {

class Application;
class EmptyCard;
class TabHeader;

// The Trip Planner's targets for a plan: what you could photograph at its
// place on its dates. iNaturalist is asked which species (of all life, a
// group, a taxon or one of your trees) have been recorded within a radius of
// the place in the trip's months, the most recorded first; those you've
// photographed are left out unless asked for, and after the trip a column
// ticks the ones you photographed on it. Only reads from iNaturalist.
class TargetsPage : public QWidget
{
    Q_OBJECT

public:
    explicit TargetsPage(Application &app, QWidget *parent = nullptr);

    // The plan shown (and edited): its targets are looked for when it has a
    // place. nullopt: no plan chosen.
    void setPlan(const std::optional<plan::TripPlan> &plan);
    std::optional<plan::TripPlan> plan() const { return m_plan; }
    // Renamed: nothing else changes.
    void setPlanName(const QString &name)
    {
        if (m_plan)
            m_plan->name = name;
    }
    // The catalogue changed: what you've photographed, again.
    void refreshPhotographed();

    TabHeader *header() const { return m_header; }
    QTreeWidget *list() const { return m_tree; }
    static constexpr int kInatIdRole = Qt::UserRole + 1;   // on the Species column
    static constexpr int kNameColumn = 1;
    enum Column { CountColumn, NameColumn, YouColumn, TripColumn, SeenColumn };
    // The empty card's button with no plan chosen.
    void setCardActions(QAction *newPlan);
    bool isCardShown() const;

    // The panel's details for a target (from iNaturalist and your photos).
    TaxonPanel::Info info(qint64 inatId) const;

    // The "Look for" choices: what iNaturalist is asked about.
    struct Group
    {
        qint64 inatId;
        const char *name;
    };
    static QList<Group> groups();

signals:
    // Show this taxon in the reference tree.
    void showTaxon(qint64 inatId);
    void cardShown(bool shown);   // the empty card, or the list
    // The plan was changed here (place, radius, dates, what to look for).
    void planEdited(const pl::plan::TripPlan &plan);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    struct Target
    {
        net::SpeciesCount count;
        qint64 species = 0;   // its species (itself, or the species above a subspecies)
    };

    void findPlace();
    void find(int page = 1);
    void fill();
    void updateCard();
    void updateStatus();
    void refillLookFor();
    void lookForChosen();
    void edited();   // the inputs into m_plan, then planEdited()
    bool tripStarted() const;
    int photosBefore(qint64 species) const;   // yours, other than on the trip

    Application &m_app;
    std::optional<plan::TripPlan> m_plan;
    bool m_loading = false;   // setPlan() filling the inputs: not an edit
    QLineEdit *m_where = nullptr;
    QStringListModel *m_savedNames = nullptr;   // saved places, for m_where's completer
    QLabel *m_place = nullptr;
    QSpinBox *m_radius = nullptr;
    QDateEdit *m_from = nullptr;
    QDateEdit *m_to = nullptr;
    QCheckBox *m_anyTime = nullptr;
    QComboBox *m_lookFor = nullptr;
    QAbstractButton *m_hideSeen = nullptr;
    QAbstractButton *m_includePhotographed = nullptr;
    TabHeader *m_header = nullptr;
    QStackedWidget *m_body = nullptr;
    EmptyCard *m_card = nullptr;
    QPushButton *m_choosePlace = nullptr;
    QPushButton *m_showSeen = nullptr;
    QPushButton *m_showPhotographed = nullptr;
    QPushButton *m_clearSearch = nullptr;
    QPushButton *m_newPlan = nullptr;
    QPushButton *m_more = nullptr;
    bool m_searched = false;   // iNaturalist answered for this place
    QPushButton *m_find = nullptr;
    QLabel *m_status = nullptr;
    QString m_statusNote;      // an error, or "Asking iNaturalist..."
    QTreeWidget *m_tree = nullptr;
    QList<Target> m_results;   // most recorded first
    int m_total = 0;           // species iNaturalist has there
    int m_pagesFetched = 0;
    int m_outsideTree = 0;     // recorded there, not in the tree looked for
    QHash<qint64, int> m_photos;       // yours, by species
    QHash<qint64, int> m_tripPhotos;   // yours on the trip, by species
    int m_generation = 0;
};

} // namespace pl
