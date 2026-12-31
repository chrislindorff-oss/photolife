#include "inat/LibraryPresence.h"

#include "geo/Distance.h"
#include "inat/ObservationMatcher.h"
#include "scan/FilenameParser.h"
#include "taxonomy/TaxonomyStore.h"

#include <QCoreApplication>
#include <QHash>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QTimeZone>
#include <QVariant>

#include <algorithm>
#include <cmath>

namespace pl::inat {

using taxonomy::TaxonomyStore;

namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("pl::inat::LibraryPresence", text);
}

// "diuris pardina" of "diuris pardina alba"; empty with fewer than two words.
QString binomial(const QString &name)
{
    const QString two = name.section(QLatin1Char(' '), 0, 1, QString::SectionSkipEmpty);
    return two.contains(QLatin1Char(' ')) ? two : QString();
}

bool isBelowSpecies(const taxonomy::Observation &obs)
{
    return obs.taxonRank == QLatin1String("subspecies") || obs.taxonRank == QLatin1String("variety")
           || obs.taxonRank == QLatin1String("form") || obs.taxonRank == QLatin1String("infrahybrid");
}

QVariant orNull(const std::optional<qint64> &id)
{
    return id ? QVariant(*id) : QVariant(QMetaType::fromType<qlonglong>());
}

} // namespace

LibraryPresence::LibraryPresence(QString connectionName)
    : m_connectionName(std::move(connectionName))
{
}

bool LibraryPresence::load()
{
    m_treeTaxa.clear();
    m_coveredTaxa.clear();
    m_unmatchedNames.clear();
    m_matchedSpecies.clear();
    m_parentOf.clear();
    m_rankOf.clear();
    m_places.clear();
    m_records.clear();
    m_byDay.clear();
    m_byObservation.clear();
    m_different.clear();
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

    if (!q.exec(QStringLiteral("SELECT inat_id, parent_inat_id, rank FROM taxon")))
        return false;
    while (q.next()) {
        if (!q.value(1).isNull())
            m_parentOf.insert(q.value(0).toLongLong(), q.value(1).toLongLong());
        m_rankOf.insert(q.value(0).toLongLong(), q.value(2).toString());
    }

    if (!q.exec(QStringLiteral("SELECT inat_photo_id, capture_id FROM inat_photo_different")))
        return false;
    while (q.next())
        m_different[q.value(0).toLongLong()].insert(q.value(1).toInt());

    // Each capture's top match, the same ranking CaptureListModel uses.
    if (!q.exec(QStringLiteral(
            "SELECT c.name_text, m.status, t.inat_id, c.captured_on, c.latitude, c.longitude, c.inat_photo_id, "
            "  c.id, c.base_name, c.inat_observation_id, t.name "
            "FROM capture c "
            "LEFT JOIN capture_match m ON m.id = ("
            "  SELECT id FROM capture_match WHERE capture_id = c.id "
            "  ORDER BY (decided_by = 'user') DESC, confidence DESC LIMIT 1) "
            "LEFT JOIN taxon t ON t.id = m.taxon_id")))
        return false;
    while (q.next()) {
        const QString status = q.value(1).toString();
        const qint64 taxon = q.value(2).isNull() ? 0 : q.value(2).toLongLong();
        // Negative: linked to a sighting, not a photo (ObservationUploader::link()).
        const qint64 photoId = q.value(6).toLongLong();
        if (photoId > 0)
            m_downloadedPhotoIds.insert(photoId);   // whether it's matched to a taxon or not
        else {
            // It could be some photo not known yet.
            Record r;
            const QString when = q.value(3).toString();
            r.date = QDate::fromString(when.left(10), Qt::ISODate);
            r.observationId = q.value(9).toLongLong();
            if (r.date.isValid() || r.observationId > 0) {
                r.captureId = q.value(7).toInt();
                if (const QTime t = QTime::fromString(when.mid(11, 8), Qt::ISODate); r.date.isValid() && t.isValid()) {
                    r.taken = QDateTime(r.date, t, QTimeZone::utc());
                    r.minute = r.taken.toSecsSinceEpoch() / 60;
                }
                if (!q.value(4).isNull() && !q.value(5).isNull()) {
                    r.latitude = q.value(4).toDouble();
                    r.longitude = q.value(5).toDouble();
                }
                if (taxon > 0 && status != QLatin1String("rejected")) {
                    r.taxonId = taxon;
                    r.name = q.value(10).toString();
                }
                else if (const QString text = q.value(0).toString(); !scan::isCameraFileName(text))
                    r.name = text;
                r.fileName = q.value(8).toString();
                const int at = int(m_records.size());
                if (r.observationId > 0)
                    m_byObservation[r.observationId].append(at);
                else
                    m_byDay[r.date].append(at);
                m_records.append(r);
            }
        }

        if (taxon <= 0 || (status != QLatin1String("auto") && status != QLatin1String("confirmed"))) {
            const QString folded = TaxonomyStore::foldName(q.value(0).toString());
            if (!folded.isEmpty())
                m_unmatchedNames.insert(folded);
            continue;
        }
        if (const qint64 species = placeOf(taxon).speciesId; species > 0)
            m_matchedSpecies.insert(species);
        // The matched taxon and every ancestor of it (stopping at one already
        // covered -- its ancestors are then covered too).
        for (qint64 id = taxon; id > 0 && !m_coveredTaxa.contains(id); id = m_parentOf.value(id, 0))
            m_coveredTaxa.insert(id);
    }
    return !q.lastError().isValid();
}

LibraryPresence::Place LibraryPresence::placeOf(qint64 taxonId) const
{
    if (const auto it = m_places.constFind(taxonId); it != m_places.constEnd())
        return *it;
    static const QSet<QString> below = {QStringLiteral("subspecies"), QStringLiteral("variety"), QStringLiteral("form"),
                                        QStringLiteral("infrahybrid")};
    static const QSet<QString> species = {QStringLiteral("species"), QStringLiteral("hybrid")};
    static const QSet<QString> group = {QStringLiteral("complex"), QStringLiteral("subsection"),
                                        QStringLiteral("section"), QStringLiteral("subgenus")};
    static const QSet<QString> genus = {QStringLiteral("genus"), QStringLiteral("genushybrid")};
    Place place;
    QSet<qint64> chain;
    bool fromBelow = false;   // came up from a subspecies: what's next is its species, known here or not
    for (qint64 id = taxonId; id > 0 && !chain.contains(id); id = m_parentOf.value(id, 0)) {
        const QString rank = m_rankOf.value(id);
        const bool isGenus = genus.contains(rank);
        if (species.contains(rank) || (rank.isEmpty() && fromBelow && place.speciesId == 0))
            place.speciesId = id;
        else if (!isGenus && !below.contains(rank) && !group.contains(rank))
            break;   // above genus
        fromBelow = below.contains(rank);
        chain.insert(id);
        if (isGenus)
            break;
    }
    place.toGenus = chain;
    m_places.insert(taxonId, place);
    return place;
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

bool LibraryPresence::hasSpecies(const taxonomy::Observation &obs) const
{
    if (inLibrary(obs.taxonInatId, obs.taxonName, obs.taxonCommonName))
        return true;
    if (!isBelowSpecies(obs))
        return false;
    for (qint64 id : obs.taxonAncestorIds)
        if (m_matchedSpecies.contains(id))
            return true;
    return m_unmatchedNames.contains(TaxonomyStore::foldName(binomial(obs.taxonName)));
}

LibraryPresence::Relation LibraryPresence::relationTo(const Record &record, const taxonomy::Observation &obs,
                                                      const QSet<qint64> &obsAncestors, const QString &obsName,
                                                      const QString &obsCommonName) const
{
    if (record.taxonId > 0) {
        if (record.taxonId == obs.taxonInatId)
            return Relation::Same;
        const Place place = placeOf(record.taxonId);
        const bool related = (place.speciesId > 0 && obsAncestors.contains(place.speciesId))
                             || place.toGenus.contains(obs.taxonInatId)
                             || (!place.toGenus.isEmpty() && obsAncestors.contains(record.taxonId));
        return related ? Relation::Related : Relation::None;
    }
    if (record.name.isEmpty() || obsName.isEmpty())
        return Relation::None;
    if (!record.listName)
        record.listName = TaxonomyStore::foldListName(record.name);
    if (*record.listName == obsName || (!obsCommonName.isEmpty() && *record.listName == obsCommonName))
        return Relation::Same;
    // Two words or more on both sides, the first two the same: one species.
    const QString mine = binomial(*record.listName);
    return !mine.isEmpty() && mine == binomial(obsName) ? Relation::Related : Relation::None;
}

QList<LibraryMatch> LibraryPresence::matchesFor(const taxonomy::Observation &obs, qint64 photoId, int most) const
{
    if (m_downloadedPhotoIds.contains(photoId))
        return {};
    struct Hit
    {
        int record;
        LibraryMatch::Kind kind;
        Relation relation;
        ObservationMatcher::TimeGap gap;
        double km;
    };
    QList<Hit> hits;
    const QSet<int> different = m_different.value(photoId);
    const QSet<qint64> ancestors(obs.taxonAncestorIds.cbegin(), obs.taxonAncestorIds.cend());
    const QString name = TaxonomyStore::foldListName(obs.taxonName);
    const QString commonName = TaxonomyStore::foldListName(obs.taxonCommonName);
    const auto minuteOf = [](const QDateTime &t) { return t.isValid() ? t.toSecsSinceEpoch() / 60 : -2; };
    const qint64 observedMinute = minuteOf(obs.timeObserved);
    const qint64 enteredMinute = minuteOf(obs.timeEntered);
    QHash<qint64, Relation> known;   // by the record's taxon

    const auto consider = [&](int i, bool linked) {
        const Record &r = m_records.at(i);
        if (different.contains(r.captureId))
            return;
        Relation relation;
        if (r.taxonId > 0) {
            const auto it = known.constFind(r.taxonId);
            relation = it != known.constEnd() ? *it : *known.insert(r.taxonId, relationTo(r, obs, ancestors, name, commonName));
        }
        else
            relation = relationTo(r, obs, ancestors, name, commonName);
        // Without a species in common only the time can tell, and most
        // photos have another one.
        if (!linked && relation == Relation::None && r.minute != observedMinute && r.minute != enteredMinute)
            return;

        MatchPhoto photo;
        photo.taken = r.taken;
        photo.date = r.date;
        Hit hit{i, LibraryMatch::Linked, relation, ObservationMatcher::gapBetween(photo, obs), -1};
        if (r.latitude && r.longitude && obs.latitude && obs.longitude)
            hit.km = geo::haversineKm(*r.latitude, *r.longitude, *obs.latitude, *obs.longitude);
        if (!linked) {
            if (hit.gap.timed && hit.gap.sameMinute)
                hit.kind = LibraryMatch::SameMinute;
            else if (hit.gap.known
                     && (hit.gap.timed ? std::abs(hit.gap.seconds) <= kWindowSeconds : std::abs(hit.gap.days) <= 1)
                     && hit.km <= (obs.locationObscured ? kObscuredKm : kRadiusKm))
                hit.kind = LibraryMatch::SameSighting;
            else
                return;
        }
        hits.append(hit);
    };

    for (int i : m_byObservation.value(obs.id))
        consider(i, true);
    QSet<QDate> days;
    for (const QDate &d : {QDate::fromString(obs.observedOn.left(10), Qt::ISODate), obs.timeObserved.date(),
                           obs.timeEntered.date()})
        if (d.isValid())
            days << d.addDays(-1) << d << d.addDays(1);
    for (const QDate &d : std::as_const(days)) {
        const auto there = m_byDay.constFind(d);
        if (there == m_byDay.constEnd())
            continue;
        for (int i : *there)
            consider(i, false);
    }

    const auto better = [](const Hit &a, const Hit &b) {
        if (a.kind != b.kind)
            return a.kind < b.kind;
        if (a.gap.distance() != b.gap.distance())
            return a.gap.distance() < b.gap.distance();
        if (a.relation != b.relation)
            return a.relation > b.relation;
        if (a.km != b.km)
            return a.km >= 0 && (b.km < 0 || a.km < b.km);
        return a.record < b.record;
    };
    const auto wanted = hits.begin() + std::min<qsizetype>(most, hits.size());
    std::partial_sort(hits.begin(), wanted, hits.end(), better);

    QList<LibraryMatch> out;
    for (auto hit = hits.begin(); hit != wanted; ++hit) {
        const Record &r = m_records.at(hit->record);
        LibraryMatch m;
        m.captureId = r.captureId;
        m.kind = hit->kind;
        m.name = r.name;
        m.fileName = r.fileName;
        m.date = r.date;
        m.taken = r.taken;
        m.observed = hit->gap.observed;
        QStringList why;
        if (hit->kind == LibraryMatch::Linked)
            why << tr("linked to this observation");
        if (hit->gap.timed && !hit->gap.sameMinute)
            why << tr("%1 apart").arg(ObservationMatcher::durationText(hit->gap.seconds));
        else if (hit->gap.known)
            why << ObservationMatcher::gapText(hit->gap);
        if (r.name.isEmpty())
            why << tr("yours has no name yet");
        else if (hit->relation != Relation::Same)
            why << tr("yours is named %1").arg(r.name);
        if (hit->km >= 0)
            why << (hit->km < 1 ? tr("%1 m apart").arg(qRound(hit->km * 1000)) : tr("%1 km apart").arg(hit->km, 0, 'f', 1));
        m.reasons = why.join(QStringLiteral(", "));
        out << m;
    }
    return out;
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
        c.matches.clear();
        // The same for all its photos, but for what the user said of one.
        std::optional<QList<LibraryMatch>> shared;
        for (const taxonomy::ObservationPhoto &photo : o.photos) {
            if (presence.m_downloadedPhotoIds.contains(photo.id))
                continue;
            QList<LibraryMatch> found;
            if (presence.m_different.contains(photo.id))
                found = presence.matchesFor(o, photo.id);
            else {
                if (!shared)
                    shared = presence.matchesFor(o, photo.id);
                found = *shared;
            }
            if (!found.isEmpty())
                c.matches.insert(photo.id, found);
        }
        c.alreadyDownloadedPhotoIds = presence.downloadedPhotoIds(o);
        c.inAnyTree = presence.inAnyTree(o.taxonInatId);
        c.inLibrary = presence.hasSpecies(o);
        if (!c.alreadyDownloadedPhotoIds.isEmpty() && o.taxonInatId > 0)
            downloadedTaxa.insert(o.taxonInatId);
    }
    // A photo downloaded but not matched yet is a photo of its species too.
    for (Candidate &c : candidates)
        c.inLibrary = c.inLibrary || downloadedTaxa.contains(c.observation.taxonInatId);
    return true;
}

bool LibraryPresence::markSame(const QString &connectionName, qint64 observationId, qint64 photoId, int captureId,
                               LinkBefore *before)
{
    QSqlDatabase db = QSqlDatabase::database(connectionName, false);
    LinkBefore was;
    was.captureId = captureId;
    {
        QSqlQuery q(db);
        q.prepare(QStringLiteral("SELECT inat_observation_id, inat_photo_id FROM capture WHERE id = ?"));
        q.addBindValue(captureId);
        if (!q.exec() || !q.next())
            return false;
        if (!q.value(0).isNull())
            was.observationId = q.value(0).toLongLong();
        if (!q.value(1).isNull())
            was.photoId = q.value(1).toLongLong();
    }
    if (was.photoId.value_or(0) > 0)
        return false;   // another photo already
    if (!db.transaction())
        return false;
    QSqlQuery set(db);
    set.prepare(QStringLiteral("UPDATE capture SET inat_observation_id = ?, inat_photo_id = ? WHERE id = ?"));
    set.addBindValue(observationId);
    set.addBindValue(photoId);   // unique: refused when another capture has it
    set.addBindValue(captureId);
    // "Maybe" or "not on iNaturalist": answered now.
    QSqlQuery status(db);
    status.prepare(QStringLiteral("DELETE FROM capture_inat_status WHERE capture_id = ? AND status <> 'on_inat'"));
    status.addBindValue(captureId);
    if (!set.exec() || !status.exec() || !db.commit()) {
        db.rollback();
        return false;
    }
    if (before)
        *before = was;
    return true;
}

bool LibraryPresence::undoSame(const QString &connectionName, const LinkBefore &before)
{
    QSqlQuery q(QSqlDatabase::database(connectionName, false));
    q.prepare(QStringLiteral("UPDATE capture SET inat_observation_id = ?, inat_photo_id = ? WHERE id = ?"));
    q.addBindValue(orNull(before.observationId));
    q.addBindValue(orNull(before.photoId));
    q.addBindValue(before.captureId);
    return q.exec();
}

bool LibraryPresence::markDifferent(const QString &connectionName, qint64 photoId, const QList<int> &captureIds)
{
    QSqlQuery q(QSqlDatabase::database(connectionName, false));
    q.prepare(QStringLiteral("INSERT INTO inat_photo_different (inat_photo_id, capture_id) VALUES (?, ?) "
                             "ON CONFLICT DO NOTHING"));
    for (int id : captureIds) {
        q.addBindValue(photoId);
        q.addBindValue(id);
        if (!q.exec())
            return false;
    }
    return true;
}

bool LibraryPresence::undoDifferent(const QString &connectionName, qint64 photoId, const QList<int> &captureIds)
{
    QSqlQuery q(QSqlDatabase::database(connectionName, false));
    q.prepare(QStringLiteral("DELETE FROM inat_photo_different WHERE inat_photo_id = ? AND capture_id = ?"));
    for (int id : captureIds) {
        q.addBindValue(photoId);
        q.addBindValue(id);
        if (!q.exec())
            return false;
    }
    return true;
}

LibraryPresence::File LibraryPresence::fileOf(const QString &connectionName, int captureId)
{
    QSqlQuery q(QSqlDatabase::database(connectionName, false));
    q.prepare(QStringLiteral("SELECT path, content_hash FROM rendition WHERE capture_id = ? "
                             "ORDER BY (kind = 'raw'), id LIMIT 1"));
    q.addBindValue(captureId);
    if (!q.exec() || !q.next())
        return {};
    return {q.value(0).toString(), q.value(1).toString()};
}

PresenceSummary summarise(const QList<Candidate> &candidates)
{
    PresenceSummary s;
    for (const Candidate &c : candidates) {
        for (const taxonomy::ObservationPhoto &photo : c.observation.photos) {
            (c.alreadyDownloadedPhotoIds.contains(photo.id) ? s.inLibrary
             : c.maybeInLibrary(photo.id)                  ? s.maybeInLibrary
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
    for (qint64 id : after.notInLibrary) {
        c.nowNotInLibrary += before.inLibrary.contains(id) ? 1 : 0;
        c.noLongerMaybe += before.maybeInLibrary.contains(id) ? 1 : 0;
    }
    c.noLongerNew = added(after.newTaxa, before.newTaxa);
    c.newAgain = added(before.newTaxa, after.newTaxa);
    c.nowInTree = added(after.noTreeTaxa, before.noTreeTaxa);
    c.nowInNoTree = added(before.noTreeTaxa, after.noTreeTaxa);
    return c;
}

} // namespace pl::inat
