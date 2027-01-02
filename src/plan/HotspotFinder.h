#pragma once

#include "taxonomy/TaxonomyTypes.h"

#include <QList>
#include <QString>

namespace pl::plan {

// Finding a trip's hotspots: the parks and reserves iNaturalist knows in its
// circle, and the busiest spots its observations cluster at. These are the
// pure parts -- what to keep, how to join cells into spots, which map tiles
// to ask about; HotspotSuggestDialog asks iNaturalist.
struct Candidate
{
    QString name;
    qint64 placeId = 0;   // an iNaturalist place (0: a busy spot, a circle)
    double latitude = 0.0;
    double longitude = 0.0;
    int radiusKm = 2;
    double distanceKm = 0.0;   // from the trip's middle
    int observations = 0;      // a busy spot's, in the grid
    int species = -1;          // recorded there in the search months (-1: not asked yet)
    QString outline;           // a place's geometry_geojson
    QString ebirdId;           // an eBird hotspot ("L123"; empty: not one)
    int ebirdSpecies = 0;      // birds ever recorded there, all months
    int toPhotograph = -1;     // those you have no photo of (-1: not asked yet)
    bool isEbird() const { return !ebirdId.isEmpty(); }
    bool isPlace() const { return placeId > 0; }
};

// The places to suggest from iNaturalist's places/nearby: not states or
// shires (admin areas), their middle in the circle, smaller than a quarter of
// the circle's box -- the biggest first, at most `limit`.
QList<Candidate> placeCandidates(const QList<taxonomy::Place> &places, double latitude, double longitude,
                                 int radiusKm, int limit = 8);

// A grid cell with observations (iNaturalist's observation grid).
struct BusyCell
{
    double latitude = 0.0;
    double longitude = 0.0;
    int count = 0;
};

// The busiest spots: cells in the circle joined to their neighbours within
// 1.5 km, the most observations first, each a circle of 1-3 km round its
// cells' weighted middle. Spots inside one of `avoid` (the parks suggested
// or hotspots already added) are left out; at most `limit`. Each is named
// "Busy spot near <the nearest of `places`>" (or numbered).
QList<Candidate> busySpots(const QList<BusyCell> &cells, double latitude, double longitude, int radiusKm,
                           const QList<Candidate> &avoid, const QList<taxonomy::Place> &places, int limit = 6);

// The map tiles covering the circle, at the most detailed zoom (13 at most)
// with no more than `maxTiles` of them.
struct GridTile
{
    int zoom = 0;
    int x = 0;
    int y = 0;
};
QList<GridTile> gridTiles(double latitude, double longitude, int radiusKm, int maxTiles = 9);

} // namespace pl::plan
