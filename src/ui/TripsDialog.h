#pragma once

#include "coverage/PhotoFilter.h"

#include <QString>

class QWidget;

namespace pl {

class Application;

// Trips: named date ranges, each with words from the places or a saved map
// place if you like. The reference tree's Taken box lists them; choosing one
// counts only its photos. Kept in Settings::lifeListTrips() as
// "name\tfrom\tto\tplace words" (ISO dates).
namespace trips {

// Opens the trips editor. True when OK was pressed (the trips are saved);
// `added`, if given, is the index of the last trip added, or -1.
bool edit(Application &app, QWidget *parent, int *added = nullptr);

// The trips' names, in order.
QStringList names(Application &app);

// The photo filter for trip `index` (empty when there's no such trip): its
// dates, and its place words -- or place:Name, a saved map place.
coverage::PhotoFilter filter(Application &app, int index);

} // namespace trips
} // namespace pl
