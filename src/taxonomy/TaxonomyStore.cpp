#include "taxonomy/TaxonomyStore.h"

#include "db/Database.h"
#include "net/INatParse.h"

#include <QRegularExpression>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

#include <algorithm>
#include <functional>

namespace pl::taxonomy {
namespace {

QVariant opt(const std::optional<qint64> &v)
{
    return v ? QVariant(qlonglong(*v)) : QVariant();
}
QVariant opt(const std::optional<int> &v)
{
    return v ? QVariant(*v) : QVariant();
}
QVariant opt(const std::optional<double> &v)
{
    return v ? QVariant(*v) : QVariant();
}

// Safe bind-parameter budget for one multi-row INSERT built by
// upsertTaxa()/addProjectTaxa() -- comfortably under SQLite's classic
// default SQLITE_LIMIT_VARIABLE_NUMBER of 999 (don't assume a given build
// links a newer SQLite that raises it). Rows-per-statement is this divided
// by the number of bind params per row, so a wide table (taxon: 10) chunks
// more aggressively than a narrow one (taxon_name/project_taxon: 4).
constexpr int kMaxBatchBindParams = 900;

// Local taxon.id of `taxonInatId` and every descendant beneath it, by the
// shared taxon cache's parent_inat_id chain (the "prune this group" fan-out).
// Includes the taxon itself. Empty on a query failure.
QList<qint64> subtreeLocalIds(QSqlDatabase &db, qint64 taxonInatId)
{
    QList<qint64> ids;
    QSqlQuery q(db);
    q.prepare(QStringLiteral(
        "WITH RECURSIVE sub(inat_id) AS ("
        "  SELECT ? "
        "  UNION ALL "
        "  SELECT t.inat_id FROM taxon t JOIN sub ON t.parent_inat_id = sub.inat_id"
        ") "
        "SELECT t.id FROM taxon t JOIN sub ON t.inat_id = sub.inat_id"));
    q.addBindValue(taxonInatId);
    if (!q.exec())
        return ids;
    while (q.next())
        ids.append(q.value(0).toLongLong());
    return ids;
}

} // namespace

std::optional<qint64> TaxonomyStore::parentWithin(std::optional<qint64> parent, const QString &ancestry,
                                                  const QSet<qint64> &present)
{
    if (!parent || present.contains(*parent))
        return parent;
    const QList<qint64> chain = pl::net::inat::ancestryIds(ancestry);
    for (auto it = chain.crbegin(); it != chain.crend(); ++it)
        if (present.contains(*it))
            return *it;
    return parent;   // nothing above it here: it stays a root, as before
}

bool TaxonomyStore::isLeafRank(const QString &rank)
{
    static const QStringList leaf = {
        QStringLiteral("species"),    QStringLiteral("subspecies"), QStringLiteral("variety"),
        QStringLiteral("form"),       QStringLiteral("hybrid"),     QStringLiteral("infrahybrid"),
        QStringLiteral("genushybrid"),
    };
    return leaf.contains(rank.toLower());
}

// Ranks that can appear as a direct child of a species: the infraspecific
// ranks proper, plus intraspecific hybrid formulas. Excludes "genushybrid",
// which hangs off a genus, not a species.
bool TaxonomyStore::isInfraspecificRank(const QString &rank)
{
    static const QStringList infra = {
        QStringLiteral("subspecies"), QStringLiteral("variety"),
        QStringLiteral("form"),       QStringLiteral("hybrid"), QStringLiteral("infrahybrid"),
    };
    return infra.contains(rank.toLower());
}

bool TaxonomyStore::isBelowSpeciesRank(const QString &rank)
{
    return isInfraspecificRank(rank) || rank.compare(QLatin1String("genushybrid"), Qt::CaseInsensitive) == 0;
}

TaxonomyStore::TaxonomyStore(QString connectionName)
    : m_connectionName(std::move(connectionName))
{
}

QString TaxonomyStore::foldName(const QString &name)
{
    const QString decomposed = name.normalized(QString::NormalizationForm_D);
    QString out;
    out.reserve(decomposed.size());
    for (const QChar ch : decomposed) {
        if (ch.category() == QChar::Mark_NonSpacing || ch.category() == QChar::Mark_SpacingCombining)
            continue;
        out.append(ch.toLower());
    }
    return out.simplified();
}

QString TaxonomyStore::foldSearchText(const QString &text)
{
    static const QRegularExpression hybridToken(QStringLiteral("(?<=^|\\s)[xX](?=\\s|$)"));
    QString normalized = text;
    normalized.replace(hybridToken, QString::fromUtf8("\xC3\x97"));   // U+00D7
    return foldName(normalized);
}

QString TaxonomyStore::foldListName(const QString &name)
{
    static const QRegularExpression connector(QStringLiteral(
        "(?<=\\s)(subsp|ssp|var|subvar|f|forma|nothosubsp|nothovar|nothof)\\.?(?=\\s)"));
    QString folded = foldSearchText(name);
    folded.replace(connector, QString());
    return folded.simplified();
}

bool TaxonomyStore::upsertPlace(const Place &place)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    QSqlQuery q(db);
    q.prepare(QStringLiteral(
        "INSERT INTO place (inat_id, name, display_name, admin_level, "
        "  bbox_swlat, bbox_swlng, bbox_nelat, bbox_nelng, ancestor_ids, geometry_geojson, "
        "  fetched_at) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, %1) "
        "ON CONFLICT(inat_id) DO UPDATE SET name = excluded.name, "
        "  display_name = excluded.display_name, admin_level = excluded.admin_level, "
        "  bbox_swlat = excluded.bbox_swlat, bbox_swlng = excluded.bbox_swlng, "
        "  bbox_nelat = excluded.bbox_nelat, bbox_nelng = excluded.bbox_nelng, "
        // A response without ancestry never erases one fetched earlier.
        "  ancestor_ids = COALESCE(excluded.ancestor_ids, place.ancestor_ids), "
        // Nor one without an outline (place searches don't include it).
        "  geometry_geojson = COALESCE(excluded.geometry_geojson, place.geometry_geojson), "
        "  fetched_at = excluded.fetched_at")
                    .arg(Database::nowIsoExpr(Database::backendFor(m_connectionName))));
    q.addBindValue(qlonglong(place.inatId));
    q.addBindValue(place.name);
    q.addBindValue(place.displayName.isEmpty() ? QVariant() : place.displayName);
    q.addBindValue(opt(place.adminLevel));
    q.addBindValue(opt(place.bboxSwLat));
    q.addBindValue(opt(place.bboxSwLng));
    q.addBindValue(opt(place.bboxNeLat));
    q.addBindValue(opt(place.bboxNeLng));
    QStringList ancestry;
    for (qint64 id : place.ancestorIds)
        ancestry << QString::number(id);
    q.addBindValue(ancestry.isEmpty() ? QVariant() : ancestry.join(QLatin1Char('/')));
    q.addBindValue(place.geometryGeoJson.isEmpty() ? QVariant() : place.geometryGeoJson);
    return q.exec();
}

bool TaxonomyStore::placeWithin(const Place &inner, const Place &outer)
{
    if (inner.inatId > 0 && inner.inatId == outer.inatId)
        return true;
    if (!inner.ancestorIds.isEmpty())
        return inner.ancestorIds.contains(outer.inatId);
    // No ancestry: fall back on the bounding boxes. Only approximate -- a
    // state's box takes in slivers of its neighbours -- hence second choice.
    if (!inner.bboxSwLat || !inner.bboxSwLng || !inner.bboxNeLat || !inner.bboxNeLng
        || !outer.bboxSwLat || !outer.bboxSwLng || !outer.bboxNeLat || !outer.bboxNeLng)
        return false;
    constexpr double eps = 1e-6;
    return *inner.bboxSwLat >= *outer.bboxSwLat - eps && *inner.bboxSwLng >= *outer.bboxSwLng - eps
           && *inner.bboxNeLat <= *outer.bboxNeLat + eps
           && *inner.bboxNeLng <= *outer.bboxNeLng + eps;
}

bool TaxonomyStore::markPlaceAncestryUnavailable(qint64 inatId)
{
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral(
        "UPDATE place SET ancestor_ids = '' WHERE inat_id = ? AND ancestor_ids IS NULL"));
    q.addBindValue(qlonglong(inatId));
    return q.exec();
}

bool TaxonomyStore::markPlaceGeometryUnavailable(qint64 inatId)
{
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral(
        "UPDATE place SET geometry_geojson = '' WHERE inat_id = ? AND geometry_geojson IS NULL"));
    q.addBindValue(qlonglong(inatId));
    return q.exec();
}

QList<qint64> TaxonomyStore::projectPlacesMissingGeometry() const
{
    QList<qint64> ids;
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    if (!q.exec(QStringLiteral(
            "SELECT DISTINCT x.place_inat_id FROM ("
            "  SELECT place_inat_id FROM project UNION SELECT place_inat_id FROM project_place) x "
            "JOIN place pl ON pl.inat_id = x.place_inat_id WHERE pl.geometry_geojson IS NULL")))
        return ids;
    while (q.next())
        ids.append(q.value(0).toLongLong());
    return ids;
}

QList<qint64> TaxonomyStore::projectPlacesMissingAncestry() const
{
    QList<qint64> ids;
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    if (!q.exec(QStringLiteral(
            "SELECT DISTINCT x.place_inat_id FROM ("
            "  SELECT place_inat_id FROM project UNION SELECT place_inat_id FROM project_place) x "
            "JOIN place pl ON pl.inat_id = x.place_inat_id WHERE pl.ancestor_ids IS NULL")))
        return ids;
    while (q.next())
        ids.append(q.value(0).toLongLong());
    return ids;
}

int TaxonomyStore::upsertTaxon(const Taxon &taxon)
{
    const QHash<qint64, int> result = upsertTaxa({taxon});
    const auto it = result.constFind(taxon.inatId);
    return it == result.constEnd() ? -1 : it.value();
}

QHash<qint64, int> TaxonomyStore::upsertTaxa(const QList<Taxon> &taxa)
{
    QHash<qint64, int> result;
    if (taxa.isEmpty())
        return result;

    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);

    // Dedupe by inat_id (last one wins) -- see the header comment: a
    // multi-row Postgres UPSERT can't target the same conflicting key twice
    // in one statement.
    QList<Taxon> deduped;
    QHash<qint64, int> indexByInatId;
    for (const Taxon &t : taxa) {
        const auto it = indexByInatId.constFind(t.inatId);
        if (it == indexByInatId.constEnd()) {
            indexByInatId.insert(t.inatId, int(deduped.size()));
            deduped.append(t);
        } else {
            deduped[it.value()] = t;
        }
    }

    const QString nowExpr = Database::nowIsoExpr(Database::backendFor(m_connectionName));
    constexpr int kParamsPerRow = 10;
    const int chunkSize = std::max(1, kMaxBatchBindParams / kParamsPerRow);

    for (int offset = 0; offset < deduped.size(); offset += chunkSize) {
        const QList<Taxon> chunk = deduped.mid(offset, chunkSize);
        const QStringList rowPlaceholders(chunk.size(),
                                          QStringLiteral("(?,?,?,?,?,?,?,?,?,?,%1)"));

        QSqlQuery up(db);
        up.prepare((QStringLiteral(
            "INSERT INTO taxon (inat_id, parent_inat_id, rank, rank_level, name, common_name, "
            "  ancestry, is_active, photo_url, photo_attribution, fetched_at) VALUES ")
                    + rowPlaceholders.join(QLatin1Char(','))
                    + QStringLiteral(
            " ON CONFLICT(inat_id) DO UPDATE SET parent_inat_id = excluded.parent_inat_id, "
            "  rank = excluded.rank, rank_level = excluded.rank_level, name = excluded.name, "
            "  common_name = excluded.common_name, ancestry = excluded.ancestry, "
            "  is_active = excluded.is_active, fetched_at = excluded.fetched_at, "
            // Keep an existing photo when this upsert carries none (most
            // callers don't request default_photo); a non-empty value wins.
            "  photo_url = COALESCE(excluded.photo_url, taxon.photo_url), "
            "  photo_attribution = COALESCE(excluded.photo_attribution, taxon.photo_attribution)"))
                       .arg(nowExpr));
        for (const Taxon &t : chunk) {
            up.addBindValue(qlonglong(t.inatId));
            up.addBindValue(opt(t.parentInatId));
            up.addBindValue(t.rank);
            up.addBindValue(opt(t.rankLevel));
            up.addBindValue(t.name);
            up.addBindValue(t.commonName.isEmpty() ? QVariant() : t.commonName);
            up.addBindValue(t.ancestry.isEmpty() ? QVariant() : t.ancestry);
            up.addBindValue(t.isActive ? 1 : 0);
            up.addBindValue(t.photoUrl.isEmpty() ? QVariant() : t.photoUrl);
            up.addBindValue(t.photoAttribution.isEmpty() ? QVariant() : t.photoAttribution);
        }
        if (!up.exec())
            return {};
    }

    // Resolve local ids for every upserted taxon in one round trip.
    {
        const QStringList placeholders(deduped.size(), QStringLiteral("?"));
        QSqlQuery idq(db);
        idq.prepare(QStringLiteral("SELECT id, inat_id FROM taxon WHERE inat_id IN (%1)")
                        .arg(placeholders.join(QLatin1Char(','))));
        for (const Taxon &t : deduped)
            idq.addBindValue(qlonglong(t.inatId));
        if (!idq.exec())
            return {};
        while (idq.next())
            result.insert(idq.value(1).toLongLong(), idq.value(0).toInt());
    }
    if (result.size() != deduped.size())
        return {};

    // Replace these taxa's name rows: one delete, then one multi-row insert
    // for all of them combined. A taxon that comes with all its names
    // (Taxon::allNames) has every row replaced; one with at most its
    // preferred common name only has its accepted name replaced, so it keeps
    // the synonyms and common names fetched or added before.
    QList<int> fullIds;
    QList<int> leanIds;
    for (const Taxon &t : deduped)
        (t.allNames ? fullIds : leanIds) << result.value(t.inatId);
    for (const auto &[ids, kindFilter] :
         {std::pair{fullIds, QStringLiteral(" AND kind IN ('accepted', 'synonym', 'vernacular')")},
          std::pair{leanIds, QStringLiteral(" AND kind = 'accepted'")}}) {
        if (ids.isEmpty())
            continue;
        const QStringList placeholders(ids.size(), QStringLiteral("?"));
        QSqlQuery del(db);
        del.prepare(QStringLiteral("DELETE FROM taxon_name WHERE taxon_id IN (%1)%2")
                        .arg(placeholders.join(QLatin1Char(',')), kindFilter));
        for (int id : ids)
            del.addBindValue(id);
        if (!del.exec())
            return {};
    }

    struct NameRow
    {
        int taxonLocalId;
        QString name;
        QString kind;
    };
    QList<NameRow> names;
    QSet<QString> seenNameKeys;   // dedupe (taxon_id, name, kind) -- see above
    for (const Taxon &t : deduped) {
        const int localId = result.value(t.inatId);
        auto addName = [&](const QString &name, const QString &kind) {
            const QString trimmed = name.trimmed();
            if (trimmed.isEmpty())
                return;
            const QString key = QString::number(localId) + QLatin1Char('\x1f') + kind
                + QLatin1Char('\x1f') + trimmed;
            if (seenNameKeys.contains(key))
                return;
            seenNameKeys.insert(key);
            names.append({localId, trimmed, kind});
        };
        addName(t.name, QStringLiteral("accepted"));
        for (const QString &syn : t.synonyms)
            addName(syn, QStringLiteral("synonym"));
        for (const QString &vern : t.vernacular)
            addName(vern, QStringLiteral("vernacular"));
    }

    constexpr int kNameParamsPerRow = 4;
    const int nameChunkSize = std::max(1, kMaxBatchBindParams / kNameParamsPerRow);
    for (int offset = 0; offset < names.size(); offset += nameChunkSize) {
        const QList<NameRow> chunk = names.mid(offset, nameChunkSize);
        const QStringList rowPlaceholders(chunk.size(), QStringLiteral("(?,?,?,?)"));

        QSqlQuery ins(db);
        ins.prepare(QStringLiteral(
            "INSERT INTO taxon_name (taxon_id, name, name_folded, kind) VALUES ")
                    + rowPlaceholders.join(QLatin1Char(','))
                    + QStringLiteral(" ON CONFLICT(taxon_id, name, kind) DO NOTHING"));
        for (const NameRow &n : chunk) {
            ins.addBindValue(n.taxonLocalId);
            ins.addBindValue(n.name);
            ins.addBindValue(foldName(n.name));
            ins.addBindValue(n.kind);
        }
        if (!ins.exec())
            return {};
    }

    return result;
}

bool TaxonomyStore::addStatus(qint64 taxonInatId, const StatusRecord &status)
{
    const auto local = taxonLocalId(taxonInatId);
    if (!local)
        return false;

    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral(
        "INSERT INTO taxon_status (taxon_id, place_inat_id, status, status_folded, source) "
        "VALUES (?, ?, ?, ?, ?) "
        "ON CONFLICT(taxon_id, place_inat_id, source) DO UPDATE SET "
        "  status = excluded.status, status_folded = excluded.status_folded"));
    q.addBindValue(qlonglong(*local));
    q.addBindValue(opt(status.placeInatId));
    q.addBindValue(status.status);
    q.addBindValue(foldName(status.status));
    q.addBindValue(status.source.isEmpty() ? QVariant() : status.source);
    return q.exec();
}

namespace {

// Shared body of addStatuses()/addOrigins(): chunked multi-row upserts into
// `table` keyed (taxon_id, place_inat_id, source). `columns` are the value
// columns between place_inat_id and source; `updates` the SET clause.
struct FactRow
{
    qint64 taxonId = 0;
    std::optional<qint64> placeInatId;
    QVariantList values;
    QVariant source;
};

bool upsertFacts(QSqlDatabase &db, const QString &table, const QStringList &columns,
                 const QString &updates, const QList<FactRow> &rows)
{
    // One statement can't upsert the same key twice (Postgres refuses);
    // the last record for a key wins, as it would one at a time.
    QList<FactRow> deduped;
    QHash<QString, qsizetype> indexOf;
    for (const FactRow &r : rows) {
        const QString key = QStringLiteral("%1/%2/%3")
                                .arg(r.taxonId)
                                .arg(r.placeInatId ? QString::number(*r.placeInatId) : QString())
                                .arg(r.source.toString());
        if (const auto it = indexOf.constFind(key); it != indexOf.constEnd()) {
            deduped[*it] = r;
        } else {
            indexOf.insert(key, deduped.size());
            deduped.append(r);
        }
    }

    const int perRow = int(columns.size()) + 3;
    const qsizetype chunkSize = std::max(1, kMaxBatchBindParams / perRow);
    const QString rowPlaceholder =
        QStringLiteral("(%1)").arg(QStringList(perRow, QStringLiteral("?")).join(QLatin1Char(',')));
    for (qsizetype offset = 0; offset < deduped.size(); offset += chunkSize) {
        const QList<FactRow> chunk = deduped.mid(offset, chunkSize);
        QSqlQuery q(db);
        q.prepare(QStringLiteral("INSERT INTO %1 (taxon_id, place_inat_id, %2, source) VALUES %3 "
                                 "ON CONFLICT(taxon_id, place_inat_id, source) DO UPDATE SET %4")
                      .arg(table, columns.join(QStringLiteral(", ")),
                           QStringList(chunk.size(), rowPlaceholder).join(QLatin1Char(',')),
                           updates));
        for (const FactRow &r : chunk) {
            q.addBindValue(qlonglong(r.taxonId));
            q.addBindValue(r.placeInatId ? QVariant(qlonglong(*r.placeInatId)) : QVariant());
            for (const QVariant &v : r.values)
                q.addBindValue(v);
            q.addBindValue(r.source);
        }
        if (!q.exec())
            return false;
    }
    return true;
}

} // namespace

bool TaxonomyStore::addStatuses(const QList<std::pair<qint64, StatusRecord>> &statuses)
{
    QList<qint64> ids;
    for (const auto &[inatId, s] : statuses)
        ids << inatId;
    const QHash<qint64, qint64> local = taxonLocalIds(ids);
    QList<FactRow> rows;
    for (const auto &[inatId, s] : statuses) {
        if (const auto it = local.constFind(inatId); it != local.constEnd())
            rows.append({*it, s.placeInatId, {s.status, foldName(s.status)},
                         s.source.isEmpty() ? QVariant() : QVariant(s.source)});
    }
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    return upsertFacts(db, QStringLiteral("taxon_status"),
                       {QStringLiteral("status"), QStringLiteral("status_folded")},
                       QStringLiteral("status = excluded.status, "
                                      "status_folded = excluded.status_folded"),
                       rows);
}

bool TaxonomyStore::addOrigins(const QList<std::pair<qint64, OriginRecord>> &origins)
{
    QList<qint64> ids;
    for (const auto &[inatId, o] : origins)
        ids << inatId;
    const QHash<qint64, qint64> local = taxonLocalIds(ids);
    QList<FactRow> rows;
    for (const auto &[inatId, o] : origins) {
        if (const auto it = local.constFind(inatId); it != local.constEnd())
            rows.append({*it, o.placeInatId, {o.origin}, QVariant(o.source)});
    }
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    return upsertFacts(db, QStringLiteral("taxon_origin"), {QStringLiteral("origin")},
                       QStringLiteral("origin = excluded.origin"), rows);
}

namespace {

// Shared body of replaceStatusesFromSource()/replaceOriginsFromSource().
// `columns` are the table's value columns after (taxon_id, place_inat_id)
// and before source; `values` gives their bind values for one row.
//
// Replaces by content, not wholesale: a row that's unchanged keeps its id
// and isn't touched; only rows that are gone are deleted, changed ones
// updated and new ones inserted. A source re-downloaded monthly (ALA, the
// APC) is otherwise rewritten in full under fresh ids each time -- which a
// shared catalogue would then see, and send, as thousands of changes.
int replaceFromSource(const QString &connectionName, const QString &table,
                      const QStringList &columns, const QString &source,
                      const QList<TaxonomyStore::SourcedFact> &rows,
                      const std::function<QVariantList(const TaxonomyStore::SourcedFact &)> &values)
{
    auto keyOf = [](qint64 taxonId, const QVariant &place) {
        return QStringLiteral("%1/%2").arg(taxonId).arg(place.isNull() ? QStringLiteral("-")
                                                                        : place.toString());
    };
    auto join = [](const QVariantList &v) {
        QStringList parts;
        for (const QVariant &x : v)
            parts << (x.isNull() ? QStringLiteral("\u0001") : x.toString());
        return parts.join(QChar(0x1F));
    };

    // What the source says now: (taxon, place) once -- the first row wins.
    QHash<QString, const TaxonomyStore::SourcedFact *> wanted;
    QStringList wantedOrder;
    for (const TaxonomyStore::SourcedFact &r : rows) {
        const QString key = keyOf(r.taxonId, r.placeInatId ? QVariant(qlonglong(*r.placeInatId))
                                                           : QVariant());
        if (!wanted.contains(key)) {
            wanted.insert(key, &r);
            wantedOrder << key;
        }
    }

    QSqlDatabase db = QSqlDatabase::database(connectionName, false);
    if (!db.transaction())
        return -1;
    auto fail = [&db]() {
        db.rollback();
        return -1;
    };

    // What's recorded now.
    QList<qint64> deletes;
    QList<std::pair<qint64, const TaxonomyStore::SourcedFact *>> updates;
    QSet<QString> kept;
    {
        QSqlQuery q(db);
        q.setForwardOnly(true);
        q.prepare(QStringLiteral("SELECT id, taxon_id, place_inat_id, %1 FROM %2 WHERE source = ?")
                      .arg(columns.join(QStringLiteral(", ")), table));
        q.addBindValue(source);
        if (!q.exec())
            return fail();
        while (q.next()) {
            const qint64 id = q.value(0).toLongLong();
            const QString key = keyOf(q.value(1).toLongLong(), q.value(2));
            const auto it = wanted.constFind(key);
            if (it == wanted.constEnd() || kept.contains(key)) {
                deletes << id;   // gone from the source (or a duplicate)
                continue;
            }
            kept.insert(key);
            QVariantList current;
            for (int c = 0; c < columns.size(); ++c)
                current << q.value(3 + c);
            if (join(current) != join(values(**it)))
                updates.append({id, *it});
        }
    }

    for (qsizetype i = 0; i < deletes.size(); i += kMaxBatchBindParams) {
        const QList<qint64> chunk = deletes.mid(i, kMaxBatchBindParams);
        QSqlQuery del(db);
        del.prepare(QStringLiteral("DELETE FROM %1 WHERE id IN (%2)")
                        .arg(table, QStringList(chunk.size(), QStringLiteral("?")).join(QLatin1Char(','))));
        for (qint64 id : chunk)
            del.addBindValue(qlonglong(id));
        if (!del.exec())
            return fail();
    }

    if (!updates.isEmpty()) {
        QStringList sets;
        for (const QString &c : columns)
            sets << QStringLiteral("%1 = ?").arg(c);
        QSqlQuery upd(db);
        upd.prepare(QStringLiteral("UPDATE %1 SET %2 WHERE id = ?").arg(table, sets.join(QStringLiteral(", "))));
        for (const auto &[id, fact] : std::as_const(updates)) {
            for (const QVariant &v : values(*fact))
                upd.addBindValue(v);
            upd.addBindValue(qlonglong(id));
            if (!upd.exec())
                return fail();
        }
    }

    QList<const TaxonomyStore::SourcedFact *> inserts;
    for (const QString &key : std::as_const(wantedOrder)) {
        if (!kept.contains(key))
            inserts << wanted.value(key);
    }
    const int perRow = int(columns.size()) + 3;
    const int rowsPerChunk = std::max(1, kMaxBatchBindParams / perRow);
    const QString rowPlaceholder =
        QStringLiteral("(%1)").arg(QStringList(perRow, QStringLiteral("?")).join(QLatin1Char(',')));
    for (qsizetype start = 0; start < inserts.size(); start += rowsPerChunk) {
        const auto chunk = inserts.mid(start, rowsPerChunk);
        QSqlQuery ins(db);
        ins.prepare(QStringLiteral("INSERT INTO %1 (taxon_id, place_inat_id, %2, source) VALUES %3")
                        .arg(table, columns.join(QStringLiteral(", ")),
                             QStringList(chunk.size(), rowPlaceholder).join(QLatin1Char(','))));
        for (const auto *r : chunk) {
            ins.addBindValue(qlonglong(r->taxonId));
            ins.addBindValue(r->placeInatId ? QVariant(qlonglong(*r->placeInatId)) : QVariant());
            for (const QVariant &v : values(*r))
                ins.addBindValue(v);
            ins.addBindValue(source);
        }
        if (!ins.exec())
            return fail();
    }
    if (!db.commit())
        return -1;
    return int(wanted.size());
}

} // namespace

int TaxonomyStore::replaceStatusesFromSource(const QString &source,
                                             const QList<SourcedFact> &rows)
{
    return replaceFromSource(m_connectionName, QStringLiteral("taxon_status"),
                             {QStringLiteral("status"), QStringLiteral("status_folded")}, source,
                             rows, [](const SourcedFact &r) {
                                 return QVariantList{r.value, foldName(r.value)};
                             });
}

int TaxonomyStore::replaceOriginsFromSource(const QString &source, const QList<SourcedFact> &rows)
{
    return replaceFromSource(m_connectionName, QStringLiteral("taxon_origin"),
                             {QStringLiteral("origin")}, source, rows,
                             [](const SourcedFact &r) { return QVariantList{r.value}; });
}

QHash<QString, qint64> TaxonomyStore::leafTaxaByFoldedName() const
{
    QHash<QString, qint64> index;
    QSet<QString> accepted;
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.setForwardOnly(true);
    if (!q.exec(QStringLiteral(
            "SELECT tn.name_folded, t.id, t.rank, tn.kind FROM taxon_name tn "
            "JOIN taxon t ON t.id = tn.taxon_id")))
        return index;
    while (q.next()) {
        if (!isLeafRank(q.value(2).toString()))
            continue;
        const QString name = q.value(0).toString();
        const bool isAccepted = q.value(3).toString() == QLatin1String("accepted");
        if (accepted.contains(name))
            continue;   // an accepted name already claimed this spelling
        if (isAccepted || !index.contains(name)) {
            index.insert(name, q.value(1).toLongLong());
            if (isAccepted)
                accepted.insert(name);
        }
    }
    return index;
}

bool TaxonomyStore::addOrigin(qint64 taxonInatId, const OriginRecord &origin)
{
    const auto local = taxonLocalId(taxonInatId);
    if (!local)
        return false;

    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral(
        "INSERT INTO taxon_origin (taxon_id, place_inat_id, origin, source) VALUES (?, ?, ?, ?) "
        "ON CONFLICT(taxon_id, place_inat_id, source) DO UPDATE SET origin = excluded.origin"));
    q.addBindValue(qlonglong(*local));
    q.addBindValue(opt(origin.placeInatId));
    q.addBindValue(origin.origin);
    q.addBindValue(origin.source);
    return q.exec();
}

int TaxonomyStore::addIntroduced(qint64 placeInatId, const QString &source,
                                 const QList<qint64> &introducedInatIds)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.transaction())
        return -1;
    int written = 0;
    QSqlQuery ins(db);
    ins.prepare(QStringLiteral(
        "INSERT INTO taxon_origin (taxon_id, place_inat_id, origin, source) "
        "SELECT id, ?, 'introduced', ? FROM taxon WHERE inat_id = ? "
        "ON CONFLICT(taxon_id, place_inat_id, source) DO UPDATE SET origin = excluded.origin"));
    for (qint64 id : introducedInatIds) {
        ins.bindValue(0, qlonglong(placeInatId));
        ins.bindValue(1, source);
        ins.bindValue(2, qlonglong(id));
        if (!ins.exec()) {
            db.rollback();
            return -1;
        }
        written += ins.numRowsAffected() > 0 ? 1 : 0;
    }
    if (!db.commit())
        return -1;
    return written;
}

QList<int> TaxonomyStore::projectsMissingOrigins() const
{
    QList<int> ids;
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    if (!q.exec(QStringLiteral(
            "SELECT id FROM project WHERE origins_fetched_at IS NULL "
            "AND place_inat_id IS NOT NULL AND root_taxon_inat_id IS NOT NULL ORDER BY id")))
        return ids;
    while (q.next())
        ids.append(q.value(0).toInt());
    return ids;
}

bool TaxonomyStore::setProjectOriginsFetchedNow(int projectId)
{
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral("UPDATE project SET origins_fetched_at = %1 WHERE id = ?")
                  .arg(Database::nowIsoExpr(Database::backendFor(m_connectionName))));
    q.addBindValue(projectId);
    return q.exec();
}

bool TaxonomyStore::addName(qint64 taxonInatId, const QString &name, const QString &kind)
{
    const auto local = taxonLocalId(taxonInatId);
    if (!local || name.trimmed().isEmpty())
        return false;

    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral(
        "INSERT INTO taxon_name (taxon_id, name, name_folded, kind) VALUES (?, ?, ?, ?) "
        "ON CONFLICT(taxon_id, name, kind) DO NOTHING"));
    q.addBindValue(qlonglong(*local));
    q.addBindValue(name.trimmed());
    q.addBindValue(foldName(name));
    q.addBindValue(kind);
    return q.exec();
}

std::optional<qint64> TaxonomyStore::taxonInatIdByFoldedName(const QString &folded) const
{
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral(
        "SELECT t.inat_id FROM taxon_name tn JOIN taxon t ON t.id = tn.taxon_id "
        "WHERE tn.name_folded = ? ORDER BY (tn.kind = 'accepted') DESC LIMIT 1"));
    q.addBindValue(folded);
    if (!q.exec() || !q.next())
        return std::nullopt;
    return q.value(0).toLongLong();
}

QStringList TaxonomyStore::projectGenera(int projectId) const
{
    QStringList genera;
    // The genus is the text before the first space (or the whole name, for
    // an unspaced higher-rank name). instr()/substr() is SQLite-only;
    // split_part() is the Postgres equivalent with the same "no space ->
    // whole string" behaviour.
    const QString genusExpr = Database::backendFor(m_connectionName) == CatalogueDescriptor::Backend::Postgres
        ? QStringLiteral("lower(split_part(t.name, ' ', 1))")
        : QStringLiteral(
              "lower(substr(t.name, 1, "
              "  CASE WHEN instr(t.name, ' ') > 0 THEN instr(t.name, ' ') - 1 ELSE length(t.name) END))");
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral(
        "SELECT DISTINCT %1 "
        "FROM project_taxon pt JOIN taxon t ON t.id = pt.taxon_id WHERE pt.project_id = ?")
                  .arg(genusExpr));
    q.addBindValue(projectId);
    if (q.exec()) {
        while (q.next())
            genera << q.value(0).toString();
    }
    return genera;
}

int TaxonomyStore::ensureProject(const QString &name, std::optional<qint64> rootTaxonInatId,
                                 std::optional<qint64> placeInatId, const QString &source)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);

    QSqlQuery ins(db);
    ins.prepare(QStringLiteral(
        "INSERT INTO project (name, root_taxon_inat_id, place_inat_id, source) "
        "VALUES (?, ?, ?, ?) "
        "ON CONFLICT(name) DO UPDATE SET root_taxon_inat_id = excluded.root_taxon_inat_id, "
        "  place_inat_id = excluded.place_inat_id, source = excluded.source"));
    ins.addBindValue(name);
    ins.addBindValue(opt(rootTaxonInatId));
    ins.addBindValue(opt(placeInatId));
    ins.addBindValue(source.isEmpty() ? QStringLiteral("inat") : source);
    if (!ins.exec())
        return -1;

    const auto id = projectIdByName(name);
    return id ? *id : -1;
}

bool TaxonomyStore::setProjectRefreshedNow(int projectId)
{
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral("UPDATE project SET refreshed_at = %1 WHERE id = ?")
                  .arg(Database::nowIsoExpr(Database::backendFor(m_connectionName))));
    q.addBindValue(projectId);
    return q.exec();
}

bool TaxonomyStore::deleteProject(int projectId)
{
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral("DELETE FROM project WHERE id = ?"));
    q.addBindValue(projectId);
    return q.exec();
}

int TaxonomyStore::projectPruneCount(int projectId, qint64 taxonInatId) const
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    const QList<qint64> ids = subtreeLocalIds(db, taxonInatId);
    if (ids.isEmpty())
        return 0;

    QStringList marks;
    marks.reserve(ids.size());
    for (int i = 0; i < ids.size(); ++i)
        marks << QStringLiteral("?");

    QSqlQuery q(db);
    q.prepare(QStringLiteral(
                  "SELECT COUNT(*) FROM project_taxon WHERE project_id = ? AND taxon_id IN (%1)")
                  .arg(marks.join(QLatin1Char(','))));
    q.addBindValue(projectId);
    for (qint64 id : ids)
        q.addBindValue(id);
    if (!q.exec() || !q.next())
        return 0;
    return q.value(0).toInt();
}

int TaxonomyStore::pruneTaxonFromProject(int projectId, qint64 taxonInatId)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    const QList<qint64> ids = subtreeLocalIds(db, taxonInatId);
    if (ids.isEmpty())
        return 0;

    if (!db.transaction())
        return -1;

    QStringList marks;
    marks.reserve(ids.size());
    for (int i = 0; i < ids.size(); ++i)
        marks << QStringLiteral("?");

    QSqlQuery del(db);
    del.prepare(QStringLiteral(
                    "DELETE FROM project_taxon WHERE project_id = ? AND taxon_id IN (%1)")
                    .arg(marks.join(QLatin1Char(','))));
    del.addBindValue(projectId);
    for (qint64 id : ids)
        del.addBindValue(id);
    if (!del.exec()) {
        db.rollback();
        return -1;
    }
    const int removed = del.numRowsAffected();

    for (qint64 id : ids) {
        QSqlQuery ins(db);
        ins.prepare(QStringLiteral(
            "INSERT INTO project_excluded_taxon (project_id, taxon_id) VALUES (?, ?) "
            "ON CONFLICT (project_id, taxon_id) DO NOTHING"));
        ins.addBindValue(projectId);
        ins.addBindValue(id);
        if (!ins.exec()) {
            db.rollback();
            return -1;
        }
    }

    if (!db.commit())
        return -1;
    return removed;
}

bool TaxonomyStore::projectIsPruned(int projectId) const
{
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral(
        "SELECT 1 FROM project_excluded_taxon WHERE project_id = ? LIMIT 1"));
    q.addBindValue(projectId);
    return q.exec() && q.next();
}

QList<qint64> TaxonomyStore::projectExcludedTaxonIds(int projectId) const
{
    QList<qint64> ids;
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral(
        "SELECT t.inat_id FROM project_excluded_taxon pe "
        "JOIN taxon t ON t.id = pe.taxon_id WHERE pe.project_id = ?"));
    q.addBindValue(projectId);
    if (!q.exec())
        return ids;
    while (q.next())
        ids.append(q.value(0).toLongLong());
    return ids;
}

int TaxonomyStore::addProjectExclusions(int projectId, const QList<qint64> &taxonInatIds)
{
    const QHash<qint64, qint64> local = taxonLocalIds(taxonInatIds);
    const QList<qint64> ids = local.values();
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    constexpr int kParamsPerRow = 2;
    const qsizetype chunkSize = std::max(1, kMaxBatchBindParams / kParamsPerRow);
    for (qsizetype offset = 0; offset < ids.size(); offset += chunkSize) {
        const QList<qint64> chunk = ids.mid(offset, chunkSize);
        QSqlQuery q(db);
        q.prepare(QStringLiteral("INSERT INTO project_excluded_taxon (project_id, taxon_id) VALUES ")
                  + QStringList(chunk.size(), QStringLiteral("(?,?)")).join(QLatin1Char(','))
                  + QStringLiteral(" ON CONFLICT(project_id, taxon_id) DO NOTHING"));
        for (qint64 id : chunk) {
            q.addBindValue(projectId);
            q.addBindValue(qlonglong(id));
        }
        if (!q.exec())
            return -1;
    }
    return int(ids.size());
}

bool TaxonomyStore::clearProjectExclusion(int projectId, qint64 taxonInatId)
{
    const auto local = taxonLocalId(taxonInatId);
    if (!local)
        return true;   // not cached, so it can't be excluded either

    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral(
        "DELETE FROM project_excluded_taxon WHERE project_id = ? AND taxon_id = ?"));
    q.addBindValue(projectId);
    q.addBindValue(qlonglong(*local));
    return q.exec();
}

bool TaxonomyStore::keepProjectTaxa(int projectId, const QList<qint64> &taxonInatIds)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    const QHash<qint64, qint64> local = taxonLocalIds(taxonInatIds);
    if (!db.transaction())
        return false;
    for (qint64 id : local) {
        QSqlQuery q(db);
        q.prepare(QStringLiteral("INSERT INTO project_taxon_kept (project_id, taxon_id) VALUES (?, ?) "
                                 "ON CONFLICT (project_id, taxon_id) DO NOTHING"));
        q.addBindValue(projectId);
        q.addBindValue(qlonglong(id));
        if (!q.exec()) {
            db.rollback();
            return false;
        }
    }
    return db.commit();
}

QSet<qint64> TaxonomyStore::projectKeptTaxonIds(int projectId) const
{
    QSet<qint64> out;
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral("SELECT t.inat_id FROM project_taxon_kept k JOIN taxon t ON t.id = k.taxon_id "
                             "WHERE k.project_id = ?"));
    q.addBindValue(projectId);
    if (q.exec()) {
        while (q.next())
            out.insert(q.value(0).toLongLong());
    }
    return out;
}

QList<TaxonomyStore::ChangeCandidate> TaxonomyStore::projectChangeCandidates(
    int projectId, const QSet<qint64> &listedInatIds) const
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    qint64 rootInatId = 0;
    {
        QSqlQuery q(db);
        q.prepare(QStringLiteral("SELECT root_taxon_inat_id FROM project WHERE id = ?"));
        q.addBindValue(projectId);
        if (q.exec() && q.next())
            rootInatId = q.value(0).toLongLong();
    }
    const QSet<qint64> kept = projectKeptTaxonIds(projectId);

    struct Member
    {
        ChangeCandidate c;
        qint64 parent = 0;
        qint64 localId = 0;
        QString ancestry;
    };
    QList<Member> members;
    QSet<qint64> hasChild;
    {
        QSqlQuery q(db);
        q.setForwardOnly(true);
        q.prepare(QStringLiteral(
            "SELECT t.id, t.inat_id, t.parent_inat_id, t.name, t.rank, t.common_name, pt.in_region, "
            "pt.from_checklist, t.ancestry FROM project_taxon pt JOIN taxon t ON t.id = pt.taxon_id "
            "WHERE pt.project_id = ?"));
        q.addBindValue(projectId);
        if (!q.exec())
            return {};
        while (q.next()) {
            Member m;
            m.localId = q.value(0).toLongLong();
            m.c.inatId = q.value(1).toLongLong();
            m.parent = q.value(2).toLongLong();
            m.c.name = q.value(3).toString();
            m.c.rank = q.value(4).toString();
            m.c.commonName = q.value(5).toString();
            m.c.inRegion = q.value(6).toBool();
            m.c.fromChecklist = q.value(7).toBool();
            m.c.kept = kept.contains(m.c.inatId);
            m.ancestry = q.value(8).toString();
            members.append(m);
        }
    }
    // A group has members beneath it when it's the nearest member above
    // one -- through ranks the tree leaves out (a section, a subgenus) too.
    {
        QSet<qint64> memberIds;
        for (const Member &m : std::as_const(members))
            memberIds.insert(m.c.inatId);
        for (const Member &m : std::as_const(members)) {
            QList<qint64> up = net::inat::ancestryIds(m.ancestry);
            if (up.isEmpty() && m.parent > 0)
                up << m.parent;
            for (auto it = up.crbegin(); it != up.crend(); ++it) {
                if (memberIds.contains(*it)) {
                    hasChild.insert(*it);
                    break;
                }
            }
        }
    }

    // The ancestors of the root (kingdom .. order) are the spine, not groups
    // the user collects in.
    QSet<qint64> spine;
    {
        QHash<qint64, qint64> parentOf;
        for (const Member &m : std::as_const(members))
            parentOf.insert(m.c.inatId, m.parent);
        for (qint64 id = parentOf.value(rootInatId, 0); id > 0 && !spine.contains(id); id = parentOf.value(id, 0))
            spine.insert(id);
    }

    QList<Member> picked;
    for (Member &m : members) {
        if (m.c.inatId == rootInatId || spine.contains(m.c.inatId))
            continue;
        if (isLeafRank(m.c.rank)) {
            if (!listedInatIds.contains(m.c.inatId))
                picked.append(m);
        } else if (!hasChild.contains(m.c.inatId) && !listedInatIds.contains(m.c.inatId)) {
            // (One the list itself gave -- observations named only that far --
            // isn't empty.)
            m.c.emptyGroup = true;
            picked.append(m);
        }
    }
    if (picked.isEmpty())
        return {};

    // Each one's photos, in one query.
    QStringList ids;
    for (const Member &m : std::as_const(picked))
        ids << QString::number(m.localId);
    QHash<qint64, int> photos;
    QSqlQuery q(db);
    q.setForwardOnly(true);
    if (q.exec(QStringLiteral("SELECT taxon_id, COUNT(DISTINCT capture_id) FROM capture_match "
                              "WHERE status IN ('auto', 'confirmed') AND taxon_id IN (%1) GROUP BY taxon_id")
                   .arg(ids.join(QLatin1Char(','))))) {
        while (q.next())
            photos.insert(q.value(0).toLongLong(), q.value(1).toInt());
    }
    QList<ChangeCandidate> out;
    for (Member &m : picked) {
        m.c.photos = photos.value(m.localId);
        out.append(m.c);
    }
    return out;
}

int TaxonomyStore::moveTaxonReferences(qint64 oldInatId, qint64 newInatId)
{
    const auto oldId = taxonLocalId(oldInatId);
    const auto newId = taxonLocalId(newInatId);
    if (!oldId || !newId)
        return -1;
    if (*oldId == *newId)
        return 0;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    QString newRank;
    {
        QSqlQuery q(db);
        q.prepare(QStringLiteral("SELECT rank FROM taxon WHERE id = ?"));
        q.addBindValue(qlonglong(*newId));
        if (q.exec() && q.next())
            newRank = q.value(0).toString();
    }
    if (!db.transaction())
        return -1;
    auto run = [&](const QString &sql, const QVariantList &binds) {
        QSqlQuery q(db);
        q.prepare(sql);
        for (const QVariant &v : binds)
            q.addBindValue(v);
        return q.exec();
    };
    const QVariant from = qlonglong(*oldId);
    const QVariant to = qlonglong(*newId);

    int moved = 0;
    {
        QSqlQuery count(db);
        count.prepare(QStringLiteral("SELECT COUNT(DISTINCT capture_id) FROM capture_match WHERE taxon_id = ?"));
        count.addBindValue(from);
        if (count.exec() && count.next())
            moved = count.value(0).toInt();
    }

    const bool ok =
        // A photo matched to both: the user's decision on the old one carries over.
        run(QStringLiteral(
                "UPDATE capture_match SET status = o.status, decided_by = o.decided_by, "
                "decided_at = o.decided_at, method = o.method, confidence = o.confidence, "
                "decided_name_text = o.decided_name_text "
                "FROM capture_match o WHERE o.capture_id = capture_match.capture_id "
                "AND o.taxon_id = ? AND o.decided_by = 'user' AND capture_match.taxon_id = ?"),
            {from, to})
        && run(QStringLiteral("DELETE FROM capture_match WHERE taxon_id = ? AND capture_id IN "
                              "(SELECT capture_id FROM capture_match WHERE taxon_id = ?)"),
               {from, to})
        && run(QStringLiteral("UPDATE capture_match SET taxon_id = ?, matched_rank = ? WHERE taxon_id = ?"),
               {to, newRank, from})
        // Learned names and keyword hints: unless the new one already has the same.
        && run(QStringLiteral("DELETE FROM name_alias WHERE taxon_id = ? AND EXISTS (SELECT 1 FROM name_alias n "
                              "WHERE n.taxon_id = ? AND n.raw_folded = name_alias.raw_folded "
                              "AND n.scope = name_alias.scope)"),
               {from, to})
        && run(QStringLiteral("UPDATE name_alias SET taxon_id = ? WHERE taxon_id = ?"), {to, from})
        && run(QStringLiteral("UPDATE capture_keyword_hint SET taxon_id = ? WHERE taxon_id = ?"), {to, from})
        && run(QStringLiteral("DELETE FROM representative WHERE taxon_id = ? AND EXISTS (SELECT 1 FROM "
                              "representative r WHERE r.taxon_id = ? AND r.project_id = representative.project_id)"),
               {from, to})
        && run(QStringLiteral("UPDATE representative SET taxon_id = ? WHERE taxon_id = ?"), {to, from});
    if (!ok || !db.commit()) {
        db.rollback();
        return -1;
    }
    return moved;
}

bool TaxonomyStore::addTaxonWithAncestors(int projectId, const QList<Taxon> &ancestors,
                                          const Taxon &taxon)
{
    if (!beginBatch())
        return false;

    auto link = [&](const Taxon &t, bool inRegion) {
        if (upsertTaxon(t) < 0)
            return false;
        if (!addProjectTaxon(projectId, t.inatId, inRegion, false))
            return false;
        return clearProjectExclusion(projectId, t.inatId);
    };

    bool ok = true;
    for (const Taxon &ancestor : ancestors) {
        if (!link(ancestor, false)) {
            ok = false;
            break;
        }
    }
    if (ok)
        ok = link(taxon, isLeafRank(taxon.rank));

    if (!ok) {
        rollbackBatch();
        return false;
    }
    return commitBatch();
}

std::optional<qint64> TaxonomyStore::projectRootTaxonInatId(int projectId) const
{
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral("SELECT root_taxon_inat_id FROM project WHERE id = ?"));
    q.addBindValue(projectId);
    if (!q.exec() || !q.next() || q.value(0).isNull())
        return std::nullopt;
    return q.value(0).toLongLong();
}

QList<qint64> TaxonomyStore::projectSpeciesNeedingInfraCheck(int projectId,
                                                             qint64 scopeInatId) const
{
    QList<qint64> ids;
    // A blanket sweep skips species already checked (so it is resumable); an
    // explicitly scoped request re-checks everything under the chosen taxon.
    QString sql = QStringLiteral(
        "SELECT t.inat_id FROM project_taxon pt JOIN taxon t ON t.id = pt.taxon_id "
        "WHERE pt.project_id = ? AND t.rank = 'species'");
    if (scopeInatId <= 0)
        sql += QStringLiteral(" AND pt.infra_checked = 0");
    if (scopeInatId > 0) {
        sql += QStringLiteral(
            " AND t.inat_id IN ("
            "  WITH RECURSIVE sub(x) AS (SELECT ? "
            "    UNION ALL SELECT c.inat_id FROM taxon c JOIN sub ON c.parent_inat_id = sub.x) "
            "  SELECT x FROM sub)");
    }

    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(sql);
    q.addBindValue(projectId);
    if (scopeInatId > 0)
        q.addBindValue(qlonglong(scopeInatId));
    if (!q.exec())
        return ids;
    while (q.next())
        ids.append(q.value(0).toLongLong());
    return ids;
}

bool TaxonomyStore::markInfraChecked(int projectId, qint64 speciesInatId)
{
    const auto local = taxonLocalId(speciesInatId);
    if (!local)
        return false;
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral(
        "UPDATE project_taxon SET infra_checked = 1 WHERE project_id = ? AND taxon_id = ?"));
    q.addBindValue(projectId);
    q.addBindValue(qlonglong(*local));
    return q.exec();
}

bool TaxonomyStore::beginBatch()
{
    return QSqlDatabase::database(m_connectionName, false).transaction();
}

bool TaxonomyStore::commitBatch()
{
    return QSqlDatabase::database(m_connectionName, false).commit();
}

void TaxonomyStore::rollbackBatch()
{
    QSqlDatabase::database(m_connectionName, false).rollback();
}

bool TaxonomyStore::addProjectTaxon(int projectId, qint64 taxonInatId, bool inRegion,
                                    bool fromChecklist)
{
    const auto local = taxonLocalId(taxonInatId);
    if (!local)
        return false;
    return addProjectTaxa(projectId, {{int(*local), inRegion, fromChecklist}});
}

bool TaxonomyStore::addProjectTaxa(int projectId, const QList<ProjectTaxonLink> &links)
{
    if (links.isEmpty())
        return true;

    // Dedupe by taxonLocalId (merging flags with OR, matching the DB's own
    // ON CONFLICT merge) -- same "can't target a conflicting key twice in
    // one multi-row UPSERT" reasoning as upsertTaxa().
    QHash<int, int> indexByLocalId;
    QList<ProjectTaxonLink> deduped;
    for (const ProjectTaxonLink &link : links) {
        const auto it = indexByLocalId.constFind(link.taxonLocalId);
        if (it == indexByLocalId.constEnd()) {
            indexByLocalId.insert(link.taxonLocalId, int(deduped.size()));
            deduped.append(link);
        } else {
            ProjectTaxonLink &existing = deduped[it.value()];
            existing.inRegion = existing.inRegion || link.inRegion;
            existing.fromChecklist = existing.fromChecklist || link.fromChecklist;
        }
    }

    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    constexpr int kParamsPerRow = 4;
    const int chunkSize = std::max(1, kMaxBatchBindParams / kParamsPerRow);

    for (int offset = 0; offset < deduped.size(); offset += chunkSize) {
        const QList<ProjectTaxonLink> chunk = deduped.mid(offset, chunkSize);
        const QStringList rowPlaceholders(chunk.size(), QStringLiteral("(?,?,?,?)"));

        QSqlQuery q(db);
        // "|" (bitwise OR) instead of max(a, b): SQLite's max() is a scalar
        // function when given 2+ args (returns the larger value), but Postgres's
        // max() is aggregate-only and has no such overload -- a | b gives the
        // same result as max(a, b) here specifically because these columns are
        // always exactly 0 or 1, never any other integer.
        q.prepare(QStringLiteral(
            "INSERT INTO project_taxon (project_id, taxon_id, in_region, from_checklist) VALUES ")
                  + rowPlaceholders.join(QLatin1Char(','))
                  + QStringLiteral(
            " ON CONFLICT(project_id, taxon_id) DO UPDATE SET "
            "  in_region = project_taxon.in_region | excluded.in_region, "
            "  from_checklist = project_taxon.from_checklist | excluded.from_checklist"));
        for (const ProjectTaxonLink &link : chunk) {
            q.addBindValue(projectId);
            q.addBindValue(link.taxonLocalId);
            q.addBindValue(link.inRegion ? 1 : 0);
            q.addBindValue(link.fromChecklist ? 1 : 0);
        }
        if (!q.exec())
            return false;
    }
    return true;
}

bool TaxonomyStore::saveBuildCheckpoint(int projectId, const BuildCheckpoint &checkpoint)
{
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral(
        "INSERT INTO project_build_checkpoint "
        "  (project_id, root_taxon_inat_id, place_inat_id, per_page, next_page, "
        "   species_seen, species_total, updated_at) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, %1) "
        "ON CONFLICT(project_id) DO UPDATE SET "
        "  root_taxon_inat_id = excluded.root_taxon_inat_id, "
        "  place_inat_id = excluded.place_inat_id, per_page = excluded.per_page, "
        "  next_page = excluded.next_page, species_seen = excluded.species_seen, "
        "  species_total = excluded.species_total, updated_at = excluded.updated_at")
                    .arg(Database::nowIsoExpr(Database::backendFor(m_connectionName))));
    q.addBindValue(projectId);
    q.addBindValue(qlonglong(checkpoint.rootTaxonInatId));
    q.addBindValue(opt(checkpoint.placeInatId));
    q.addBindValue(checkpoint.perPage);
    q.addBindValue(checkpoint.nextPage);
    q.addBindValue(checkpoint.speciesSeen);
    q.addBindValue(checkpoint.speciesTotal);
    return q.exec();
}

std::optional<BuildCheckpoint> TaxonomyStore::buildCheckpoint(int projectId) const
{
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral(
        "SELECT root_taxon_inat_id, place_inat_id, per_page, next_page, species_seen, "
        "       species_total "
        "FROM project_build_checkpoint WHERE project_id = ?"));
    q.addBindValue(projectId);
    if (!q.exec() || !q.next())
        return std::nullopt;

    BuildCheckpoint c;
    c.rootTaxonInatId = q.value(0).toLongLong();
    if (!q.value(1).isNull())
        c.placeInatId = q.value(1).toLongLong();
    c.perPage = q.value(2).toInt();
    c.nextPage = q.value(3).toInt();
    c.speciesSeen = q.value(4).toInt();
    c.speciesTotal = q.value(5).toInt();
    return c;
}

bool TaxonomyStore::clearBuildCheckpoint(int projectId)
{
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral("DELETE FROM project_build_checkpoint WHERE project_id = ?"));
    q.addBindValue(projectId);
    return q.exec();
}

QList<qint64> TaxonomyStore::projectMissingAncestorIds(int projectId) const
{
    QSet<qint64> present;
    QList<QPair<qint64, QString>> orphans;   // parent, ancestry
    {
        QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
        q.setForwardOnly(true);
        q.prepare(QStringLiteral("SELECT t.inat_id, t.parent_inat_id, t.ancestry FROM project_taxon pt "
                                 "JOIN taxon t ON t.id = pt.taxon_id WHERE pt.project_id = ?"));
        q.addBindValue(projectId);
        if (!q.exec())
            return {};
        QList<QPair<qint64, QString>> all;
        while (q.next()) {
            present.insert(q.value(0).toLongLong());
            if (!q.value(1).isNull())
                all.append({q.value(1).toLongLong(), q.value(2).toString()});
        }
        for (const auto &row : all)
            if (!present.contains(row.first))
                orphans.append(row);
    }
    if (orphans.isEmpty())
        return {};
    const QList<qint64> excludedList = projectExcludedTaxonIds(projectId);
    const QSet<qint64> excluded(excludedList.begin(), excludedList.end());
    QSet<qint64> missing;
    for (const auto &[parent, ancestry] : orphans) {
        // Up from the taxon: everything until the first ancestor the tree has.
        // Only a gap when the walk reaches the tree: the tree's own top taxon
        // has a parent outside it too, and what's above that isn't wanted.
        const QList<qint64> chain = pl::net::inat::ancestryIds(ancestry);
        QList<qint64> between;
        bool reached = false;
        for (auto it = chain.crbegin(); it != chain.crend(); ++it) {
            if (present.contains(*it)) {
                reached = true;
                break;
            }
            between << *it;
        }
        if (!reached)
            continue;
        // A pruned level means its branch was pruned on purpose: leave it be.
        if (std::any_of(between.cbegin(), between.cend(), [&](qint64 id) { return excluded.contains(id); }))
            continue;
        for (qint64 id : between)
            missing.insert(id);
    }
    return QList<qint64>(missing.begin(), missing.end());
}

QList<qint64> TaxonomyStore::projectSpeciesAncestorIds(int projectId) const
{
    QSet<qint64> ids;
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral(
        "SELECT t.ancestry FROM project_taxon pt JOIN taxon t ON t.id = pt.taxon_id "
        "WHERE pt.project_id = ? AND pt.in_region = 1"));
    q.addBindValue(projectId);
    if (!q.exec())
        return {};
    while (q.next()) {
        for (qint64 id : pl::net::inat::ancestryIds(q.value(0).toString()))
            ids.insert(id);
    }
    return QList<qint64>(ids.begin(), ids.end());
}

std::optional<Place> TaxonomyStore::placeByInatId(qint64 inatId) const
{
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral(
        "SELECT name, display_name, admin_level, bbox_swlat, bbox_swlng, bbox_nelat, bbox_nelng, "
        "       ancestor_ids, geometry_geojson "
        "FROM place WHERE inat_id = ?"));
    q.addBindValue(qlonglong(inatId));
    if (!q.exec() || !q.next())
        return std::nullopt;

    Place p;
    p.inatId = inatId;
    p.name = q.value(0).toString();
    p.displayName = q.value(1).toString();
    if (!q.value(2).isNull())
        p.adminLevel = q.value(2).toInt();
    if (!q.value(3).isNull())
        p.bboxSwLat = q.value(3).toDouble();
    if (!q.value(4).isNull())
        p.bboxSwLng = q.value(4).toDouble();
    if (!q.value(5).isNull())
        p.bboxNeLat = q.value(5).toDouble();
    if (!q.value(6).isNull())
        p.bboxNeLng = q.value(6).toDouble();
    for (const QString &part : q.value(7).toString().split(QLatin1Char('/'), Qt::SkipEmptyParts))
        p.ancestorIds.append(part.toLongLong());
    p.geometryGeoJson = q.value(8).toString();
    return p;
}

std::optional<qint64> TaxonomyStore::taxonLocalId(qint64 inatId) const
{
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral("SELECT id FROM taxon WHERE inat_id = ?"));
    q.addBindValue(qlonglong(inatId));
    if (!q.exec() || !q.next())
        return std::nullopt;
    return q.value(0).toLongLong();
}

QHash<qint64, qint64> TaxonomyStore::taxonLocalIds(const QList<qint64> &inatIds) const
{
    QHash<qint64, qint64> ids;
    QSet<qint64> unique(inatIds.cbegin(), inatIds.cend());
    const QList<qint64> list(unique.cbegin(), unique.cend());
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    for (qsizetype offset = 0; offset < list.size(); offset += kMaxBatchBindParams) {
        const QList<qint64> chunk = list.mid(offset, kMaxBatchBindParams);
        QSqlQuery q(db);
        q.setForwardOnly(true);
        q.prepare(QStringLiteral("SELECT inat_id, id FROM taxon WHERE inat_id IN (%1)")
                      .arg(QStringList(chunk.size(), QStringLiteral("?")).join(QLatin1Char(','))));
        for (qint64 id : chunk)
            q.addBindValue(qlonglong(id));
        if (!q.exec())
            return ids;
        while (q.next())
            ids.insert(q.value(0).toLongLong(), q.value(1).toLongLong());
    }
    return ids;
}

TaxonomyStore::TaxonPhoto TaxonomyStore::taxonPhoto(qint64 inatId) const
{
    TaxonPhoto out;
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral(
        "SELECT name, common_name, photo_url, photo_attribution FROM taxon WHERE inat_id = ?"));
    q.addBindValue(qlonglong(inatId));
    if (!q.exec() || !q.next())
        return out;
    out.found = true;
    out.name = q.value(0).toString();
    out.commonName = q.value(1).toString();
    out.photoUrl = q.value(2).toString();
    out.attribution = q.value(3).toString();
    return out;
}

QHash<qint64, Taxon> TaxonomyStore::taxaByInatIds(const QList<qint64> &inatIds) const
{
    QHash<qint64, Taxon> out;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    for (qsizetype start = 0; start < inatIds.size(); start += kMaxBatchBindParams) {
        const QList<qint64> chunk = inatIds.mid(start, kMaxBatchBindParams);
        const QStringList placeholders(chunk.size(), QStringLiteral("?"));
        QSqlQuery q(db);
        q.prepare(QStringLiteral(
                      "SELECT inat_id, parent_inat_id, rank, rank_level, name, common_name, "
                      "ancestry, is_active FROM taxon WHERE inat_id IN (%1)")
                      .arg(placeholders.join(QLatin1Char(','))));
        for (qint64 id : chunk)
            q.addBindValue(qlonglong(id));
        if (!q.exec())
            continue;
        while (q.next()) {
            Taxon t;
            t.inatId = q.value(0).toLongLong();
            if (!q.value(1).isNull())
                t.parentInatId = q.value(1).toLongLong();
            t.rank = q.value(2).toString();
            if (!q.value(3).isNull())
                t.rankLevel = q.value(3).toInt();
            t.name = q.value(4).toString();
            t.commonName = q.value(5).toString();
            t.ancestry = q.value(6).toString();
            t.isActive = q.value(7).toBool();
            out.insert(t.inatId, t);
        }
    }
    return out;
}

int TaxonomyStore::taxonCount() const
{
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    if (!q.exec(QStringLiteral("SELECT COUNT(*) FROM taxon")) || !q.next())
        return -1;
    return q.value(0).toInt();
}

std::optional<int> TaxonomyStore::projectIdByName(const QString &name) const
{
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral("SELECT id FROM project WHERE name = ?"));
    q.addBindValue(name);
    if (!q.exec() || !q.next())
        return std::nullopt;
    return q.value(0).toInt();
}

QString TaxonomyStore::projectName(int projectId) const
{
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral("SELECT name FROM project WHERE id = ?"));
    q.addBindValue(projectId);
    return q.exec() && q.next() ? q.value(0).toString() : QString();
}

bool TaxonomyStore::renameProject(int projectId, const QString &name)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty())
        return false;
    if (const auto other = projectIdByName(trimmed); other && *other != projectId)
        return false;
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral("UPDATE project SET name = ? WHERE id = ?"));
    q.addBindValue(trimmed);
    q.addBindValue(projectId);
    return q.exec() && q.numRowsAffected() == 1;
}

std::optional<qint64> TaxonomyStore::projectPlaceInatId(int projectId) const
{
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral("SELECT place_inat_id FROM project WHERE id = ?"));
    q.addBindValue(projectId);
    if (!q.exec() || !q.next() || q.value(0).isNull())
        return std::nullopt;
    return q.value(0).toLongLong();
}

QList<qint64> TaxonomyStore::projectPlaceInatIds(int projectId) const
{
    const auto first = projectPlaceInatId(projectId);
    if (!first)
        return {};
    QList<qint64> ids;
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral("SELECT place_inat_id FROM project_place WHERE project_id = ? ORDER BY position"));
    q.addBindValue(projectId);
    if (q.exec()) {
        while (q.next())
            ids.append(q.value(0).toLongLong());
    }
    // Rows that don't begin with the tree's place are left from an earlier
    // build: the tree has been rebuilt (or imported) with one region since.
    if (ids.isEmpty() || ids.first() != *first)
        return {*first};
    return ids;
}

bool TaxonomyStore::setProjectPlaces(int projectId, const QList<qint64> &placeInatIds)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    QSqlQuery del(db);
    del.prepare(QStringLiteral("DELETE FROM project_place WHERE project_id = ?"));
    del.addBindValue(projectId);
    if (!del.exec())
        return false;
    QList<qint64> seen;
    for (qint64 id : placeInatIds) {
        if (id <= 0 || seen.contains(id))
            continue;
        QSqlQuery ins(db);
        ins.prepare(QStringLiteral("INSERT INTO project_place (project_id, place_inat_id, position) VALUES (?, ?, ?)"));
        ins.addBindValue(projectId);
        ins.addBindValue(qlonglong(id));
        ins.addBindValue(int(seen.size()));
        if (!ins.exec())
            return false;
        seen.append(id);
    }
    return true;
}

std::optional<geo::GeoBox> TaxonomyStore::projectLocalityBox(int projectId) const
{
    std::optional<geo::GeoBox> box;
    for (qint64 placeId : projectPlaceInatIds(projectId)) {
        const auto place = placeByInatId(placeId);
        if (!place || !place->bboxSwLat || !place->bboxSwLng || !place->bboxNeLat || !place->bboxNeLng)
            continue;
        const geo::GeoBox b{*place->bboxSwLat, *place->bboxSwLng, *place->bboxNeLat, *place->bboxNeLng};
        if (!box) {
            box = b;
        } else {
            box->swLat = std::min(box->swLat, b.swLat);
            box->swLng = std::min(box->swLng, b.swLng);
            box->neLat = std::max(box->neLat, b.neLat);
            box->neLng = std::max(box->neLng, b.neLng);
        }
    }
    return box;
}

QList<geo::GeoShape> TaxonomyStore::projectLocalityShapes(int projectId) const
{
    QList<geo::GeoShape> shapes;
    for (qint64 placeId : projectPlaceInatIds(projectId)) {
        const auto place = placeByInatId(placeId);
        if (!place || place->geometryGeoJson.isEmpty())
            continue;
        if (auto shape = geo::parseGeoJsonShape(place->geometryGeoJson))
            shapes.append(std::move(*shape));
    }
    return shapes;
}

std::optional<geo::GeoShape> TaxonomyStore::projectLocalityShape(int projectId) const
{
    const auto placeId = projectPlaceInatId(projectId);
    if (!placeId)
        return std::nullopt;
    const auto place = placeByInatId(*placeId);
    if (!place || place->geometryGeoJson.isEmpty())
        return std::nullopt;
    return geo::parseGeoJsonShape(place->geometryGeoJson);
}

QList<std::pair<qint64, int>> TaxonomyStore::treeTaxaByNamePriority() const
{
    QList<std::pair<qint64, int>> out;
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.setForwardOnly(true);
    const QString lowRanks = QStringLiteral("('species', 'subspecies', 'variety', 'form', 'hybrid')");
    if (q.exec(QStringLiteral(
            "SELECT t.inat_id, CASE "
            "  WHEN t.id IN (SELECT taxon_id FROM capture_match WHERE taxon_id IS NOT NULL) THEN 0 "
            "  WHEN t.rank IN %1 AND t.parent_inat_id IN (SELECT t2.parent_inat_id FROM capture_match m "
            "       JOIN taxon t2 ON t2.id = m.taxon_id) THEN 1 "
            "  WHEN t.rank IN %1 THEN 2 "
            "  WHEN t.rank = 'genus' THEN 3 ELSE 4 END AS tier "
            "FROM taxon t WHERE t.id IN (SELECT taxon_id FROM project_taxon) "
            "   OR t.id IN (SELECT taxon_id FROM capture_match WHERE taxon_id IS NOT NULL) "
            "ORDER BY tier, t.inat_id").arg(lowRanks))) {
        while (q.next())
            out.append({q.value(0).toLongLong(), q.value(1).toInt()});
    }
    return out;
}

int TaxonomyStore::commonNameCount(const QList<qint64> &inatIds) const
{
    int count = 0;
    for (qsizetype i = 0; i < inatIds.size(); i += 500) {
        const QList<qint64> chunk = inatIds.mid(i, 500);
        QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
        q.prepare(QStringLiteral(
            "SELECT COUNT(*) FROM taxon_name tn JOIN taxon t ON t.id = tn.taxon_id "
            "WHERE tn.kind IN ('vernacular', 'user-vernacular') AND t.inat_id IN (%1)")
                      .arg(QStringList(chunk.size(), QStringLiteral("?")).join(QLatin1Char(','))));
        for (qint64 id : chunk)
            q.addBindValue(qlonglong(id));
        if (q.exec() && q.next())
            count += q.value(0).toInt();
    }
    return count;
}

QList<qint64> TaxonomyStore::projectTaxonInatIds(int projectId) const
{
    QList<qint64> ids;
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral(
        "SELECT t.inat_id FROM project_taxon pt JOIN taxon t ON t.id = pt.taxon_id "
        "WHERE pt.project_id = ?"));
    q.addBindValue(projectId);
    if (q.exec()) {
        while (q.next())
            ids.append(q.value(0).toLongLong());
    }
    return ids;
}

namespace {

QList<TaxonomyStore::TaxonFact> projectFacts(const QString &connectionName, const QString &table,
                                             const QString &valueColumn, int projectId)
{
    QList<TaxonomyStore::TaxonFact> facts;
    QSqlQuery q(QSqlDatabase::database(connectionName, false));
    q.prepare(QStringLiteral(
        "SELECT t.inat_id, f.place_inat_id, f.%2, f.source "
        "FROM project_taxon pt JOIN taxon t ON t.id = pt.taxon_id "
        "JOIN %1 f ON f.taxon_id = pt.taxon_id "
        "WHERE pt.project_id = ? ORDER BY t.inat_id, f.id")
                  .arg(table, valueColumn));
    q.addBindValue(projectId);
    if (!q.exec())
        return facts;
    while (q.next()) {
        TaxonomyStore::TaxonFact f;
        f.taxonInatId = q.value(0).toLongLong();
        if (!q.value(1).isNull())
            f.placeInatId = q.value(1).toLongLong();
        f.value = q.value(2).toString();
        f.source = q.value(3).toString();
        facts.append(f);
    }
    return facts;
}

} // namespace

QList<TaxonomyStore::TaxonFact> TaxonomyStore::projectStatuses(int projectId) const
{
    return projectFacts(m_connectionName, QStringLiteral("taxon_status"), QStringLiteral("status"),
                        projectId);
}

QList<TaxonomyStore::TaxonFact> TaxonomyStore::projectOrigins(int projectId) const
{
    return projectFacts(m_connectionName, QStringLiteral("taxon_origin"), QStringLiteral("origin"),
                        projectId);
}

QList<qint64> TaxonomyStore::projectSubtreeTaxonIds(int projectId, qint64 rootInatId) const
{
    QList<qint64> ids;
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral(
        "SELECT pt.taxon_id FROM project_taxon pt JOIN taxon t ON t.id = pt.taxon_id "
        "WHERE pt.project_id = ? AND t.inat_id IN ("
        "  WITH RECURSIVE sub(x) AS (SELECT ? "
        "    UNION ALL SELECT c.inat_id FROM taxon c JOIN sub ON c.parent_inat_id = sub.x) "
        "  SELECT x FROM sub)"));
    q.addBindValue(projectId);
    q.addBindValue(qlonglong(rootInatId));
    if (q.exec()) {
        while (q.next())
            ids.append(q.value(0).toLongLong());
    }
    return ids;
}

QList<TreeNode> TaxonomyStore::projectTree(int projectId) const
{
    QList<TreeNode> nodes;
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral(
        "SELECT t.inat_id, t.parent_inat_id, t.rank, t.name, t.common_name, pt.in_region, "
        "       pt.from_checklist, t.ancestry "
        "FROM project_taxon pt JOIN taxon t ON t.id = pt.taxon_id "
        "WHERE pt.project_id = ? "
        "ORDER BY COALESCE(t.rank_level, 0) DESC, t.name"));
    q.addBindValue(projectId);
    if (!q.exec())
        return nodes;

    QStringList ancestries;
    while (q.next()) {
        TreeNode n;
        n.inatId = q.value(0).toLongLong();
        if (!q.value(1).isNull())
            n.parentInatId = q.value(1).toLongLong();
        n.rank = q.value(2).toString();
        n.name = q.value(3).toString();
        n.commonName = q.value(4).toString();
        n.inRegion = q.value(5).toInt() != 0;
        n.fromChecklist = q.value(6).toInt() != 0;
        n.isLeafRank = TaxonomyStore::isLeafRank(n.rank);
        nodes.append(n);
        ancestries.append(q.value(7).toString());
    }
    // A parent missing from the tree: hang the taxon from its nearest ancestor that's here.
    QSet<qint64> present;
    for (const TreeNode &n : nodes)
        present.insert(n.inatId);
    for (int i = 0; i < nodes.size(); ++i)
        nodes[i].parentInatId = parentWithin(nodes[i].parentInatId, ancestries.at(i), present);
    return nodes;
}

QList<TaxonomyStore::LeafPhoto> TaxonomyStore::projectLeafPhotos(int projectId,
                                                                qint64 scopeInatId) const
{
    QList<LeafPhoto> out;
    QString sql = QStringLiteral(
        "SELECT t.inat_id, t.name, t.common_name, t.rank, t.photo_url, t.photo_attribution "
        "FROM project_taxon pt JOIN taxon t ON t.id = pt.taxon_id "
        "WHERE pt.project_id = ?");
    if (scopeInatId > 0) {
        sql += QStringLiteral(
            " AND t.inat_id IN ("
            "  WITH RECURSIVE sub(x) AS (SELECT ? "
            "    UNION ALL SELECT c.inat_id FROM taxon c JOIN sub ON c.parent_inat_id = sub.x) "
            "  SELECT x FROM sub)");
    }
    sql += QStringLiteral(" ORDER BY t.name");

    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(sql);
    q.addBindValue(projectId);
    if (scopeInatId > 0)
        q.addBindValue(qlonglong(scopeInatId));
    if (!q.exec())
        return out;

    while (q.next()) {
        const QString rank = q.value(3).toString();
        if (!isLeafRank(rank))
            continue;
        LeafPhoto p;
        p.inatId = q.value(0).toLongLong();
        p.name = q.value(1).toString();
        p.commonName = q.value(2).toString();
        p.rank = rank;
        p.photoUrl = q.value(4).toString();
        p.attribution = q.value(5).toString();
        out.append(p);
    }
    return out;
}

QList<TaxonomyStore::LeafPhoto> TaxonomyStore::projectLeafPhotos(
    int projectId, const QList<qint64> &taxonInatIds) const
{
    QList<LeafPhoto> out;
    if (taxonInatIds.isEmpty())
        return out;

    // In chunks, within the bind-parameter limit: a big tree can be missing
    // thousands of species.
    constexpr int chunkSize = kMaxBatchBindParams - 1;
    for (qsizetype from = 0; from < taxonInatIds.size(); from += chunkSize) {
        const QList<qint64> chunk = taxonInatIds.mid(from, chunkSize);
        QStringList placeholders(chunk.size(), QStringLiteral("?"));
        const QString sql = QStringLiteral(
            "SELECT t.inat_id, t.name, t.common_name, t.rank, t.photo_url, t.photo_attribution "
            "FROM project_taxon pt JOIN taxon t ON t.id = pt.taxon_id "
            "WHERE pt.project_id = ? AND t.inat_id IN (%1) "
            "ORDER BY t.name").arg(placeholders.join(QLatin1Char(',')));

        QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
        q.prepare(sql);
        q.addBindValue(projectId);
        for (qint64 id : chunk)
            q.addBindValue(qlonglong(id));
        if (!q.exec())
            return out;

        while (q.next()) {
            const QString rank = q.value(3).toString();
            if (!isLeafRank(rank))
                continue;
            LeafPhoto p;
            p.inatId = q.value(0).toLongLong();
            p.name = q.value(1).toString();
            p.commonName = q.value(2).toString();
            p.rank = rank;
            p.photoUrl = q.value(4).toString();
            p.attribution = q.value(5).toString();
            out.append(p);
        }
    }
    if (taxonInatIds.size() > chunkSize)
        std::stable_sort(out.begin(), out.end(),
                         [](const LeafPhoto &a, const LeafPhoto &b) { return a.name < b.name; });
    return out;
}

QHash<qint64, QString> TaxonomyStore::ancestorNamesAtRank(const QList<qint64> &taxonInatIds,
                                                         const QString &rank) const
{
    QHash<qint64, QString> out;
    if (taxonInatIds.isEmpty() || rank.isEmpty())
        return out;

    // Walk each taxon up its parent chain, stopping once `rank` is reached.
    constexpr int chunkSize = kMaxBatchBindParams - 2;
    for (qsizetype offset = 0; offset < taxonInatIds.size(); offset += chunkSize) {
        const QList<qint64> chunk = taxonInatIds.mid(offset, chunkSize);
        const QStringList placeholders(chunk.size(), QStringLiteral("?"));
        const QString sql = QStringLiteral(
            "WITH RECURSIVE up(leaf, cur) AS ("
            "  SELECT inat_id, parent_inat_id FROM taxon WHERE inat_id IN (%1) "
            "  UNION ALL SELECT up.leaf, t.parent_inat_id FROM up "
            "    JOIN taxon t ON t.inat_id = up.cur WHERE t.rank <> ?) "
            "SELECT up.leaf, t.name FROM up JOIN taxon t ON t.inat_id = up.cur "
            "WHERE t.rank = ?").arg(placeholders.join(QLatin1Char(',')));

        QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
        q.prepare(sql);
        for (qint64 id : chunk)
            q.addBindValue(qlonglong(id));
        q.addBindValue(rank);
        q.addBindValue(rank);
        if (!q.exec())
            return out;
        while (q.next())
            out.insert(q.value(0).toLongLong(), q.value(1).toString());
    }
    return out;
}

QList<qint64> TaxonomyStore::projectLeafTaxaMissingPhoto(int projectId) const
{
    QList<qint64> ids;
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral(
        "SELECT t.inat_id, t.rank FROM project_taxon pt JOIN taxon t ON t.id = pt.taxon_id "
        "WHERE pt.project_id = ? AND (t.photo_url IS NULL OR t.photo_url = '') "
        "ORDER BY t.inat_id"));
    q.addBindValue(projectId);
    if (!q.exec())
        return ids;
    while (q.next()) {
        if (isLeafRank(q.value(1).toString()))
            ids.append(q.value(0).toLongLong());
    }
    return ids;
}

} // namespace pl::taxonomy
