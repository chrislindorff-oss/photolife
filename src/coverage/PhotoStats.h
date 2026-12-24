#pragma once

#include "coverage/PhotoFilter.h"

#include <QDate>
#include <QList>
#include <QString>

namespace pl::coverage {

// Counts over a reference tree's photos by when and where they were taken:
// the Taken and Where boxes above the tree, and Statistics.

// One matched photo of one of the tree's species (a subspecies, variety or
// form counts for its species).
struct PhotoSighting
{
    qint64 speciesId = 0;   // iNaturalist id
    int captureId = 0;
    QString day;            // "2025-03-14"; empty when undated (or after today)
    QString locality;       // looked up from its GPS; empty when none
};

// The tree's species photos that `filter` lets through. Read-only.
QList<PhotoSighting> loadSightings(const QString &connectionName, int projectId, const PhotoFilter &filter = {},
                                   const QDate &today = QDate::currentDate());

// The years the tree has dated photos in, newest first.
QList<int> photoYears(const QString &connectionName, int projectId, const QDate &today = QDate::currentDate());

// A place in the Country > State > Town outline, with what was photographed there.
struct PlaceCount
{
    QString key;    // as PhotoFilter::place takes it: "Victoria, Australia"
    QString name;   // "Victoria"
    enum Level { Country, State, Town } level = Town;
    int species = 0;
    int photos = 0;
    QList<PlaceCount> children;   // by species, most first
};

// The keys (as PhotoFilter::place takes them) of a locality and of the
// places containing it, outermost first: "Australia", "Victoria, Australia",
// "Halls Gap, Victoria, Australia".
QStringList placeKeys(const QString &locality);

// The looked-up places of `sightings` as an outline, countries first by
// species, a part not known skipped (a town with no state sits under its
// country). Photos with no place looked up aren't in it.
QList<PlaceCount> placeOutline(const QList<PhotoSighting> &sightings);

// Species and photos in one year and in each of its months.
struct YearCount
{
    int year = 0;
    int species = 0;
    int photos = 0;
    int newSpecies = 0;            // first photographed ever (by `allTime`) in that year
    QList<int> monthSpecies = QList<int>(12, 0);
    QList<int> monthPhotos = QList<int>(12, 0);
};

// By year, oldest first, a species counting once a year (and once a month).
// `allTime` -- every sighting, unfiltered -- says which were new.
QList<YearCount> yearCounts(const QList<PhotoSighting> &sightings, const QList<PhotoSighting> &allTime);

struct PhotoTotals
{
    int species = 0;
    int photos = 0;
    int speciesWithoutPlace = 0;   // species with a photo here that has no place looked up
    int photosWithoutPlace = 0;    // photos here with no place looked up
};
PhotoTotals photoTotals(const QList<PhotoSighting> &sightings);

} // namespace pl::coverage
