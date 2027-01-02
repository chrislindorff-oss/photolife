#pragma once

#include "coverage/PhotoStats.h"

#include <QDate>
#include <QHash>
#include <QList>
#include <QSet>
#include <QString>

#include <optional>

namespace pl::coverage {

class SpeciesIndex;

// The Stats page's counts: the whole library, whatever tree is open.
//
// A species counts once; a subspecies, variety or form counts for its
// species; auto and confirmed names count, guesses waiting in Review and
// rejected photos don't -- as photographedSpecies() has it.

// One photo, named or not.
struct LibraryPhoto
{
    int id = 0;
    QString day;        // "2025-03-14"; empty when undated (or after today)
    QString locality;   // looked up from its GPS; empty when none
    bool best = false;  // starred
};

struct LibrarySpecies
{
    QString name;
    QString commonName;
    qint64 group = 0;   // taxonomy::lifeGroups(); 0: another
    QString firstDay;   // first photographed; empty when no photo is dated
};

// Everything the counts are made from, read once: a year is then counted
// without going back to the catalogue.
struct LibraryData
{
    bool ok = false;
    QDate today;
    QList<LibraryPhoto> photos;
    QList<PhotoSighting> sightings;         // a photo's species, each pair once
    QHash<qint64, LibrarySpecies> species;  // the photographed ones
    QSet<int> bestShots;
};
// On the caller's connection and thread (any). `index` needs names.
LibraryData loadLibrary(const QString &connectionName, const SpeciesIndex &index,
                        const QDate &today = QDate::currentDate());

struct GroupCount
{
    qint64 group = 0;
    int species = 0;
    int photos = 0;
};

struct TopSpecies
{
    qint64 speciesId = 0;
    int photos = 0;
    int captureId = 0;   // one to show: its newest best shot, or its newest photo
};

// Species and photos in one year or one month of it.
struct PeriodCount
{
    int number = 0;       // the year, or the month (1-12)
    int species = 0;
    int newSpecies = 0;   // of them, photographed for the first time ever
    int photos = 0;       // named or not
};

struct PlaceTotal
{
    QString key;       // as placeKeys() spells it
    QString name;
    QString within;    // "Victoria, Australia" for a town; empty for a country
    int species = 0;
    int photos = 0;    // named ones
};

struct LibraryStats
{
    int year = 0;              // 0: all time
    int photos = 0;
    int namedPhotos = 0;       // named to species
    int undatedPhotos = 0;     // (all time only)
    int photosWithoutPlace = 0;
    int species = 0;
    int newSpeciesYear = 0;    // the year `newSpecies` is about: `year`, or the newest with photos
    int newSpecies = 0;
    int towns = 0;

    QList<GroupCount> groups;      // the most species first, Other last; none empty
    QList<TopSpecies> top;         // the most photographed first
    QList<PeriodCount> periods;    // every year from the first to the last, or the year's 12 months
    QList<PlaceTotal> regions;     // states (a country where no state is known), most species first
    QList<PlaceTotal> townList;

    // Records; empty or 0 when nothing is dated.
    QString bestDay;               // the day with the most species
    int bestDaySpecies = 0;
    QString busiestMonth;          // "2025-09", the month with the most photos
    int busiestMonthPhotos = 0;
    QString longestRunFrom;        // the most days in a row with photos
    QString longestRunTo;
    int longestRun = 0;

    bool isEmpty() const { return photos == 0; }
};

// The years with dated photos, newest first.
QList<int> libraryYears(const LibraryData &data);
// `year` 0: all time. Pure.
LibraryStats libraryStats(const LibraryData &data, int year = 0, int topCount = 8);

// The photographed species behind a number: in a year (0: all time), and, where
// given, of a group, at a place (a PlaceTotal's key), or new that year.
struct SpeciesQuery
{
    int year = 0;
    std::optional<qint64> group;
    QString placeKey;
    bool onlyNew = false;
};
// Species id -> photos.
QHash<qint64, int> speciesFor(const LibraryData &data, const SpeciesQuery &query);

// The file to show each photo by (a JPEG before a RAW).
struct PhotoPreview
{
    QString path;
    QString contentHash;
};
QHash<int, PhotoPreview> photoPreviews(const QString &connectionName, const QList<int> &captureIds);

} // namespace pl::coverage
