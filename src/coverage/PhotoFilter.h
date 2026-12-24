#pragma once

#include "geo/GeoBox.h"

#include <QDate>
#include <QString>
#include <QVariantList>

#include <optional>

namespace pl::coverage {

// Which photos count: those taken in a period (a year, a month, a day, a
// trip's dates) and/or at a place. The reference tree's Taken and Where
// boxes set one, and the tree's counts, its photo grids, the Life List and
// Statistics all count only the photos it lets through. Undated photos never
// fall in a period; a photo's place is the town looked up from its GPS, or --
// with none looked up -- the place typed in its file name.
struct PhotoFilter
{
    QDate from;     // invalid: any time
    QDate to;       // invalid with a valid `from`: up to today

    // A place chosen from the Where list, as the looked-up places spell it:
    // "Halls Gap, Victoria, Australia" (a town), "Victoria, Australia" (a
    // state) or "Australia". A photo there or anywhere inside it counts.
    QString place;
    QString placeName;   // its own name ("Halls Gap"), for photos with no GPS

    QString words;   // a trip's place words: all must be in the photo's place
    std::optional<geo::GeoBox> area;   // a saved map place; nullopt: anywhere
    bool noPlace = false;   // only photos with no town looked up (no GPS, or not looked up yet)

    QString whenLabel;    // "2025", "March 2025", "Grampians trip"
    QString whereLabel;   // "Victoria", "Anakie Gorge"; empty for a trip's own place

    bool hasPeriod() const { return from.isValid(); }
    bool hasPlace() const
    {
        return noPlace || !place.isEmpty() || !words.trimmed().isEmpty() || area.has_value();
    }
    bool isEmpty() const { return !hasPeriod() && !hasPlace(); }
    // The place tests read the looked-up locality: the query needs localityJoin().
    bool needsLocality() const { return noPlace || !place.isEmpty() || !words.trimmed().isEmpty(); }

    // "2025 at Victoria", "Grampians trip", "Victoria", "an unknown place"
    // (noPlace); empty when isEmpty().
    QString describe() const;

    bool operator==(const PhotoFilter &other) const;
    bool operator!=(const PhotoFilter &other) const { return !(*this == other); }
};

// Old name, from when only the Life List had one.
using LifeListFilter = PhotoFilter;

// The columns a filter's SQL reads.
struct PhotoFilterColumns
{
    QString capturedOn = QStringLiteral("c.captured_on");
    QString latitude = QStringLiteral("c.latitude");
    QString longitude = QStringLiteral("c.longitude");
    QString locality = QStringLiteral("g.locality");          // see localityJoin()
    QString localityText = QStringLiteral("c.locality_text");
};

// The SQL condition (no leading AND; "1=1" for an empty filter) for the
// photos `filter` lets through, with its bind values appended to `binds` in
// order. `today` caps an open-ended period. SQLite and PostgreSQL alike.
QString photoFilterClause(const PhotoFilter &filter, QVariantList &binds,
                          const PhotoFilterColumns &columns = {},
                          const QDate &today = QDate::currentDate());

// LEFT JOIN of the looked-up locality for capture alias `capture`, as alias
// `geo` (geocode_cache keyed by coordinates rounded to 3 places).
QString localityJoin(const QString &capture = QStringLiteral("c"), const QString &geo = QStringLiteral("g"));

// A looked-up locality split up. Places are spelled "Town, State, Country",
// each part left out when not known, so "Victoria, Australia" is a state.
struct PlaceParts
{
    QString town;
    QString state;
    QString country;
};
PlaceParts placeParts(const QString &locality);

// True when `name` (any case) is a country's name.
bool isCountryName(const QString &name);

} // namespace pl::coverage
