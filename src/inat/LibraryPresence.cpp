#include "inat/LibraryPresence.h"

#include "geo/Distance.h"
#include "taxonomy/TaxonomyStore.h"

#include <QHash>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

#include <algorithm>
#include <cmath>

namespace pl::inat {

using taxonomy::TaxonomyStore;

LibraryPresence::LibraryPresence(QString connectionName)
    : m_connectionName(std::move(connectionName))
{
}

bool LibraryPresence::load()
{
    m_treeTaxa.clear();
    m_coveredTaxa.clear();
    m_unmatchedNames.clear();
    m_localRecords.clear();
    m_downloadedPhotoIds.clear();

    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return false;

    QSqlQuery q(db);
    q.setForwardOnly(true);
    if (!q.exec(QStringLiteral(
            "SELECT DISTINCT t.inat_id FROM project_taxon pt JOIN taxon t ON t.id = pt.taxon_id")))
        return false;
    while (q.next())
        m_treeTaxa.insert(q.value(0).toLongLong());

    QHash<qint64, qint64> parentOf;
    if (!q.exec(QStringLiteral("SELECT inat_id, parent_inat_id FROM taxon WHERE parent_inat_id IS NOT NULL")))
        return false;
    while (q.next())
        parentOf.insert(q.value(0).toLongLong(), q.value(1).toLongLong());

    // Each capture's top match, the same ranking CaptureListModel uses.
    if (!q.exec(QStringLiteral(
            "SELECT c.name_text, m.status, t.inat_id, c.captured_on, c.latitude, c.longitude, c.inat_photo_id "
            "FROM capture c "
            "LEFT JOIN capture_match m ON m.id = ("
            "  SELECT id FROM capture_match WHERE capture_id = c.id "
            "  ORDER BY (decided_by = 'user') DESC, confidence DESC LIMIT 1) "
            "LEFT JOIN taxon t ON t.id = m.taxon_id")))
        return false;
    while (q.next()) {
        // Independent of any match: a downloaded photo not matched yet counts.
        if (!q.value(6).isNull())
            m_downloadedPhotoIds.insert(q.value(6).toLongLong());

        const qint64 taxon = q.value(2).isNull() ? 0 : q.value(2).toLongLong();
        if (taxon > 0 && !q.value(3).isNull()) {
            LocalRecord r;
            r.date = QDate::fromString(q.value(3).toString().left(10), Qt::ISODate);
            if (!q.value(4).isNull() && !q.value(5).isNull()) {
                r.latitude = q.value(4).toDouble();
                r.longitude = q.value(5).toDouble();
            }
            if (r.date.isValid())
                m_localRecords[taxon].append(r);
        }

        const QString status = q.value(1).toString();
        if (taxon <= 0 || (status != QLatin1String("auto") && status != QLatin1String("confirmed"))) {
            const QString folded = TaxonomyStore::foldName(q.value(0).toString());
            if (!folded.isEmpty())
                m_unmatchedNames.insert(folded);
            continue;
        }
        // The matched taxon and every ancestor of it (stopping at one already
        // covered -- its ancestors are then covered too).
        for (qint64 id = q.value(2).toLongLong(); id > 0 && !m_coveredTaxa.contains(id);
             id = parentOf.value(id, 0))
            m_coveredTaxa.insert(id);
    }
    return !q.lastError().isValid();
}

bool LibraryPresence::inAnyTree(qint64 taxonInatId) const
{
    return m_treeTaxa.contains(taxonInatId);
}

bool LibraryPresence::inLibrary(qint64 taxonInatId, const QString &name,
                                const QString &commonName) const
{
    if (taxonInatId > 0 && m_coveredTaxa.contains(taxonInatId))
        return true;
    for (const QString &n : {name, commonName}) {
        const QString folded = TaxonomyStore::foldName(n);
        if (!folded.isEmpty() && m_unmatchedNames.contains(folded))
            return true;
    }
    return false;
}

bool LibraryPresence::looksLikeDuplicate(const taxonomy::Observation &obs) const
{
    if (obs.taxonInatId <= 0 || obs.observedOn.isEmpty())
        return false;
    const auto records = m_localRecords.constFind(obs.taxonInatId);
    if (records == m_localRecords.constEnd())
        return false;
    const QDate obsDate = QDate::fromString(obs.observedOn.left(10), Qt::ISODate);
    if (!obsDate.isValid())
        return false;

    for (const LocalRecord &r : *records) {
        if (std::abs(r.date.daysTo(obsDate)) > 1)
            continue;
        if (obs.latitude && obs.longitude && r.latitude && r.longitude
            && geo::haversineKm(*r.latitude, *r.longitude, *obs.latitude, *obs.longitude) > kDuplicateRadiusKm)
            continue;
        return true;
    }
    return false;
}

QSet<qint64> LibraryPresence::downloadedPhotoIds(const taxonomy::Observation &obs) const
{
    QSet<qint64> ids;
    for (const taxonomy::ObservationPhoto &photo : obs.photos) {
        if (m_downloadedPhotoIds.contains(photo.id))
            ids.insert(photo.id);
    }
    return ids;
}

bool LibraryPresence::annotate(const QString &connectionName, QList<Candidate> &candidates)
{
    LibraryPresence presence(connectionName);
    if (!presence.load())
        return false;
    QSet<qint64> downloadedTaxa;
    for (Candidate &c : candidates) {
        const taxonomy::Observation &o = c.observation;
        c.presenceChecked = true;
        c.likelyDuplicate = presence.looksLikeDuplicate(o);
        c.alreadyDownloadedPhotoIds = presence.downloadedPhotoIds(o);
        c.inAnyTree = presence.inAnyTree(o.taxonInatId);
        c.inLibrary = presence.inLibrary(o.taxonInatId, o.taxonName, o.taxonCommonName);
        if (!c.alreadyDownloadedPhotoIds.isEmpty() && o.taxonInatId > 0)
            downloadedTaxa.insert(o.taxonInatId);
    }
    // A photo downloaded but not matched yet is a photo of its species too.
    for (Candidate &c : candidates)
        c.inLibrary = c.inLibrary || downloadedTaxa.contains(c.observation.taxonInatId);
    return true;
}

PresenceSummary summarise(const QList<Candidate> &candidates)
{
    PresenceSummary s;
    for (const Candidate &c : candidates) {
        for (const taxonomy::ObservationPhoto &photo : c.observation.photos) {
            (c.alreadyDownloadedPhotoIds.contains(photo.id) ? s.inLibrary
             : c.likelyDuplicate                            ? s.maybeInLibrary
                                                            : s.notInLibrary)
                .insert(photo.id);
        }
        const qint64 taxon = c.observation.taxonInatId;
        if (taxon <= 0 || c.observation.photos.isEmpty())
            continue;
        s.taxa.insert(taxon);
        if (!c.inLibrary)
            s.newTaxa.insert(taxon);
        if (!c.inAnyTree)
            s.noTreeTaxa.insert(taxon);
    }
    return s;
}

PresenceChanges changesBetween(const PresenceSummary &before, const PresenceSummary &after)
{
    const auto added = [](const QSet<qint64> &was, const QSet<qint64> &is) {
        return int(std::count_if(is.begin(), is.end(), [&](qint64 id) { return !was.contains(id); }));
    };
    PresenceChanges c;
    c.nowInLibrary = added(before.inLibrary, after.inLibrary);
    c.nowMaybe = added(before.maybeInLibrary, after.maybeInLibrary);
    c.nowNotInLibrary = added(before.notInLibrary, after.notInLibrary);
    c.noLongerNew = added(after.newTaxa, before.newTaxa);
    c.newAgain = added(before.newTaxa, after.newTaxa);
    c.nowInTree = added(after.noTreeTaxa, before.noTreeTaxa);
    c.nowInNoTree = added(before.noTreeTaxa, after.noTreeTaxa);
    return c;
}

} // namespace pl::inat
