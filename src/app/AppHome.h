#pragma once

#include <QSettings>
#include <QString>

namespace pl {

// Where PhotoLife keeps its settings, catalogue and caches. Normally the
// system's places (the registry and %LOCALAPPDATA% on Windows, ~/.config and
// ~/.local/share on Linux). With PHOTOLIFE_HOME=<dir> set, all of them are
// under <dir> on every system -- config/, data/ and cache/, the settings a
// file there (INI on Windows and macOS, not the registry or a plist) -- so
// tests, and a scratch copy, never touch the real ones.
class AppHome
{
public:
    // The override folder, or empty.
    static QString overrideDir();
    // Points every QSettings at the override's INI file (a no-op without
    // one). Run before the first QSettings is made; Settings runs it itself.
    static void apply();
    // The settings' format: a file under the override, else the system's own.
    static QSettings::Format settingsFormat();

    static QString dataDir();    // QStandardPaths::AppDataLocation, or <dir>/data/<org>/<app>
    static QString cacheDir();   // QStandardPaths::CacheLocation, or <dir>/cache/<org>/<app>
};

} // namespace pl
