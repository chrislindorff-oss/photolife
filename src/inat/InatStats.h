#pragma once

#include "coverage/LibraryStats.h"

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QString>

namespace pl::coverage {
class SpeciesIndex;
}

namespace pl::inat {

// The species in the user's own iNaturalist observations, set against the
// species in their photos (the Stats page). Worked out from the observations
// the catalogue already keeps (inat_my_observation): nothing is asked of
// iNaturalist here.
struct ObservedSpecies
{
    struct Row
    {
        qint64 speciesId = 0;   // 0: identified only above species, or not at all
        QString day;            // "2025-03-14"; empty when undated
    };
    QString login;
    QList<Row> rows;            // an observation each
    QHash<qint64, coverage::LibrarySpecies> species;
    QDateTime readAt;           // when the newest of them was read; invalid: none kept
};

// On the caller's connection and thread. `index` needs names.
ObservedSpecies loadObserved(const QString &connectionName, const QString &login,
                             const coverage::SpeciesIndex &index);

// The species an observation counts for, from its taxon and ancestors, as
// SpeciesIndex has them; a taxon the catalogue doesn't know goes by its name
// ("Eremophila divaricata divaricata" is below species, "Calpurnius" above).
qint64 observedSpeciesId(qint64 taxonId, const QList<qint64> &ancestorIds, const QString &name,
                         const coverage::SpeciesIndex &index, int knownRankLevel);

struct SpeciesSplit
{
    qint64 group = 0;
    QList<qint64> onlyPhotos;
    QList<qint64> both;
    QList<qint64> onlyInat;
    int photographed() const { return int(onlyPhotos.size() + both.size()); }
    int observed() const { return int(onlyInat.size() + both.size()); }
};

struct LibraryVsInat
{
    SpeciesSplit all;
    QList<SpeciesSplit> groups;      // the most species first, Other last
    QHash<qint64, int> observations; // by species, those counted
    int observationsCounted = 0;
    int observationsAboveSpecies = 0;   // identified only to a genus or above: in no species
};
// `year` 0: all time; else photos taken and observations made that year.
LibraryVsInat compareWithObserved(const coverage::LibraryData &library, const ObservedSpecies &observed, int year);

} // namespace pl::inat
