#pragma once

#include <QDialog>
#include <QHash>
#include <QList>
#include <QTimer>

#include <optional>

#include "taxonomy/ProjectBuilder.h"

class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QVBoxLayout;

namespace pl::net {
class INatClient;
class TileCache;
}

namespace pl {

class RegionMap;

// New Reference Tree: one dialog. Type a group and, optionally, regions; the
// matches come from iNaturalist as you type, and picking one settles it
// exactly (its iNaturalist id, so its rank too). Each region picked joins
// the list under the field, which clears for another: the tree holds the
// species recorded in any of them. A small map shows where they are. The
// tree's name is filled in from them ("Orchids of Victoria and South
// Australia") until edited by hand, and how many species iNaturalist has
// recorded there -- each once -- is shown before anything is built, with
// what each region added.
class NewProjectDialog : public QDialog
{
    Q_OBJECT

public:
    // `tiles` (may be null) draws the map under the regions.
    explicit NewProjectDialog(net::INatClient &inat, QWidget *parent = nullptr, net::TileCache *tiles = nullptr);

    // The picked taxon and regions, confirmed; the rank comes with the taxon.
    taxonomy::ProjectBuilder::Request request() const;

    // "<Common name> of <Region>": the scientific name when there's no common
    // one, "of the World" with no region; with several, "of Victoria and
    // South Australia", "of A, B and C", or "of A and 3 other regions".
    static QString suggestedName(const taxonomy::Taxon &taxon, const std::optional<taxonomy::Place> &place);
    static QString suggestedName(const taxonomy::Taxon &taxon, const QList<taxonomy::Place> &places);

    // The regions picked, in order; and for tests, what the list says of
    // each ("383 species", "+129 new").
    QList<taxonomy::Place> regions() const;
    QStringList regionCounts() const;

    // For tests: how long typing waits before asking iNaturalist.
    void setLookupDelay(int ms);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct Region
    {
        taxonomy::Place place;
        int total = -1;   // species in it and the regions before it; -1: not counted yet
    };

    void searchTaxa();
    void searchPlaces();
    void pickTaxon(int row);
    void addRegion(int row);
    void removeRegion(int index);
    void clearTaxon();
    void refreshName();
    // Counts the species of the regions from `from` on (each with those
    // before it), and of all of them for the size line.
    void countSpecies(int from = 0);
    void showRegions();
    void showSize();
    void updateMap();
    void fetchOutline(const taxonomy::Place &place);
    void updateBuildState();

    net::INatClient &m_inat;
    QLineEdit *m_taxonSearch = nullptr;
    QListWidget *m_taxa = nullptr;
    QLabel *m_taxonNote = nullptr;
    QLineEdit *m_placeSearch = nullptr;
    QListWidget *m_places = nullptr;
    QLabel *m_placeNote = nullptr;
    QWidget *m_regionBox = nullptr;
    QVBoxLayout *m_regionRows = nullptr;
    RegionMap *m_map = nullptr;
    QLineEdit *m_name = nullptr;
    QLabel *m_size = nullptr;
    QPushButton *m_build = nullptr;

    QTimer m_taxonTimer;
    QTimer m_placeTimer;
    int m_taxonSeq = 0;
    int m_placeSeq = 0;
    int m_countSeq = 0;
    int m_worldTotal = -1;   // with no region; -1: not counted
    QList<taxonomy::Taxon> m_taxonResults;
    QList<taxonomy::Place> m_placeResults;
    std::optional<taxonomy::Taxon> m_taxon;
    QList<Region> m_regions;
    QHash<qint64, QString> m_outlines;   // fetched geometry_geojson, by place; "" while asked or none
    std::optional<qint64> m_previewId;
    bool m_nameEdited = false;
};

} // namespace pl
