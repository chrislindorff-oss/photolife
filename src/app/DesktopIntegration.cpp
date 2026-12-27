#include "app/DesktopIntegration.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>

namespace pl::DesktopIntegration {
namespace {

constexpr int kSizes[] = {16, 24, 32, 48, 64, 128, 256, 512};

// Marks an entry PhotoLife wrote itself, so it knows it may replace or remove it.
constexpr const char *kMarker = "X-PhotoLife-Generated=true";

QString iconResource(int size)
{
    return QStringLiteral(":/icons/photolife-%1.png").arg(size);
}

QString desktopFileName()
{
    return QString::fromLatin1(kDesktopId) + QStringLiteral(".desktop");
}

// An Exec argument, quoted as the Desktop Entry spec asks.
QString quotedArgument(const QString &argument)
{
    QString out;
    for (const QChar c : argument) {
        if (c == QLatin1Char('"') || c == QLatin1Char('`') || c == QLatin1Char('$') || c == QLatin1Char('\\'))
            out += QLatin1Char('\\');
        if (c == QLatin1Char('%'))
            out += QLatin1Char('%');
        out += c;
    }
    return QLatin1Char('"') + out + QLatin1Char('"');
}

// Writes `bytes` to `path` unless it holds them already. True when written.
bool writeIfChanged(const QString &path, const QByteArray &bytes)
{
    QFile current(path);
    if (current.open(QIODevice::ReadOnly) && current.readAll() == bytes)
        return false;
    current.close();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        qWarning("Couldn't write %s", qPrintable(path));
        return false;
    }
    return true;
}

// The copy that's running: an AppImage's own file (the executable itself is
// inside its temporary mount), else this executable.
QString runningExecutable()
{
    const QString appImage = qEnvironmentVariable("APPIMAGE");
    if (!appImage.isEmpty() && QFileInfo::exists(appImage))
        return QFileInfo(appImage).absoluteFilePath();
    return QCoreApplication::applicationFilePath();
}

// A photolife.desktop installed for the whole system (not ours, and not the
// one inside a running AppImage, whose folders it adds to the search).
bool installedSystemWide(const QString &ours)
{
    const QString appDir = qEnvironmentVariable("APPDIR");
    const QStringList found = QStandardPaths::locateAll(
        QStandardPaths::GenericDataLocation, QStringLiteral("applications/") + desktopFileName());
    for (const QString &path : found) {
        const QString clean = QFileInfo(path).absoluteFilePath();
        if (clean == ours)
            continue;
        if (!appDir.isEmpty() && clean.startsWith(QDir(appDir).absolutePath() + QLatin1Char('/')))
            continue;
        return true;
    }
    return false;
}

} // namespace

QIcon appIcon()
{
    QIcon icon;
    for (const int size : kSizes)
        icon.addFile(iconResource(size), QSize(size, size));
    return icon;
}

void applyToApplication()
{
    QApplication::setWindowIcon(appIcon());
    // Wayland's app id and the desktop's link from a window to its entry.
    QGuiApplication::setDesktopFileName(QString::fromLatin1(kDesktopId));
}

QString desktopEntry(const QString &executable)
{
    return QStringLiteral("[Desktop Entry]\n"
                          "Type=Application\n"
                          "Name=%5\n"
                          "GenericName=Nature Photo Catalogue\n"
                          "Comment=Catalogue nature photos against a taxonomic tree\n"
                          "Exec=%1 %F\n"
                          "TryExec=%2\n"
                          "Icon=%3\n"
                          "Terminal=false\n"
                          "StartupWMClass=PhotoLife\n"
                          "Categories=Graphics;Photography;\n"
                          "Keywords=photo;nature;taxonomy;iNaturalist;species;\n"
                          "%4\n")
        .arg(quotedArgument(executable), executable, QString::fromLatin1(kDesktopId),
             QString::fromLatin1(kMarker), QString::fromLatin1(kDisplayName));
}

void ensureInApplicationsMenu()
{
#if defined(Q_OS_LINUX)
    const QString dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (dataHome.isEmpty())
        return;
    const QString entryPath = QDir(dataHome).filePath(QStringLiteral("applications/") + desktopFileName());

    QFile existing(entryPath);
    const bool ours = !existing.exists()
                      || (existing.open(QIODevice::ReadOnly) && existing.readAll().contains(kMarker));
    existing.close();
    if (!ours)
        return;   // one you made yourself: yours to keep

    if (installedSystemWide(entryPath)) {
        if (QFileInfo::exists(entryPath))
            QFile::remove(entryPath);   // the system's entry is the one; no second
        return;
    }

    bool iconsChanged = false;
    for (const int size : kSizes) {
        QFile resource(iconResource(size));
        if (!resource.open(QIODevice::ReadOnly))
            continue;
        const QString path = QDir(dataHome).filePath(
            QStringLiteral("icons/hicolor/%1x%1/apps/%2.png").arg(size).arg(QString::fromLatin1(kDesktopId)));
        iconsChanged = writeIfChanged(path, resource.readAll()) || iconsChanged;
    }
    const QString hicolor = QDir(dataHome).filePath(QStringLiteral("icons/hicolor"));
    // A cache of the user's icons that doesn't know the new one would hide it.
    if (iconsChanged && QFileInfo::exists(QDir(hicolor).filePath(QStringLiteral("icon-theme.cache"))))
        QProcess::startDetached(QStringLiteral("gtk-update-icon-cache"),
                                {QStringLiteral("-f"), QStringLiteral("-t"), QStringLiteral("-q"), hicolor});

    if (writeIfChanged(entryPath, desktopEntry(runningExecutable()).toUtf8()))
        QProcess::startDetached(QStringLiteral("update-desktop-database"),
                                {QStringLiteral("-q"), QFileInfo(entryPath).absolutePath()});
#endif
}

} // namespace pl::DesktopIntegration
