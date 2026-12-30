#pragma once

#include "coverage/PhotoFilter.h"

#include <QHash>
#include <QString>

#include <optional>

namespace pl::coverage {

// What you've photographed, across the whole catalogue (no tree needed):
// species-level iNaturalist id -> how many photos. A photo of a subspecies,
// variety or hybrid counts for its species; rejected photos don't count;
// auto and confirmed matches do. Read-only; SQLite and PostgreSQL alike.
struct Circle
{
    double latitude = 0.0;
    double longitude = 0.0;
    double radiusKm = 0.0;
};

// `filter` (a trip's dates, its circle's box...) and `circle` narrow it:
// only photos taken then, within the circle.
QHash<qint64, int> photographedSpecies(const QString &connectionName, const PhotoFilter &filter = {},
                                       std::optional<Circle> circle = std::nullopt);

} // namespace pl::coverage
