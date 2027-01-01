#pragma once

#include "inat/ExifWriter.h"

#include <QDateTime>
#include <QList>
#include <QMetaType>
#include <QObject>
#include <QHash>
#include <QString>

#include <functional>
#include <optional>

namespace pl::inat {

class InatPhotoDownloader;

// One selected photo to import, everything InatImportService needs to
// download it and write its EXIF.
struct ImportItem
{
    qint64 observationId = 0;
    qint64 photoId = 0;
    QString downloadUrl;
    QString observedOn;                 // "YYYY-MM-DD", from the observation
    std::optional<double> latitude;
    std::optional<double> longitude;
    QString taxonName;
    QString placeGuess;                 // iNat's own free-text place description, may be empty
    QDateTime observedAt;               // the clock time it was seen, held as UTC; invalid when only the day is known
    qint64 taxonInatId = 0;
    QString commonName;                 // may be empty
    QString speciesName;                // a subspecies' or variety's own species
    QString speciesCommonName;
    QString previewUrl;                 // small, for showing
    QString destPath;                   // where to save it (DownloadPlan)
};

// One photo actually written to disk, and the iNat ids it came from -- what
// stampProvenance() needs once the destination folder has been scanned.
struct SavedFile
{
    QString path;
    qint64 observationId = 0;
    qint64 photoId = 0;
};

// A photo that couldn't be downloaded, even after InatPhotoDownloader's
// retries, and why.
struct FailedDownload
{
    ImportItem item;
    QString error;
};

// Downloads a chosen set of iNat photos one at a time, each to its destPath
// (making its folder) -- or, if a file has turned up there since it was
// planned, to the next free name beside it: nothing is ever written over --
// writing EXIF into each via ExifWriter. A photo that still fails after the
// downloader's retries is skipped and recorded in failures(); the run only
// gives up (ok = false) after kMaxConsecutiveFailures in a row, which means
// the connection itself is down rather than one photo being unlucky.
//
// Does NOT add the folder to the library or stamp provenance on the
// resulting capture rows itself -- both
// need the caller's help: adding the folder to Settings::watchedRoots() and
// scanning it is MainWindow's job (the same tail addWatchedFolder() already
// uses), and provenance can only be stamped once that scan actually creates
// the capture rows, so call stampProvenance() with this run's `finished`
// payload only after that scan settles.
class InatImportService : public QObject
{
    Q_OBJECT

public:
    using ExifWriterFn = std::function<bool(const QString &path, const ExifFields &fields,
                                            QString *error)>;

    InatImportService(InatPhotoDownloader &downloader, QString authorName,
                      QObject *parent = nullptr);

    // Not defaulted to inat::writeExif() on purpose: that keeps this class
    // (and anything linking it, including its own unit tests) free of any
    // dependency on the real exiv2-backed writer unless a caller explicitly
    // wires one in -- production code (MainWindow) passes inat::writeExif
    // here; tests substitute a fake. Left unset, a downloaded photo is simply
    // saved without embedded metadata rather than crashing.
    void setExifWriter(ExifWriterFn writer) { m_exifWriter = std::move(writer); }

    static constexpr int kMaxConsecutiveFailures = 3;

    void start(const QList<ImportItem> &items);
    // The photos skipped by the last (or current) run.
    QList<FailedDownload> failures() const { return m_failures; }
    bool isRunning() const { return m_running; }

    // Stops after the photo currently downloading (an in-flight transfer
    // isn't aborted part-way). finished() then reports ok = false with
    // error "cancelled", and `saved` lists the photos that did complete.
    void cancel() { m_cancelled = true; }

    // The capture ids the scan created for `saved` (looked up by rendition
    // path), for matching just the downloaded photos.
    static QList<qint64> captureIdsFor(const QString &connectionName,
                                       const QList<SavedFile> &saved);

    // UPDATEs each newly-scanned capture (matched by its rendition's exact
    // file path) with the iNat observation/photo id it came from. Returns the
    // number of capture rows stamped.
    static int stampProvenance(const QString &connectionName, const QList<SavedFile> &saved);

    // The captures of `saved` that ended up without a species (their name
    // didn't say, or nothing matched it), by the taxon iNaturalist has for them.
    static QHash<qint64, QList<qint64>> withoutSpecies(const QString &connectionName, const QList<SavedFile> &saved,
                                                       const QList<ImportItem> &items);

signals:
    void progress(int done, int total);
    void finished(bool ok, const QString &error, QList<SavedFile> saved);

private:
    void importNext();
    void importTo(const ImportItem &item, const QString &destPath);

    InatPhotoDownloader &m_downloader;
    QString m_authorName;
    ExifWriterFn m_exifWriter;

    bool m_running = false;
    bool m_cancelled = false;
    QList<ImportItem> m_items;
    int m_index = 0;
    QList<SavedFile> m_saved;
    QList<FailedDownload> m_failures;
    int m_consecutiveFailures = 0;
};

} // namespace pl::inat

Q_DECLARE_METATYPE(pl::inat::SavedFile)
