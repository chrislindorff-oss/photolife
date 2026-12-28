#pragma once

#include <QString>

namespace pl {

// Opens the platform file manager with `path` selected, where the platform
// or desktop supports it; otherwise just its folder. Nothing for a path that
// isn't there.
void revealInFileManager(const QString &path);

} // namespace pl
