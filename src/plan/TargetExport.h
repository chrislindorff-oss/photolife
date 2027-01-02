#pragma once

#include <QImage>
#include <QList>
#include <QString>

namespace pl::plan {

// The Trip Planner's list, to take on the trip: as CSV (a spreadsheet) or a
// PDF checklist with a tick box for each species.
struct TargetRow
{
    bool pinned = false;
    QString commonName;
    QString scientificName;
    int records = 0;        // nearby, in the trip's months
    QString bestMonths;     // "Oct, Nov, Dec" (from the season chart, when fetched)
    bool seen = false;
    int yourPhotos = 0;     // anywhere
    bool onTrip = false;    // photographed on the trip
    QList<bool> atHotspot;  // recorded at each of the sheet's hotspots, in their order
    bool ebirdOnly = false; // iNaturalist has no records of it there
    bool rare = false;      // notable there, says eBird
    QString ebirdDay;       // last reported on eBird (empty: not lately), as shown
    QString ebirdWhere;     // empty: a personal location
    double ebirdKm = -1;    // from the middle
};

// One of the trip's hotspots, for the sheet's list of them.
struct SheetHotspot
{
    int number = 0;     // on the map, in visiting order
    QString name;
    QString day;        // when it's visited, as shown (empty: any day)
    QString kind;       // "iNaturalist place", "2 km circle"
    int species = -1;   // recorded there in the search months (-1: not asked)
};

struct TargetSheet
{
    QString title;      // the plan's name
    QString subtitle;   // "Near Anakie, Victoria, within 25 km · 12 Oct 2026 – 15 Oct 2026 · Birds"
    QList<TargetRow> rows;
    QImage map;   // the place on a street map, the circle searched (the PDF only); null: none
    QList<SheetHotspot> hotspots;   // the trip's, in visiting order
    bool fromEbird = false;   // something's eBird's: credited, with its terms, at the end
    bool ebirdReports = false;   // the rows' last reports were asked for
    QString ebirdFetched;     // when they were (a date, as shown)
};

// One header row, then one row per target. Fields with a comma, quote or
// line break are quoted.
QString targetsCsv(const TargetSheet &sheet);
// A PDF checklist; false (and `error`) when it can't be written.
bool writeTargetsPdf(const TargetSheet &sheet, const QString &path, QString *error = nullptr);
// The checklist as HTML (what the PDF lays out).
QString targetsHtml(const TargetSheet &sheet);

} // namespace pl::plan
