#pragma once

#include <QHash>
#include <QString>

#include <optional>

namespace pl::inat {

// What gets embedded into a downloaded iNaturalist photo. There's no
// standard EXIF tag for a species identification, so taxonName goes into
// UserComment rather than being invented as a custom tag.
struct ExifFields
{
    QString author;                     // -> Artist / Copyright
    QString dateTimeOriginal;           // "YYYY-MM-DD", or with " HH:MM:SS" when the time is known
    std::optional<double> latitude;
    std::optional<double> longitude;
    QString taxonName;                  // -> UserComment
    std::optional<int> rating;          // 0-5 stars -> Xmp.xmp.Rating and Exif.Image.Rating
    bool removeGps = false;             // takes the whole GPS block out (latitude/longitude then ignored)
    // Notes on the subject (Organise's run notes): `photolife` holds them by
    // name ("sex", "lifeStage", "alive", "flowers", "notes") in PhotoLife's own
    // XMP namespace; `description` goes in dc:description, which other
    // programs show. Empty values are left out.
    QHash<QString, QString> photolife;
    QString description;
};

// Writes `fields` into the JPEG at `path`, in place, via exiv2. Returns false
// (with `*error` set, if given) if the file can't be read as a JPEG or the
// write fails -- the downloaded file itself is left as-is either way, so a
// failed write costs metadata, not the photo.
bool writeExif(const QString &path, const ExifFields &fields, QString *error = nullptr);

// Same as writeExif(), but for a file that must not end up damaged: writes
// into a working copy, verifies the result still opens as a valid image, and
// only then replaces `path` with it. `path` is left completely untouched on
// any failure. Use this instead of writeExif() whenever `path` is someone's
// only copy of the original (as opposed to a freshly-downloaded file that's
// disposable if something goes wrong).
bool writeExifSafely(const QString &path, const ExifFields &fields, QString *error = nullptr);

// Sets the star rating (xmp:Rating, 0-5) in the XMP sidecar at `path` --
// for a RAW file, which is never written to itself. An existing sidecar
// (from Lightroom, darktable...) is updated, keeping everything else in it;
// otherwise a minimal one is created.
bool writeSidecarRating(const QString &path, int rating, QString *error = nullptr);
// Sets the GPS position (exif:GPSLatitude/GPSLongitude) in the XMP sidecar at
// `path`, the same way: an existing sidecar keeps everything else in it.
bool writeSidecarGps(const QString &path, double latitude, double longitude, QString *error = nullptr);
// Writes notes (see ExifFields::photolife / description) into the XMP sidecar
// at `path`, created if there isn't one; everything else in it stays.
bool writeSidecarNotes(const QString &path, const QHash<QString, QString> &photolife, const QString &description,
                       QString *error = nullptr);
// PhotoLife's XMP namespace, for the notes.
inline constexpr const char *kPhotoLifeXmpNs = "https://photolife-nature.web.app/ns/1.0/";

// Takes the GPS position out of the XMP sidecar at `path`, keeping everything
// else in it. True when there's no sidecar: nothing to remove.
bool removeSidecarGps(const QString &path, QString *error = nullptr);
// One coordinate in XMP's form: "25,57.25440S".
QString xmpCoordinate(double value, bool latitude);

} // namespace pl::inat
