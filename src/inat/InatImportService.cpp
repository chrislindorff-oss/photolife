#include "inat/InatImportService.h"

#include "inat/DownloadPlan.h"
#include "inat/InatPhotoDownloader.h"

#include <QFileInfo>
#include <QLoggingCategory>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QUrl>

namespace pl::inat {
InatImportService::InatImportService(InatPhotoDownloader &downloader, QString authorName,
                                     QObject *parent)
    : QObject(parent), m_downloader(downloader), m_authorName(std::move(authorName))
{
}

void InatImportService::start(const QList<ImportItem> &items)
{
    if (m_running)
        return;
    m_running = true;
    m_cancelled = false;
    m_items = items;
    m_index = 0;
    m_saved.clear();
    m_failures.clear();
    m_consecutiveFailures = 0;

    emit progress(0, m_items.size());
    importNext();
}

void InatImportService::importNext()
{
    if (m_cancelled) {
        m_running = false;
        emit finished(false, QStringLiteral("cancelled"), m_saved);
        return;
    }
    if (m_index >= m_items.size()) {
        m_running = false;
        emit finished(true, QString(), m_saved);
        return;
    }

    const ImportItem item = m_items.at(m_index);
    importTo(item, QFileInfo::exists(item.destPath) ? DownloadPlan::nextFree(item.destPath) : item.destPath);
}

void InatImportService::importTo(const ImportItem &item, const QString &destPath)
{
    m_downloader.download(
        QUrl(item.downloadUrl), destPath, [this, item, destPath](bool ok, const QString &error) {
            if (!ok && error == QLatin1String(InatPhotoDownloader::kFileExists)) {
                importTo(item, DownloadPlan::nextFree(destPath));   // it turned up meanwhile
                return;
            }
            if (!ok) {
                m_failures.append({item, error});
                ++m_index;
                if (++m_consecutiveFailures >= kMaxConsecutiveFailures) {
                    m_running = false;
                    emit finished(false, error, m_saved);
                    return;
                }
                emit progress(m_index, m_items.size());
                importNext();
                return;
            }
            m_consecutiveFailures = 0;

            ExifFields fields;
            fields.author = m_authorName;
            fields.dateTimeOriginal = item.observedAt.isValid()
                                          ? item.observedAt.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
                                          : item.observedOn;
            fields.latitude = item.latitude;
            fields.longitude = item.longitude;
            fields.taxonName = item.taxonName;
            QString exifError = m_exifWriter ? QString() : QStringLiteral("no EXIF writer configured");
            const bool exifOk = m_exifWriter && m_exifWriter(destPath, fields, &exifError);
            if (!exifOk) {
                // The downloaded photo is still worth having even if writing
                // its metadata failed -- don't discard the file over this.
                qWarning("Could not write EXIF for %s: %s", qPrintable(destPath),
                        qPrintable(exifError));
            }

            m_saved.append({destPath, item.observationId, item.photoId});
            ++m_index;
            emit progress(m_index, m_items.size());
            importNext();
        });
}

int InatImportService::stampProvenance(const QString &connectionName,
                                       const QList<SavedFile> &saved)
{
    int updated = 0;
    QSqlDatabase db = QSqlDatabase::database(connectionName, false);
    for (const SavedFile &s : saved) {
        QSqlQuery q(db);
        q.prepare(QStringLiteral(
            "UPDATE capture SET inat_observation_id = ?, inat_photo_id = ? "
            "WHERE id = (SELECT capture_id FROM rendition WHERE path = ? LIMIT 1)"));
        q.addBindValue(s.observationId);
        q.addBindValue(s.photoId);
        q.addBindValue(s.path);
        if (q.exec() && q.numRowsAffected() > 0)
            ++updated;
    }
    return updated;
}

QList<qint64> InatImportService::captureIdsFor(const QString &connectionName,
                                              const QList<SavedFile> &saved)
{
    QList<qint64> ids;
    QSqlQuery q(QSqlDatabase::database(connectionName, false));
    q.prepare(QStringLiteral("SELECT capture_id FROM rendition WHERE path = ? LIMIT 1"));
    for (const SavedFile &s : saved) {
        q.bindValue(0, s.path);
        if (q.exec() && q.next()) {
            const qint64 id = q.value(0).toLongLong();
            if (!ids.contains(id))
                ids.append(id);
        }
    }
    return ids;
}

QHash<qint64, QList<qint64>> InatImportService::withoutSpecies(const QString &connectionName,
                                                               const QList<SavedFile> &saved,
                                                               const QList<ImportItem> &items)
{
    QHash<qint64, qint64> taxonOf;   // by photo
    for (const ImportItem &i : items)
        if (i.taxonInatId > 0)
            taxonOf.insert(i.photoId, i.taxonInatId);
    QHash<qint64, QList<qint64>> out;
    QSqlQuery q(QSqlDatabase::database(connectionName, false));
    q.prepare(QStringLiteral(
        "SELECT r.capture_id FROM rendition r WHERE r.path = ? AND NOT EXISTS ("
        "  SELECT 1 FROM capture_match m WHERE m.capture_id = r.capture_id AND m.status IN ('auto', 'confirmed'))"));
    for (const SavedFile &s : saved) {
        const qint64 taxon = taxonOf.value(s.photoId);
        if (taxon <= 0)
            continue;
        q.bindValue(0, s.path);
        if (q.exec() && q.next())
            out[taxon].append(q.value(0).toLongLong());
    }
    return out;
}

} // namespace pl::inat
