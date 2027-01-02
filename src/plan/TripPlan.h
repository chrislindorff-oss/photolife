#pragma once

#include "geo/GeoBox.h"

#include <QDate>
#include <QList>
#include <QString>

#include <optional>

namespace pl::plan {

// A trip, and the Trip Planner's plan for it. Trips are kept in
// Settings::lifeListTrips() as "name\tfrom\tto\tplace words" (ISO dates);
// a plan adds fields after those, which the Trips editor keeps:
//   4  "lat,lon,radiusKm"   where to look (empty: no place yet)
//   5  the place's name as found ("Anakie, Victoria")
//   6  what to look for: "" (all life), "taxon:<id>|<name>" or "tree:<project id>"
//   7  flags, comma-separated: "anytime" (any month, not the trip's months),
//      "also<n>" (month n searched too, besides the trip's)
//   8  pinned targets' iNaturalist ids, comma-separated
//   9  hotspots, ';' between them: "name|place id (0: a circle)|lat,lon,radiusKm|day|pinned ids|eBird id"
//      (the eBird id only for an eBird hotspot)

// A smaller place visited on the trip -- a park, a wetland, a busy spot --
// searched as the trip is (its months, what to look for), over its own area:
// an iNaturalist place's boundary, or a circle.
struct Hotspot
{
    QString name;
    qint64 placeId = 0;    // an iNaturalist place (its boundary); 0: the circle
    double latitude = 0.0;   // the circle's middle (a place's: roughly, for the map)
    double longitude = 0.0;
    int radiusKm = 2;      // the circle's (a place: how big it roughly is)
    QDate day;             // when it's visited (optional): the itinerary's order
    QList<qint64> pinned;

    QString ebirdId;       // an eBird hotspot's location ("L123"), or empty

    bool isPlace() const { return placeId > 0; }
    bool isEbird() const { return !ebirdId.isEmpty(); }
};

struct TripPlan
{
    QString name;
    QDate from;
    QDate to;
    QString placeWords;   // the Trips editor's place words (or place:Name)

    bool hasPlace = false;
    double latitude = 0.0;
    double longitude = 0.0;
    int radiusKm = 25;
    QString placeLabel;

    QString lookFor;
    bool anyTime = false;
    QList<int> alsoMonths;   // searched besides the trip's months (1-12, in order)
    QList<qint64> pinned;
    QList<Hotspot> hotspots;   // as added

    // The hotspots' indexes in visiting order: those with a day by day, then
    // the rest as added.
    QList<int> itinerary() const;
    // Hotspot `index`'s number on the map and in the export (1 first), by itinerary.
    int hotspotNumber(int index) const;
    // What a search of the trip (hotspot -1) or a hotspot depends on -- its
    // area, the months, what's looked for -- for caching its answer.
    QString searchKey(int hotspot = -1) const;

    // What `lookFor` means.
    qint64 lookForTaxon() const;      // 0: all life, or a tree
    QString lookForName() const;      // the taxon's name, as saved
    int lookForTree() const;          // 0: not a tree
    static QString taxonLookFor(qint64 inatId, const QString &name);
    static QString treeLookFor(int projectId);

    // The circle's bounding box, when there's a place.
    std::optional<geo::GeoBox> circleBox() const;
    // The months iNaturalist is asked about (any year): the trip's, then
    // alsoMonths not among them. None (any month) with anyTime, dates
    // spanning a year, all twelve, or neither dates nor months added.
    QList<int> months() const;
    // Just the trip's (monthsCovered()).
    QList<int> tripMonths() const;
};

TripPlan parseTrip(const QString &line);
QString formatTrip(const TripPlan &plan);

// The calendar months from..to covers, in order: 28 Dec - 3 Jan is {12, 1}.
// Empty (any month) when either date is invalid or they span 12 months or more.
QList<int> monthsCovered(const QDate &from, const QDate &to);

// Great-circle distance in km.
double distanceKm(double lat1, double lon1, double lat2, double lon2);
// The box around a circle (clamped at the poles; not across the 180th meridian).
geo::GeoBox boxAround(double latitude, double longitude, double radiusKm);

} // namespace pl::plan
