#pragma once

#include <QString>

namespace pl::plan {

// iNaturalist places' outlines (geometry_geojson), kept on disk in the
// app's cache folder: a hotspot that's a park is drawn with its boundary,
// and your photos inside it counted, without asking again.
QString placeOutline(qint64 placeId);   // empty: not kept
void keepPlaceOutline(qint64 placeId, const QString &geoJson);

} // namespace pl::plan
