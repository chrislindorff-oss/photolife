#pragma once

#include "scan/CatalogueMaintenance.h"

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include <atomic>
#include <functional>

namespace pl::scan {

// Finds photos whose files were moved or renamed outside PhotoLife, and points
// the catalogue at them again -- for the ones a Rescan can't, because their new
// place isn't inside a library folder (or the folder was renamed as well).
//
// search() looks through a folder for the same files: same size first, then the
// same content (the SHA-256 the scanner stored), so a renamed file is found too.
// It reads files only, never the database: run it on any thread. relink() then
// updates the catalogue on the caller's thread, keeping each photo's species,
// best shot, iNaturalist links and thumbnail (the rows are the same ones).
class MissingPhotoFinder
{
public:
    struct Found
    {
        QString path;
        qint64 size = 0;
        qint64 mtime = 0;   // seconds since the epoch, as the scanner keeps it
    };
    struct SearchResult
    {
        QHash<int, Found> found;   // rendition id -> where its file is now
        int folders = 0;           // folders looked through
        int filesChecked = 0;      // photo files whose content was compared
        bool cancelled = false;
    };
    // `progress(folders, filesChecked, found)` is called now and then, on the
    // searching thread. `cancel`, when set, stops the search; what was found
    // so far is kept.
    using ProgressFn = std::function<void(int folders, int filesChecked, int found)>;
    static SearchResult search(const QList<CatalogueMaintenance::MissingCapture> &missing, const QString &folder,
                               const std::atomic_bool *cancel = nullptr, const ProgressFn &progress = {});

    struct RelinkResult
    {
        int photos = 0;             // captures pointed at their files again
        int files = 0;              // renditions moved
        QList<int> stillMissing;    // captures with none of their files found (or not re-linkable)
        int alreadyCatalogued = 0;  // found files already in the catalogue as another photo
        QString error;              // set on a database error (nothing changed then)
    };
    // Points each capture with found files at them: the rendition paths, the
    // capture's folder (made if new, rooted in `roots`) and name, last seen.
    // A re-linked capture's files that weren't found are dropped from it.
    static RelinkResult relink(const QString &connectionName,
                               const QList<CatalogueMaintenance::MissingCapture> &missing,
                               const QHash<int, Found> &found, const QStringList &roots);

    // Where to start looking: the deepest folder that still exists above every
    // missing photo's folder (empty when there's none, e.g. other drives).
    static QString startFolder(const QList<CatalogueMaintenance::MissingCapture> &missing);
};

} // namespace pl::scan
