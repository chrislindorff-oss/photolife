#pragma once

#include "coverage/LibraryStats.h"
#include "inat/InatStats.h"
#include "inat/RegionCounter.h"

#include <QHash>
#include <QTimer>
#include <QWidget>

#include <functional>
#include <memory>
#include <optional>

class QAction;
class QComboBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QStackedWidget;
class QThread;
class QVBoxLayout;

namespace pl {

class Application;
class BarRow;
class ColumnChart;
class ColumnsLayout;
class EmptyCard;
class SpeciesTile;
class StatTile;
class StatsCard;
class TabHeader;

namespace inat {
class PresenceCheck;
}

// The Stats view: your photography as a whole, whatever reference tree is
// open. Headline numbers, then a card for each subject -- species by group,
// the years, places, your most photographed species, your species set against
// your own iNaturalist observations, and how much of a region you've
// photographed. A period (all time or a year) applies to every card, and the
// numbers open the species behind them.
//
// The catalogue is read on a thread of its own, when the page is first seen
// and when something has changed since; a period needs no reading again.
class StatsPage : public QWidget
{
    Q_OBJECT

public:
    explicit StatsPage(Application &app, QWidget *parent = nullptr);
    ~StatsPage() override;

    // Photos, names or places may have changed: counted again, now if it's
    // on show, else when it next is.
    void libraryChanged();
    // Basic leaves out the two iNaturalist cards.
    void setAdvanced(bool advanced);
    // The window's actions the cards offer.
    void setCardActions(QAction *addFolder, QAction *openInat);
    // Whether the catalogue may be changed (reading observations is kept in
    // it); says why not when it can't.
    void setCanEdit(std::function<bool()> canEdit) { m_canEdit = std::move(canEdit); }

    int year() const;            // 0: all time
    void setYear(int year);
    bool isLoading() const { return m_thread != nullptr; }
    const coverage::LibraryStats &stats() const { return m_stats; }

signals:
    void showTaxon(qint64 inatId);
    void filled();   // the cards show what was counted

protected:
    void showEvent(QShowEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    struct Loaded
    {
        coverage::LibraryData library;
        inat::ObservedSpecies observed;
    };
    void buildCards();
    void reload();
    void loaded(const std::shared_ptr<Loaded> &data);
    void fillYears();
    void fill();
    void fillTiles();
    void fillGroups();
    void fillTime();
    void fillTop();
    void fillPlaces();
    void fillInat();
    void fillRegion();
    void showThumbnails();
    void sizeColumns();
    QString periodText() const;   // "all time", "in 2025"

    // `count` rows in `box`, made or hidden as needed.
    QList<BarRow *> rows(QVBoxLayout *box, QList<BarRow *> &kept, int count, const std::function<void(int)> &opened);

    void readObservations(bool all);
    void chooseRegion();
    void countRegion();

    void openSpecies(const QString &title, const coverage::SpeciesQuery &query);
    void openSpecies(const QString &title, const QList<qint64> &ids, bool withObservations);

    Application &m_app;
    std::function<bool()> m_canEdit;
    bool m_advanced = true;
    bool m_stale = true;
    bool m_again = false;   // changed while it was being read
    QTimer m_changed;
    QThread *m_thread = nullptr;
    std::shared_ptr<Loaded> m_data;
    coverage::LibraryStats m_stats;
    inat::LibraryVsInat m_split;

    TabHeader *m_header = nullptr;
    QComboBox *m_period = nullptr;
    QStackedWidget *m_body = nullptr;
    EmptyCard *m_empty = nullptr;
    QPushButton *m_addFolder = nullptr;
    QWidget *m_page = nullptr;
    ColumnsLayout *m_tiles = nullptr;
    ColumnsLayout *m_cards = nullptr;

    StatTile *m_photos = nullptr;
    StatTile *m_species = nullptr;
    StatTile *m_new = nullptr;
    StatTile *m_places = nullptr;

    QVBoxLayout *m_groupBox = nullptr;
    QList<BarRow *> m_groupRows;

    StatsCard *m_timeCard = nullptr;
    ColumnChart *m_speciesChart = nullptr;
    ColumnChart *m_totalChart = nullptr;
    ColumnChart *m_photosChart = nullptr;
    QLabel *m_records = nullptr;

    StatsCard *m_topCard = nullptr;
    QList<SpeciesTile *> m_topTiles;
    QHash<QString, int> m_thumbKeys;   // ThumbnailCache key -> tile
    QHash<int, coverage::PhotoPreview> m_previews;

    QLabel *m_regionsTitle = nullptr;
    QLabel *m_townsTitle = nullptr;
    QVBoxLayout *m_regionsBox = nullptr;
    QVBoxLayout *m_townsBox = nullptr;
    QList<BarRow *> m_regionRows;
    QList<BarRow *> m_townRows;
    QLabel *m_noPlace = nullptr;

    StatsCard *m_inatCard = nullptr;
    QPushButton *m_inatUpdate = nullptr;
    QPushButton *m_inatOpen = nullptr;
    QPushButton *m_inatRead = nullptr;
    QPushButton *m_inatStop = nullptr;
    QLabel *m_inatNote = nullptr;
    QLabel *m_inatTotals = nullptr;
    BarRow *m_inatBar = nullptr;
    QWidget *m_inatLegend = nullptr;
    QList<QPushButton *> m_inatParts;
    QVBoxLayout *m_inatBox = nullptr;
    QList<BarRow *> m_inatRows;
    inat::PresenceCheck *m_reader = nullptr;
    QString m_inatProblem;

    StatsCard *m_regionCard = nullptr;
    QPushButton *m_regionChoose = nullptr;
    QPushButton *m_regionUpdate = nullptr;
    QPushButton *m_regionStop = nullptr;
    QProgressBar *m_regionProgress = nullptr;
    QLabel *m_regionNote = nullptr;
    QVBoxLayout *m_regionBox = nullptr;
    QList<BarRow *> m_coverRows;
    inat::RegionCounter *m_counter = nullptr;
    std::optional<inat::RegionCounts> m_region;
    QString m_regionProblem;
};

} // namespace pl
