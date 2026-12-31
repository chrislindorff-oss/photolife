#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace pl::taxonomy {

// A region a project is scoped to (an iNaturalist place).
struct Place
{
    qint64 inatId = 0;
    QString name;
    QString displayName;
    std::optional<int> adminLevel;
    std::optional<double> bboxSwLat, bboxSwLng, bboxNeLat, bboxNeLng;
    // iNaturalist's ancestor_place_ids -- the places this one lies within,
    // broadest first, ending with itself. Empty = not known.
    QList<qint64> ancestorIds;
    // The place's outline: iNaturalist's geometry_geojson (Polygon or
    // MultiPolygon) as compact JSON text. Empty = not known.
    QString geometryGeoJson;
};

// A taxonomy node plus the alternative names known for it. Decoupled from the
// iNaturalist wire format so the store and the API client can evolve apart.
struct Taxon
{
    qint64 inatId = 0;
    std::optional<qint64> parentInatId;
    QString rank;
    std::optional<int> rankLevel;
    QString name;              // accepted scientific name
    QString commonName;        // preferred vernacular, if any
    QString ancestry;          // "48460/47126/..."
    bool isActive = true;
    // An inactive taxon's current name(s) on iNaturalist: one after a swap or
    // merge, several after a split, none when it's simply retired. Not stored.
    QList<qint64> currentSynonymIds;

    QString photoUrl;          // iNaturalist default_photo, medium size (empty if none)
    QString photoAttribution;  // licence / credit line for photoUrl

    QStringList synonyms;      // other scientific names
    QStringList vernacular;    // common names (commonName included is fine)
    // `synonyms` and `vernacular` are all the names iNaturalist has (the
    // reply carried its full "names" list). Otherwise they're at most the
    // preferred common name, and storing the taxon keeps the names it
    // already has -- see TaxonomyStore::upsertTaxa().
    bool allNames = false;
};

// Conservation status for a taxon in a place.
struct StatusRecord
{
    std::optional<qint64> placeInatId;
    QString status;            // e.g. "Vulnerable", "endangered"
    QString source;            // "inat" | "VBA 2021" | ...
};

// Whether a taxon is native or introduced in a place (see taxon_origin).
struct OriginRecord
{
    std::optional<qint64> placeInatId;
    QString origin;            // "introduced" | "native"
    QString source;            // "VBA 2021" | "iNaturalist" | ...
};

// Resume point for an interrupted build/refresh's species-pagination phase
// (see ProjectBuilder, project_build_checkpoint). Tied to the exact query
// parameters a run resolved -- a later run only honours it if its own
// resolved root taxon, place and page size all match.
struct BuildCheckpoint
{
    qint64 rootTaxonInatId = 0;
    std::optional<qint64> placeInatId;
    int perPage = 0;
    int nextPage = 0;
    int speciesSeen = 0;
    int speciesTotal = 0;
};

// One row of a project's cached tree, for display.
struct TreeNode
{
    qint64 inatId = 0;
    std::optional<qint64> parentInatId;
    QString rank;
    QString name;
    QString commonName;
    bool inRegion = false;
    bool fromChecklist = false;   // project_taxon.from_checklist
    bool isLeafRank = false;   // rank == "species" or below
};

// One photo attached to an observation. Two URLs, deliberately: `previewUrl`
// is a small size, cheap to fetch for a review-grid thumbnail; `downloadUrl`
// is the largest size the parser could resolve, for actually saving the
// photo -- never used just to build a thumbnail, since that would mean
// downloading a full-resolution image only to shrink it. See
// net::inat::parseObservation().
struct ObservationPhoto
{
    qint64 id = 0;
    QString previewUrl;
    QString downloadUrl;
};

// One of a user's iNaturalist observations, for the "Download from
// iNaturalist" feature. Coordinates are the ones the API actually returned:
// true coordinates when the request was authenticated as the observation's
// owner, geoprivacy-obscured (or absent) otherwise -- see HttpClient's
// bearer-token handling.
struct Observation
{
    qint64 id = 0;
    qint64 taxonInatId = 0;
    // The observation's own taxon as iNat reported it -- present even when
    // that taxon isn't in the local taxonomy cache (searches not scoped to a
    // reference tree). Empty for an unidentified observation.
    QString taxonName;
    QString taxonCommonName;
    QString taxonRank;
    QList<qint64> taxonAncestorIds;   // root first, without the taxon itself
    QString observedOn;               // "YYYY-MM-DD", may be empty
    // When, as the clock read where it was seen (the offset dropped, so it
    // compares with a photo's EXIF time); invalid when only a date was given.
    QDateTime timeObserved;
    // The time as it was entered (observed_on_string), read as the clock
    // reads -- whatever zone it was tagged with; invalid when it isn't a
    // plain date and time. iNaturalist shifts a time tagged with the wrong
    // zone (a camera's clock sent as +00:00) into the observation's own, so
    // this is what a photo's EXIF time matches.
    QDateTime timeEntered;
    std::optional<double> latitude;
    std::optional<double> longitude;
    bool locationObscured = false;    // the coordinates may be only rough: some 20 km off
    QString placeGuess;               // iNat's own free-text place description, may be empty
    QList<ObservationPhoto> photos;
    // How the community sees it (when the reply carried these).
    QString qualityGrade;             // "research", "needs_id", "casual"
    qint64 communityTaxonId = 0;      // 0 when there's no community taxon yet
    int identificationsCount = 0;
    int agreements = 0;               // identifications agreeing with the observation's taxon
    int disagreements = 0;
};

} // namespace pl::taxonomy
