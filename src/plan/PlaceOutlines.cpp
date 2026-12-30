#include "plan/PlaceOutlines.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

namespace pl::plan {
namespace {
QString pathFor(qint64 placeId)
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation))
        .filePath(QStringLiteral("place-outlines/%1.json").arg(placeId));
}
} // namespace

QString placeOutline(qint64 placeId)
{
    if (placeId <= 0)
        return {};
    QFile f(pathFor(placeId));
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(f.readAll());
}

void keepPlaceOutline(qint64 placeId, const QString &geoJson)
{
    if (placeId <= 0 || geoJson.isEmpty())
        return;
    const QString path = pathFor(placeId);
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(geoJson.toUtf8());
        f.commit();
    }
}

} // namespace pl::plan
