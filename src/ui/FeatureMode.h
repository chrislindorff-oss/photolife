#pragma once

#include <QString>

namespace pl {

class Settings;

// Basic or Advanced features, the first time PhotoLife decides: a fresh
// start is Basic; an install already in use -- photos or reference trees in
// the catalogue, a server catalogue, an iNaturalist username -- is Advanced,
// so nothing it uses disappears after an upgrade.
bool defaultAdvancedFeatures(const QString &connectionName, const Settings &settings);

} // namespace pl
