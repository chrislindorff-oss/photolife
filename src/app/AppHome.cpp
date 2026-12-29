#include "app/AppHome.h"

#include <QCoreApplication>
#include <QDir>
#include <QStandardPaths>

namespace pl {

namespace {
QString under(const QString &part)
{
    QString path = QDir(AppHome::overrideDir()).filePath(part);
    if (!QCoreApplication::organizationName().isEmpty())
        path = QDir(path).filePath(QCoreApplication::organizationName());
    return QDir(path).filePath(QCoreApplication::applicationName());
}
} // namespace

QString AppHome::overrideDir()
{
    const QString dir = qEnvironmentVariable("PHOTOLIFE_HOME");
    return dir.isEmpty() ? QString() : QDir(dir).absolutePath();
}

namespace {
// Under the override: a file there. Linux's own format already is one (the
// same .conf as ever); Windows' (the registry) and macOS's can't be moved, so
// those use INI.
constexpr QSettings::Format kOverrideFormat =
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    QSettings::IniFormat;
#else
    QSettings::NativeFormat;
#endif
} // namespace

void AppHome::apply()
{
    const QString dir = overrideDir();
    if (dir.isEmpty())
        return;
    QSettings::setDefaultFormat(kOverrideFormat);
    QSettings::setPath(kOverrideFormat, QSettings::UserScope, QDir(dir).filePath(QStringLiteral("config")));
}

QSettings::Format AppHome::settingsFormat()
{
    apply();
    return overrideDir().isEmpty() ? QSettings::NativeFormat : kOverrideFormat;
}

QString AppHome::dataDir()
{
    return overrideDir().isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                                   : under(QStringLiteral("data"));
}

QString AppHome::cacheDir()
{
    return overrideDir().isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
                                   : under(QStringLiteral("cache"));
}

} // namespace pl
