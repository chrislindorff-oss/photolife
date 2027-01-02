#pragma once

#include "net/EbirdClient.h"
#include "plan/EbirdNames.h"
#include "plan/TripPlan.h"
#include "taxonomy/TaxonomyTypes.h"

#include <QDate>
#include <QHash>
#include <QList>
#include <QSet>
#include <QString>

#include <optional>

// What eBird adds to the Trip Planner's list of targets: which bird each is,
// when it was last reported nearby, and the birds iNaturalist has none of
// there. No window and no network: its answers are given.
namespace pl::plan {

inline constexpr qint64 kBirds = 3;   // Aves, on iNaturalist

// Whether a search of `root` (0: all life) has birds in it; nullopt when
// it's in no tree, so only iNaturalist can say.
std::optional<bool> hasBirds(const QString &connectionName, qint64 root);

// eBird only knows the last 30 days, so a trip is checked by itself when
// it's under way or starts within 30 days.
bool checksEbirdItself(const TripPlan &trip, const QDate &today);

// A bird's newest report near a place.
struct EbirdSighting
{
    net::EbirdReport last;
    double km = 0.0;
    bool rare = false;        // notable there, says eBird
    bool confirmed = true;    // rare: one of its reports has been reviewed
};

// By species code: `recent` (each bird's newest report) and `rare` (every
// notable one), measured from the place. Hybrids and "sp." are left out.
QHash<QString, EbirdSighting> ebirdSightings(const EbirdNames &names, const QList<net::EbirdReport> &recent,
                                             const QList<net::EbirdReport> &rare, double latitude, double longitude);

// The eBird codes of these birds, by iNaturalist id: by scientific name (a
// subspecies by its species'), else common name, else another name kept.
QHash<qint64, QString> ebirdCodes(const QString &connectionName, const EbirdNames &names,
                                  const QList<taxonomy::Taxon> &birds);

// The other way: the species kept in the catalogue for these codes, by the
// same names. Those it doesn't know are left out.
struct KnownBird
{
    qint64 inatId = 0;
    QString scientificName;
    QString commonName;
    QString ancestry;
};
QHash<QString, KnownBird> knownBirds(const QString &connectionName, const EbirdNames &names, const QSet<QString> &codes);

} // namespace pl::plan
