#pragma once

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

namespace pl::scan {

// Housekeeping for the local catalogue that isn't part of a scan: forgetting
// captures the user no longer wants tracked, and finding the ones whose files
// have vanished from disk (typically left behind when a file was renamed or
// moved and the rescan's rename-detection didn't catch it).
//
// Nothing here touches files on disk. Give it an open connection name; all
// calls run on the caller's thread.
class CatalogueMaintenance
{
public:
    explicit CatalogueMaintenance(QString connectionName);

    // Removes the given captures from the catalogue. Their renditions and any
    // match rows go too (ON DELETE CASCADE); a project's chosen representative
    // is cleared where it pointed at one of them. Returns the number of capture
    // rows actually removed, or 0 on error (see error()).
    int forgetCaptures(const QList<int> &captureIds);

    // Number of captures catalogued under the given watched-root folder path
    // (that folder itself plus every descendant folder). Used to tell the
    // user what a purge would remove before they commit to it. `rootPath`
    // must match a `folder.path` exactly (e.g. a value from
    // Settings::watchedRoots(), already QDir::cleanPath()-clean). Returns 0
    // if the path isn't catalogued, or on error (see error()).
    int captureCountUnderFolder(const QString &rootPath) const;

    // Deletes the catalogued folder at `rootPath` -- and, via ON DELETE
    // CASCADE, every descendant folder, their captures, and those captures'
    // renditions and matches. Matches `folder.path` exactly (no LIKE-prefix
    // matching). Returns the number of captures removed (0 if the path
    // wasn't catalogued -- not an error), or -1 on a real database error
    // (see error()).
    int purgeFolder(const QString &rootPath);

    // A catalogued capture with no backing file left on disk.
    struct MissingCapture
    {
        int captureId = 0;
        QString baseName;
        QString folderPath;
        QStringList missingPaths;   // the rendition file paths that are gone
        struct File
        {
            int renditionId = 0;
            QString path;
            QString contentHash;   // SHA-256 of the file when catalogued; may be empty
            qint64 size = 0;       // 0 when unknown
        };
        QList<File> missingFiles;   // the same files, with what finds them again
    };

    // Every capture for which no backing file is present on disk any more,
    // ordered by folder then name. Each carries enough to show the user exactly
    // what would be removed. Files in `elsewhere` (e.g. photos kept online
    // only, by photo sync) count as present.
    QList<MissingCapture> capturesWithMissingFiles(const QSet<QString> &elsewhere = {}) const;

    // The same check for a few photos, in two halves, so the slow one (asking
    // the drive) can run on another thread: what the catalogue has for them...
    struct CaptureFiles
    {
        qint64 captureId = 0;
        QString folderPath;
        QStringList paths;
    };
    QList<CaptureFiles> filesOf(const QList<qint64> &captureIds) const;
    // ...and which of those aren't there. `unavailable`: gone only because
    // their library folder (one of `roots`) or their drive isn't there now.
    // Touches no database.
    struct FileCheck
    {
        QSet<qint64> gone;          // every photo with no file, the unavailable among them
        QSet<qint64> unavailable;
    };
    static FileCheck checkFiles(const QList<CaptureFiles> &captures, const QStringList &roots,
                                const QSet<QString> &elsewhere = {});

    // Recomputes latitude/longitude for every capture with a RAW rendition,
    // using raw::extractGps() (LibRaw's own metadata parser) instead of
    // whatever was stored by the embedded-JPEG-EXIF path, which could
    // corrupt the hemisphere sign for some files. Also clears a (0, 0) "Null
    // Island" value a prior, buggier version of this same backfill could have
    // written for a RAW file with no real GPS fix. Idempotent and safe to run
    // repeatedly; captures with no RAW rendition, or whose RAW file genuinely
    // has no usable GPS, are left untouched (beyond that (0, 0) cleanup).
    // Returns the number of captures changed, or 0 on error (see error()).
    int backfillRawGeolocation();

    QString error() const { return m_error; }

private:
    QString m_connectionName;
    mutable QString m_error;
};

} // namespace pl::scan
