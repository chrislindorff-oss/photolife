#pragma once

// Each test its own settings, catalogue and caches, on every system.
// PHOTOLIFE_HOME puts PhotoLife's under one folder (on Windows the settings
// would otherwise be the registry, shared by every test running at once --
// and with a real PhotoLife on that computer); the XDG folders cover Linux's
// own places for anything else. Call before the first Settings or QSettings.

#include "app/AppHome.h"

#include <QDir>
#include <QString>
#include <QTemporaryDir>

namespace testhome {

// A folder of its own for the test run, removed when it ends.
inline QString tempHome()
{
    static QTemporaryDir dir;
    return dir.path();
}

inline void use(const QString &home = tempHome())
{
    qputenv("PHOTOLIFE_HOME", home.toUtf8());
    qputenv("XDG_CONFIG_HOME", QDir(home).filePath(QStringLiteral("config")).toUtf8());
    qputenv("XDG_DATA_HOME", QDir(home).filePath(QStringLiteral("data")).toUtf8());
    qputenv("XDG_CACHE_HOME", QDir(home).filePath(QStringLiteral("cache")).toUtf8());
    pl::AppHome::apply();
}

} // namespace testhome
