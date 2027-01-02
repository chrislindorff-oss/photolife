#pragma once

#include "taxonomy/LifeGroups.h"
#include "geo/GeoShape.h"
#include "net/INatClient.h"
#include "plan/EbirdSightings.h"
#include "plan/TripPlan.h"
#include "ui/MapOverlay.h"
#include "ui/TaxonPanel.h"

#include <QHash>
#include <QImage>
#include <QPointer>
#include <QSet>
#include <QWidget>

#include <functional>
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
class QToolButton;
class QStringListModel;
class QTimer;
class QTreeWidget;

namespace pl {

class Application;
class EmptyCard;
class LocationPickerMap;
class MonthBars;
class TabHeader;

// The Trip Planner's targets for a plan: what you could photograph at its
// place on its dates. iNaturalist is asked which species (of all life, a
// group, a taxon or one of your trees) have been recorded within a radius of
// the place in the trip's months, the most recorded first; those you've
// photographed are left out unless asked for, and after the trip a column
// ticks the ones you photographed on it. Only reads from iNaturalist.
//
// For birds, eBird too (with the user's own key): when each was last reported
// nearby, which are rare there, and the birds iNaturalist has no records of.
// It's asked by itself when the trip is near (plan::checksEbirdItself()), else
// with Check eBird, and only while the page is on show. Its answers are kept
// in memory only.
class TargetsPage : public QWidget
{
    Q_OBJECT

public:
    explicit TargetsPage(Application &app, QWidget *parent = nullptr);

    // The plan shown (and edited): its targets are looked for when it has a
    // place. nullopt: no plan chosen. `hotspot` (an index into its hotspots):
    // that hotspot's targets instead, searched over its own area on the
    // trip's months; -1, the whole trip.
    void setPlan(const std::optional<plan::TripPlan> &plan, int hotspot = -1);
    std::optional<plan::TripPlan> plan() const { return m_plan; }
    int hotspot() const { return m_hotspot; }
    // The taxon iNaturalist is asked about (0: all life): the group, taxon or tree's root.
    qint64 lookForRoot() const;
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
    static constexpr int kScientificRole = Qt::UserRole + 2;
    static constexpr int kCommonRole = Qt::UserRole + 3;
    static constexpr int kPhotoUrlRole = Qt::UserRole + 4;
    // Ticked as seen in the Reference Tree, and not photographed yet: said
    // beside the name.
    static constexpr int kSeenRole = Qt::UserRole + 6;
    static constexpr int kRareRole = Qt::UserRole + 7;
    static constexpr int kEbirdCodeRole = Qt::UserRole + 8;   // a bird's, once eBird's been asked
    static constexpr int kEbirdOnlyRole = Qt::UserRole + 9;   // iNaturalist has none there
    static constexpr int kNameColumn = 1;
    enum Column { CountColumn, NameColumn, YouColumn, TripColumn, LatelyColumn, HotspotColumn, PinColumn };
    // The season chart for the target chosen (the window puts it in the panel).
    MonthBars *monthBars() const { return m_monthBars; }
    // The bird chosen's reports on eBird (the window puts it in the panel).
    QLabel *ebirdReports() const { return m_reports; }
    // Asks eBird what's been reported there lately; `again`: even if it was
    // asked less than half an hour ago.
    void checkEbird(bool again = false);
    bool isCheckingEbird() const { return m_ebirdRun > 0; }
    LocationPickerMap *map() const { return m_map; }
    // Whether a taxon is in the tree open on the left (Show in the Reference Tree).
    void setInOpenTree(std::function<bool(qint64)> inTree) { m_inOpenTree = std::move(inTree); }
    // Pins or unpins the targets (pinned ones sort first, and are saved in the plan).
    void togglePins(const QList<qint64> &ids);
    // What's listed, for export.
    struct Row
    {
        qint64 inatId = 0;
        QString scientificName;
        QString commonName;
        int records = 0;
        bool pinned = false;
        bool seen = false;
        int yourPhotos = 0;
        bool onTrip = false;
        QList<int> bestMonths;   // when its season chart was fetched
        QList<bool> atHotspot;   // recorded at each hotspot, in visiting order (the trip's list)
        bool ebirdOnly = false;  // iNaturalist has no records of it there
        std::optional<plan::EbirdSighting> lately;
    };
    QList<Row> shownRows() const;
    // CSV (.csv) or a PDF checklist (anything else), of what's listed.
    // `map`: the place on a street map, for the PDF.
    bool exportTo(const QString &path, QString *error = nullptr, const QImage &map = {}) const;
    // Exports to `path` as Export... does once a file is chosen: the best
    // months fetched first, then the map's tiles (PDF), then saved. Until
    // it's saved the plan can't be left (exportingChanged()); Stop
    // (stopExport()) saves with what's in.
    void exportPlan(const QString &path);
    bool isExporting() const { return !m_exportFile.isEmpty(); }
    void stopExport();
    // Fetches the season charts not yet fetched for the targets listed (their
    // best months, for export), one after another; `done(complete)` when all
    // are in, or with false when stopped (stopFetchingMonths()). Another plan
    // chosen meanwhile drops it, without `done`.
    void fetchBestMonths(std::function<void(bool complete)> done);
    // `finish`: `done(false)` is called (the export goes ahead with what's in).
    void stopFetchingMonths(bool finish = true);
    bool isFetchingMonths() const { return m_monthsRun > 0; }
    // The same for the trip's hotspots: what each has recorded (the Hotspots
    // column), those not asked about yet.
    void fetchHotspotLists(std::function<void(bool complete)> done = {});
    void stopFetchingHotspots(bool finish = true);
    bool isFetchingHotspots() const { return m_hotspotsRun > 0; }
    // Hotspot `index`'s species, once asked (species id -> records).
    std::optional<QHash<qint64, int>> hotspotSpecies(int index) const;
    // The empty card's button with no plan chosen.
    void setCardActions(QAction *newPlan);
    bool isCardShown() const;

    // The panel's details for a target (from iNaturalist and your photos).
    TaxonPanel::Info info(qint64 inatId) const;

    // The "Look for" choices: what iNaturalist is asked about.
    using Group = taxonomy::LifeGroup;
    static QList<Group> groups() { return taxonomy::lifeGroups(); }

signals:
    // Show this taxon in the reference tree.
    void showTaxon(qint64 inatId);
    void cardShown(bool shown);   // the empty card, or the list
    // The plan was changed here (place, radius, dates, what to look for).
    void planEdited(const pl::plan::TripPlan &plan);
    // An export started or ended: while it runs, the plan stays on show.
    void exportingChanged(bool exporting);
    // Saved (or not, with `error`).
    void exported(const QString &path, const QString &error);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void changeEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    struct Target
    {
        net::SpeciesCount count;
        qint64 species = 0;   // its species (itself, or the species above a subspecies)
        QString ebirdCode;    // set for the birds only eBird has there
    };
    // What eBird answered about an area.
    struct EbirdCheck
    {
        QList<net::EbirdReport> recent;
        QList<net::EbirdReport> rare;
        QDateTime at;
    };

    void findPlace();
    void placeFound(double latitude, double longitude, const QString &label, const QString &note);
    void showPlaceOnMap();
    void updateMonthBars();
    void exportChosen();
    void writeExport(bool complete);
    void finishExport(bool complete, const QImage &map);
    void setExporting(bool on);
    QString histogramKey(qint64 inatId) const;
    void requestHistogram(qint64 inatId, std::function<void(net::Outcome<QList<int>>)> done);
    // Where the list is searched: the hotspot's area, or the trip's circle.
    struct Area
    {
        bool known = false;
        double latitude = 0.0;
        double longitude = 0.0;
        int radiusKm = 0;
        qint64 placeId = 0;   // a park's boundary
        QString label;
    };
    Area area() const;
    plan::Hotspot *currentHotspot();
    const plan::Hotspot *currentHotspot() const;
    QList<qint64> &pins();   // the trip's or the hotspot's
    bool isPinned(qint64 id) const;
    QList<MapOverlay> hotspotOverlays() const;
    QList<MapOverlay> mapOverlays() const;   // and the chosen bird's reports
    // eBird's side.
    bool canAskEbird() const;   // birds looked for, and a key
    void afterFind();           // iNaturalist answered (or the page is shown again)
    QString ebirdAreaKey() const;
    const EbirdCheck *ebirdCheck() const;
    QStringList ebirdHotspotIds() const;   // whose lists count here
    void ebirdNames(int run);
    void ebirdRecent(int run, bool again);
    void ebirdLists(int run);
    void ebirdBirdsAlone(int run, int page);
    void finishEbird(const QString &problem = {});
    void joinEbird();           // its answers with iNaturalist's, into m_extras
    bool inatListComplete() const;
    void updateEbirdLine(const QString &doing = {});
    void birdChosen();          // its reports, a moment after it's chosen
    void showReports();
    QString reportsKey(const QString &code) const;
    QString lastSeenText(const plan::EbirdSighting &s) const;
    QList<int> hotspotsWith(qint64 species, const QString &code) const;   // in visiting order
    // A park's outline: kept on disk, or asked for (then the photos counted again).
    const geo::GeoShape *outlineOf(qint64 placeId);
    void updateHotspotColumn();
    void showHotspotInputs();   // the inputs for the trip or a hotspot
    void find(int page = 1);
    void fill();
    void updateCard();
    void updateStatus();
    void refillLookFor();
    void lookForChosen();
    void edited();   // the inputs into m_plan, then planEdited()
    void updateMonthChips();   // the trip's months on (fixed), the ones added on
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
    QDateEdit *m_day = nullptr;   // a hotspot's day (its minimum: none)
    QLabel *m_nearLabel = nullptr;
    QLabel *m_datesLabel = nullptr;
    QLabel *m_toLabel = nullptr;
    QLabel *m_withinLabel = nullptr;
    int m_hotspot = -1;
    QCheckBox *m_anyTime = nullptr;
    QList<QToolButton *> m_monthChips;   // Jan..Dec: the months searched
    QComboBox *m_lookFor = nullptr;
    QAbstractButton *m_hideSeen = nullptr;
    QAbstractButton *m_includePhotographed = nullptr;
    QAbstractButton *m_pinnedOnly = nullptr;
    QAbstractButton *m_showMap = nullptr;
    QAbstractButton *m_atHotspots = nullptr;
    QAbstractButton *m_lately = nullptr;
    QAbstractButton *m_rare = nullptr;
    QAbstractButton *m_ebirdToo = nullptr;
    QWidget *m_ebirdRow = nullptr;
    QLabel *m_ebirdLine = nullptr;
    QPushButton *m_ebirdButton = nullptr;
    QLabel *m_reports = nullptr;
    QTimer *m_birdTimer = nullptr;
    plan::EbirdNames m_names;
    std::optional<bool> m_birds;    // whether what's looked for has birds (unset: not known yet)
    qint64 m_birdsRoot = -1;        // the root m_birds is for
    bool m_ebirdReady = false;      // shown, and the key read since
    int m_ebirdRun = 0;             // the check running (0: none)
    int m_ebirdRuns = 0;
    QString m_ebirdProblem;
    bool m_ebirdKeyRefused = false;
    QHash<QString, EbirdCheck> m_ebirdChecks;                  // by ebirdAreaKey()
    QHash<QString, QStringList> m_ebirdLists;                  // by hotspot id
    QHash<QString, QList<taxonomy::Taxon>> m_birdsAlone;       // iNaturalist's, by searchKey()
    QList<taxonomy::Taxon> m_birdsSoFar;
    QHash<QString, QList<net::EbirdReport>> m_birdReports;     // by reportsKey()
    QHash<QString, taxonomy::Taxon> m_lookedUp;                // by code; no id: iNaturalist has no such name
    QHash<qint64, QString> m_codes;                            // the targets' codes
    QHash<QString, plan::EbirdSighting> m_sightings;
    QList<Target> m_extras;         // the birds only eBird has there
    int m_latelyShown = 0;
    QPushButton *m_export = nullptr;
    int m_monthsRun = 0;        // the fetch running for export (0: none)
    int m_monthsRuns = 0;       // runs started, so a stopped one's replies are dropped
    std::function<void(bool)> m_monthsDone;
    int m_hotspotsRun = 0;
    int m_hotspotsRuns = 0;
    std::function<void(bool)> m_hotspotsDone;
    QHash<QString, QHash<qint64, int>> m_hotspotSpecies;   // by plan::TripPlan::searchKey()
    QHash<qint64, geo::GeoShape> m_outlines;
    QSet<qint64> m_outlinesAsked;
    QString m_exportFile;       // being exported to (empty: no export)
    QPointer<class PlanMapImage> m_exportMapper;   // the PDF's map, while its tiles come
    QList<QPair<QPointer<QWidget>, bool>> m_lockedWhileExporting;   // and whether each was enabled
    LocationPickerMap *m_map = nullptr;
    MonthBars *m_monthBars = nullptr;
    QHash<QString, QList<int>> m_histograms;   // records by month, per place and taxon
    std::function<bool(qint64)> m_inOpenTree;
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
