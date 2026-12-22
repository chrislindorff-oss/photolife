#include "geo/GeotagWriter.h"

#include "inat/ExifWriter.h"
#include "scan/Exif.h"
#include "scan/FileScanner.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <QPointF>

#include <algorithm>
#include <cmath>
#include <optional>

namespace pl::geo {
namespace {

bool isRaw(const QString &path)
{
    return scan::FileScanner::rawExtensions().contains(QFileInfo(path).suffix().toLower());
}

bool isJpeg(const QString &path)
{
    const QString ext = QFileInfo(path).suffix().toLower();
    return ext == QLatin1String("jpg") || ext == QLatin1String("jpeg") || ext == QLatin1String("jpe");
}

// Puts the file's modification time back: a location isn't an edit, and
// Organise recognises a shot by it.
void keepDate(const QString &path, const QDateTime &modified)
{
    QFile file(path);
    if (file.open(QIODevice::ReadWrite))
        file.setFileTime(modified, QFileDevice::FileModificationTime);
}

bool samePlace(const scan::ExifData &exif, double latitude, double longitude)
{
    // EXIF keeps seconds to 1/100: about 30 cm.
    return exif.hasGps() && std::abs(*exif.latitude - latitude) < 1e-5
           && std::abs(*exif.longitude - longitude) < 1e-5;
}

} // namespace

bool GeotagWriter::canWriteIntoRaw(const QString &path)
{
    static const QStringList kinds = {QStringLiteral("nef"), QStringLiteral("nrw"), QStringLiteral("cr2"),
                                      QStringLiteral("arw"), QStringLiteral("dng"), QStringLiteral("orf"),
                                      QStringLiteral("pef"), QStringLiteral("rw2"), QStringLiteral("srw")};
    return kinds.contains(QFileInfo(path).suffix().toLower());
}

namespace {
bool rewriteRaw(const QString &path, const std::optional<QPointF> &place, QString *error);   // x = latitude
}

bool GeotagWriter::writeIntoRaw(const QString &path, double latitude, double longitude, QString *error)
{
    return rewriteRaw(path, QPointF(latitude, longitude), error);
}

bool GeotagWriter::removeFromRaw(const QString &path, QString *error)
{
    return rewriteRaw(path, std::nullopt, error);
}

namespace {

// The RAW at `path` with its location set to `place`, or removed without one.
bool rewriteRaw(const QString &path, const std::optional<QPointF> &place, QString *error)
{
    auto fail = [error](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    if (!GeotagWriter::canWriteIntoRaw(path))
        return fail(QStringLiteral("this kind of RAW can't be written to"));
    const scan::ExifData before = scan::readTiffExif(path);
    if (!before.hasDate())
        return fail(QStringLiteral("its metadata couldn't be read, so it's left as it is"));
    const QDateTime modified = QFileInfo(path).lastModified();
    const qint64 size = QFileInfo(path).size();

    const QString temp = path + QStringLiteral(".photolife-tmp");
    QFile::remove(temp);   // a leftover from an earlier failed attempt
    if (!QFile::copy(path, temp))
        return fail(QStringLiteral("couldn't make a working copy"));
    inat::ExifFields fields;
    if (place) {
        fields.latitude = place->x();
        fields.longitude = place->y();
    } else {
        fields.removeGps = true;
    }
    QString why;
    if (!inat::writeExif(temp, fields, &why)) {
        QFile::remove(temp);
        return fail(why);
    }
    // The copy must still be the same photo, now with the position -- and
    // not suspiciously shrunk -- before it may replace the original.
    const scan::ExifData after = scan::readTiffExif(temp);
    if (after.dateTimeOriginal != before.dateTimeOriginal || after.cameraModel != before.cameraModel
        || (place ? !samePlace(after, place->x(), place->y()) : after.hasGps())
        || QFileInfo(temp).size() < size * 9 / 10) {
        QFile::remove(temp);
        return fail(QStringLiteral("the written copy didn't read back intact, so the original is left as it is"));
    }
    keepDate(temp, modified);
    if (!QFile::remove(path)) {
        QFile::remove(temp);
        return fail(QStringLiteral("couldn't replace the original"));
    }
    if (!QFile::rename(temp, path))
        return fail(QStringLiteral("written, but couldn't be put in place: the copy is at %1").arg(temp));
    return true;
}

} // namespace

GeotagWriter::Result GeotagWriter::clearShot(const QStringList &renditions, const QString &baseName, bool intoRaw)
{
    Result out;
    if (renditions.isEmpty())
        return out;
    QStringList sidecars;
    const QDir dir = QFileInfo(renditions.first()).absoluteDir();
    sidecars << dir.filePath(baseName + QStringLiteral(".xmp"));
    for (const QString &path : renditions) {
        const QString name = QFileInfo(path).fileName();
        sidecars << path + QStringLiteral(".xmp");
        if (isJpeg(path)) {
            if (!scan::readJpegExif(path).hasGps())
                continue;
            const QDateTime modified = QFileInfo(path).lastModified();
            inat::ExifFields fields;
            fields.removeGps = true;
            QString error;
            if (inat::writeExifSafely(path, fields, &error))
                keepDate(path, modified);
            else
                out.failures << QStringLiteral("%1: %2").arg(name, error);
        } else if (isRaw(path) && scan::readTiffExif(path).hasGps()) {
            QString error;
            if (!intoRaw || !canWriteIntoRaw(path))
                out.failures << QStringLiteral("%1: the location is inside the RAW file itself, which is only "
                                               "changed when \"Save a RAW's location\" is set to inside the RAW in "
                                               "Set Location on Map").arg(name);
            else if (!removeFromRaw(path, &error))
                out.failures << QStringLiteral("%1: %2").arg(name, error);
        }
    }
    for (const QString &sidecar : std::as_const(sidecars)) {
        if (!QFileInfo::exists(sidecar) || !scan::readXmpGps(sidecar).hasGps())
            continue;
        QString error;
        if (!inat::removeSidecarGps(sidecar, &error))
            out.failures << QStringLiteral("%1: %2").arg(QFileInfo(sidecar).fileName(), error);
    }
    return out;
}

GeotagWriter::Result GeotagWriter::writeShot(const QStringList &renditions, const QString &baseName,
                                             double latitude, double longitude, RawMode rawMode)
{
    Result out;
    bool needsSidecar = false;
    for (const QString &path : renditions) {
        const QString name = QFileInfo(path).fileName();
        if (isJpeg(path)) {
            const QDateTime modified = QFileInfo(path).lastModified();
            inat::ExifFields fields;
            fields.latitude = latitude;
            fields.longitude = longitude;
            QString error;
            if (inat::writeExifSafely(path, fields, &error))
                keepDate(path, modified);
            else
                out.failures << QStringLiteral("%1: %2").arg(name, error);
        } else if (isRaw(path)) {
            if (rawMode != RawMode::RawOnly)
                needsSidecar = true;
            if (rawMode == RawMode::Sidecar)
                continue;
            QString error;
            if (!canWriteIntoRaw(path)) {
                if (rawMode == RawMode::RawOnly)
                    out.failures << QStringLiteral("%1: this kind of RAW can't hold a location, so it needs "
                                                   "an .xmp sidecar").arg(name);
            } else if (!writeIntoRaw(path, latitude, longitude, &error)) {
                out.failures << QStringLiteral("%1: %2").arg(name, error);
            }
        }
    }
    const bool anyRaw = std::any_of(renditions.cbegin(), renditions.cend(), isRaw);
    if (!anyRaw || renditions.isEmpty())
        return out;

    // Every sidecar the shot already has, else a new one by its base name.
    const QDir dir = QFileInfo(renditions.first()).absoluteDir();
    QStringList sidecars;
    const QString shared = dir.filePath(baseName + QStringLiteral(".xmp"));
    if (QFileInfo::exists(shared))
        sidecars << shared;
    for (const QString &path : renditions) {
        if (QFileInfo::exists(path + QStringLiteral(".xmp")))
            sidecars << path + QStringLiteral(".xmp");
    }
    if (!needsSidecar) {
        // The RAW holds it: a sidecar is touched only so that an old location
        // in it doesn't contradict the new one.
        sidecars.erase(std::remove_if(sidecars.begin(), sidecars.end(),
                                      [](const QString &s) { return !scan::readXmpGps(s).hasGps(); }),
                       sidecars.end());
    } else if (sidecars.isEmpty()) {
        sidecars << shared;
        out.createdSidecar = shared;
    }
    for (const QString &sidecar : std::as_const(sidecars)) {
        QString error;
        if (!inat::writeSidecarGps(sidecar, latitude, longitude, &error)) {
            out.failures << QStringLiteral("%1: %2").arg(QFileInfo(sidecar).fileName(), error);
            if (sidecar == out.createdSidecar && !QFileInfo::exists(sidecar))
                out.createdSidecar.clear();
        }
    }
    return out;
}

} // namespace pl::geo
