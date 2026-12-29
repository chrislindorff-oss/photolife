#include "scan/MissingPhotoFinder.h"

#include "scan/CatalogueWriter.h"
#include "scan/FileScanner.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>

namespace pl::scan {

namespace {

QString sha256(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&f))
        return {};
    return QString::fromLatin1(hash.result().toHex());
}

bool isPhoto(const QString &fileName)
{
    const QString ext = QFileInfo(fileName).suffix().toLower();
    return FileScanner::imageExtensions().contains(ext) || FileScanner::rawExtensions().contains(ext);
}

} // namespace

MissingPhotoFinder::SearchResult MissingPhotoFinder::search(const QList<CatalogueMaintenance::MissingCapture> &missing,
                                                            const QString &folder, const std::atomic_bool *cancel,
                                                            const ProgressFn &progress)
{
    SearchResult result;
    // What's wanted, by size: the rendition ids, their hashes and names.
    struct Wanted
    {
        int renditionId;
        QString hash;
        QString fileName;
    };
    QHash<qint64, QList<Wanted>> bySize;
    for (const auto &capture : missing)
        for (const auto &file : capture.missingFiles)
            if (file.size > 0)
                bySize[file.size].append({file.renditionId, file.contentHash, QFileInfo(file.path).fileName()});
    if (bySize.isEmpty() || folder.isEmpty())
        return result;

    const auto stopped = [cancel] { return cancel && cancel->load(); };
    QStringList pending{QDir::cleanPath(folder)};
    QSet<QString> visited;
    while (!pending.isEmpty()) {
        if (stopped()) {
            result.cancelled = true;
            break;
        }
        const QString dirPath = pending.takeLast();
        const QString canonical = QFileInfo(dirPath).canonicalFilePath();
        if (canonical.isEmpty() || visited.contains(canonical))
            continue;   // gone, or a link back to somewhere seen
        visited.insert(canonical);
        ++result.folders;
        const QFileInfoList entries =
            QDir(dirPath).entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo &entry : entries) {
            if (entry.isDir()) {
                if (!FileScanner::isIgnoredDir(entry.fileName()) && !entry.fileName().startsWith(QLatin1Char('.')))
                    pending.append(entry.filePath());
                continue;
            }
            if (FileScanner::isIgnoredFile(entry.fileName()) || !isPhoto(entry.fileName()))
                continue;
            const auto it = bySize.find(entry.size());
            if (it == bySize.end() || it->isEmpty())
                continue;
            if (stopped()) {
                result.cancelled = true;
                break;
            }
            // The same content; or, where no hash was kept, the same name and size.
            ++result.filesChecked;
            QString hash;
            for (int i = 0; i < it->size(); ++i) {
                const Wanted &w = it->at(i);
                bool same = false;
                if (!w.hash.isEmpty()) {
                    if (hash.isEmpty())
                        hash = sha256(entry.filePath());
                    same = !hash.isEmpty() && hash == w.hash;
                } else {
                    same = w.fileName.compare(entry.fileName(), Qt::CaseInsensitive) == 0;
                }
                if (same) {
                    result.found.insert(w.renditionId, {entry.filePath(), entry.size(),
                                                        entry.lastModified().toSecsSinceEpoch()});
                    it->removeAt(i);   // each file is found once
                    break;
                }
            }
        }
        if (progress)
            progress(result.folders, result.filesChecked, int(result.found.size()));
    }
    return result;
}

MissingPhotoFinder::RelinkResult MissingPhotoFinder::relink(const QString &connectionName,
                                                            const QList<CatalogueMaintenance::MissingCapture> &missing,
                                                            const QHash<int, Found> &found, const QStringList &roots)
{
    RelinkResult out;
    QSqlDatabase db = QSqlDatabase::database(connectionName, false);
    if (!db.transaction()) {
        out.error = db.lastError().text();
        return out;
    }
    const auto fail = [&](const QSqlQuery &q) {
        out.error = q.lastError().text();
        db.rollback();
        RelinkResult failed;
        failed.error = out.error;
        for (const auto &c : missing)
            failed.stillMissing << c.captureId;
        return failed;
    };
    CatalogueWriter writer(connectionName);
    const QString now = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);

    for (const auto &capture : missing) {
        // Its files that were found, and aren't another photo's already.
        QList<QPair<CatalogueMaintenance::MissingCapture::File, Found>> files;
        for (const auto &file : capture.missingFiles) {
            const auto it = found.constFind(file.renditionId);
            if (it == found.constEnd())
                continue;
            QSqlQuery taken(db);
            taken.prepare(QStringLiteral("SELECT 1 FROM rendition WHERE path = ?"));
            taken.addBindValue(it->path);
            if (!taken.exec())
                return fail(taken);
            if (taken.next()) {
                ++out.alreadyCatalogued;
                continue;
            }
            files.append({file, *it});
        }
        if (files.isEmpty()) {
            out.stillMissing << capture.captureId;
            continue;
        }

        // Its folder and name: where its (first) file is now.
        const QFileInfo first(files.first().second.path);
        const int folderId = writer.ensureFolder(first.absolutePath(), roots);
        const QString baseName = first.completeBaseName();
        QSqlQuery clash(db);
        clash.prepare(QStringLiteral("SELECT 1 FROM capture WHERE folder_id = ? AND base_name = ? AND id <> ?"));
        clash.addBindValue(folderId);
        clash.addBindValue(baseName);
        clash.addBindValue(capture.captureId);
        if (!clash.exec())
            return fail(clash);
        if (folderId < 0 || clash.next()) {   // another photo there already has that name
            out.alreadyCatalogued += int(files.size());
            out.stillMissing << capture.captureId;
            continue;
        }

        QSet<int> moved;
        for (const auto &[file, now_] : std::as_const(files)) {
            QSqlQuery upd(db);
            upd.prepare(QStringLiteral("UPDATE rendition SET path = ?, file_size = ?, mtime = ? WHERE id = ?"));
            upd.addBindValue(now_.path);
            upd.addBindValue(now_.size);
            upd.addBindValue(now_.mtime);
            upd.addBindValue(file.renditionId);
            if (!upd.exec())
                return fail(upd);
            moved.insert(file.renditionId);
        }
        // Its other files are gone for good: not kept, so it isn't shown by one.
        for (const auto &file : capture.missingFiles) {
            if (moved.contains(file.renditionId))
                continue;
            QSqlQuery del(db);
            del.prepare(QStringLiteral("DELETE FROM rendition WHERE id = ?"));
            del.addBindValue(file.renditionId);
            if (!del.exec())
                return fail(del);
        }
        QSqlQuery cap(db);
        cap.prepare(QStringLiteral("UPDATE capture SET folder_id = ?, base_name = ?, last_seen = ? WHERE id = ?"));
        cap.addBindValue(folderId);
        cap.addBindValue(baseName);
        cap.addBindValue(now);
        cap.addBindValue(capture.captureId);
        if (!cap.exec())
            return fail(cap);
        ++out.photos;
        out.files += int(moved.size());
    }
    if (!db.commit()) {
        out.error = db.lastError().text();
        db.rollback();
        RelinkResult failed;
        failed.error = out.error;
        for (const auto &c : missing)
            failed.stillMissing << c.captureId;
        return failed;
    }
    return out;
}

QString MissingPhotoFinder::startFolder(const QList<CatalogueMaintenance::MissingCapture> &missing)
{
    // The longest folder every missing photo's folder starts with...
    QString common;
    bool firstOne = true;
    for (const auto &capture : missing) {
        const QString dir = QDir::cleanPath(capture.folderPath);
        if (firstOne) {
            common = dir;
            firstOne = false;
            continue;
        }
        while (!common.isEmpty() && dir != common && !dir.startsWith(common + QLatin1Char('/'))) {
            const QString up = QFileInfo(common).path();
            common = up == common ? QString() : up;
        }
    }
    // ...that still exists.
    while (!common.isEmpty() && !QFileInfo(common).isDir()) {
        const QString up = QFileInfo(common).path();
        common = up == common ? QString() : up;
    }
    if (common == QLatin1String("/") || common == QLatin1String("."))
        return {};
    return common;
}

} // namespace pl::scan
