#include "coverage/CoverageCalculator.h"

#include "catalogue/RejectStore.h"
#include "taxonomy/TaxonomyStore.h"

#include <QHash>
#include <QList>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlQuery>

#include <functional>
#include <optional>

namespace pl::coverage {
namespace {

struct Node
{
    qint64 inatId = 0;
    std::optional<qint64> parentInatId;
    QString rank;
    QString name;
    QString commonName;
    QString status;
    QString origin;   // "introduced" | "native" | "" (unknown)
    int directCaptures = 0;
    QString directNewest;
};

bool isSpeciesUnit(const QString &rank)
{
    return rank.compare(QLatin1String("species"), Qt::CaseInsensitive) == 0;
}

QString maxDate(const QString &a, const QString &b)
{
    if (a.isEmpty())
        return b;
    if (b.isEmpty())
        return a;
    return a >= b ? a : b;
}

} // namespace

ProjectCoverage computeCoverage(const QString &connectionName, int projectId, const PhotoFilter &filter)
{
    ProjectCoverage coverage;
    QSqlDatabase db = QSqlDatabase::database(connectionName, false);
    if (!db.isOpen())
        return coverage;

    QHash<qint64, Node> nodes;

    // Project taxa.
    {
        QSqlQuery q(db);
        q.setForwardOnly(true);
        q.prepare(QStringLiteral(
            "SELECT t.inat_id, t.parent_inat_id, t.rank, t.name, t.common_name, t.ancestry "
            "FROM project_taxon pt JOIN taxon t ON t.id = pt.taxon_id WHERE pt.project_id = ?"));
        q.addBindValue(projectId);
        if (!q.exec())
            return coverage;
        QHash<qint64, QString> ancestry;
        while (q.next()) {
            Node n;
            n.inatId = q.value(0).toLongLong();
            if (!q.value(1).isNull())
                n.parentInatId = q.value(1).toLongLong();
            n.rank = q.value(2).toString();
            n.name = q.value(3).toString();
            n.commonName = q.value(4).toString();
            nodes.insert(n.inatId, n);
            ancestry.insert(n.inatId, q.value(5).toString());
        }
        // Counted under the nearest ancestor in the tree when its parent isn't (see parentWithin).
        const QSet<qint64> present(nodes.keyBegin(), nodes.keyEnd());
        for (auto it = nodes.begin(); it != nodes.end(); ++it)
            it->parentInatId = taxonomy::TaxonomyStore::parentWithin(it->parentInatId, ancestry.value(it.key()), present);
    }
    if (nodes.isEmpty())
        return coverage;

    // Conservation status and origin (native/introduced): only records for
    // this tree's own region or a region containing it -- a Victorian listing
    // counts in a Grampians tree but not in a South Australian or
    // Australia-wide one. A record without a region counts everywhere; a
    // tree without a region counts only those.
    //
    // Where several apply, the most specific region wins (a state's list
    // over the national EPBC list), then the source:
    //   status: an ALA list, then an imported checklist;
    //   origin: the Australian Plant Census, then a checklist, then
    //           iNaturalist (per region, and blind to unobserved taxa).
    {
        taxonomy::TaxonomyStore store(connectionName);
        std::optional<taxonomy::Place> treePlace;
        {
            QSqlQuery p(db);
            p.prepare(QStringLiteral("SELECT place_inat_id FROM project WHERE id = ?"));
            p.addBindValue(projectId);
            if (p.exec() && p.next() && !p.value(0).isNull()) {
                const qint64 id = p.value(0).toLongLong();
                treePlace = store.placeByInatId(id);
                if (!treePlace) {
                    treePlace = taxonomy::Place{};
                    treePlace->inatId = id;
                }
            }
        }

        // How specific a record's region is for this tree: -1 = doesn't
        // apply; 0 = no region; else 1 + its depth in the tree's ancestry.
        QHash<qint64, int> specificity;
        auto regionScore = [&](const QVariant &recordPlace) -> int {
            if (recordPlace.isNull())
                return 0;
            if (!treePlace)
                return -1;
            const qint64 id = recordPlace.toLongLong();
            auto it = specificity.constFind(id);
            if (it == specificity.constEnd()) {
                taxonomy::Place outer;
                if (const auto cached = store.placeByInatId(id))
                    outer = *cached;
                outer.inatId = id;   // the ancestry check needs only the id
                int score = -1;
                if (taxonomy::TaxonomyStore::placeWithin(*treePlace, outer)) {
                    const qsizetype depth = treePlace->ancestorIds.indexOf(id);
                    score = 1 + int(depth >= 0 ? depth : treePlace->ancestorIds.size());
                }
                it = specificity.insert(id, score);
            }
            return *it;
        };

        struct Pick
        {
            int region = -1;
            int source = 0;
            bool better(int r, int s) const { return r > region || (r == region && s < source); }
        };
        QHash<qint64, Pick> statusPick, originPick;

        // Only this tree's taxa: the tables cover every tree, and on a remote
        // catalogue every row fetched costs transfer time.
        QSqlQuery q(db);
        q.setForwardOnly(true);
        q.prepare(QStringLiteral(
            "SELECT t.inat_id, ts.status, ts.place_inat_id, ts.source FROM taxon_status ts "
            "JOIN taxon t ON t.id = ts.taxon_id "
            "JOIN project_taxon pt ON pt.taxon_id = ts.taxon_id AND pt.project_id = ? "
            "WHERE ts.status <> '' ORDER BY ts.id"));
        q.addBindValue(projectId);
        q.exec();
        while (q.next()) {
            const qint64 id = q.value(0).toLongLong();
            auto node = nodes.find(id);
            if (node == nodes.end())
                continue;
            const int region = regionScore(q.value(2));
            if (region < 0)
                continue;
            const int source = q.value(3).toString().startsWith(QLatin1String("ALA ")) ? 0 : 1;
            Pick &pick = statusPick[id];
            if (pick.better(region, source)) {
                pick = {region, source};
                node->status = q.value(1).toString();
            }
        }

        QSqlQuery o(db);
        o.setForwardOnly(true);
        o.prepare(QStringLiteral(
            "SELECT t.inat_id, o.origin, o.place_inat_id, o.source FROM taxon_origin o "
            "JOIN taxon t ON t.id = o.taxon_id "
            "JOIN project_taxon pt ON pt.taxon_id = o.taxon_id AND pt.project_id = ? "
            "ORDER BY o.id"));
        o.addBindValue(projectId);
        o.exec();
        while (o.next()) {
            const qint64 id = o.value(0).toLongLong();
            auto node = nodes.find(id);
            if (node == nodes.end())
                continue;
            const int region = regionScore(o.value(2));
            if (region < 0)
                continue;
            const QString src = o.value(3).toString();
            const int source = src == QLatin1String("APC")           ? 0
                               : src == QLatin1String("iNaturalist") ? 2
                                                                     : 1;
            // Source first here: iNaturalist's list for a small region is no
            // better than the APC's for the state around it.
            Pick &pick = originPick[id];
            if (source < pick.source || pick.region < 0
                || (source == pick.source && region > pick.region)) {
                pick = {region, source};
                node->origin = o.value(1).toString();
            }
        }
    }

    // Direct matched captures per taxon (auto or user-confirmed).
    {
        QSqlQuery q(db);
        q.setForwardOnly(true);
        QVariantList binds{projectId};
        const QString where = photoFilterClause(filter, binds);
        q.prepare(QStringLiteral(
                      "SELECT t.inat_id, COUNT(*), MAX(c.captured_on) "
                      "FROM capture_match m JOIN capture c ON c.id = m.capture_id "
                      "JOIN taxon t ON t.id = m.taxon_id "
                      "JOIN project_taxon pt ON pt.taxon_id = m.taxon_id AND pt.project_id = ? %1 "
                      "WHERE m.status IN ('auto', 'confirmed') AND %2 AND %3 GROUP BY t.inat_id")
                      .arg(filter.needsLocality() ? localityJoin() : QString(), where,
                           catalogue::RejectStore::notRejectedClause(QStringLiteral("c.id"))));
        for (const QVariant &v : std::as_const(binds))
            q.addBindValue(v);
        q.exec();
        while (q.next()) {
            const qint64 id = q.value(0).toLongLong();
            if (auto it = nodes.find(id); it != nodes.end()) {
                it->directCaptures = q.value(1).toInt();
                it->directNewest = q.value(2).toString();
            }
        }
    }

    // Children index.
    QHash<qint64, QList<qint64>> children;
    QList<qint64> roots;
    for (const Node &n : nodes) {
        if (n.parentInatId && nodes.contains(*n.parentInatId))
            children[*n.parentInatId].append(n.inatId);
        else
            roots.append(n.inatId);
    }

    // Post-order rollup.
    QSet<qint64> visiting;
    std::function<TaxonCoverage(qint64)> roll = [&](qint64 id) -> TaxonCoverage {
        const Node &n = nodes.value(id);
        TaxonCoverage tc;
        tc.inatId = id;
        tc.parentInatId = n.parentInatId.value_or(0);
        tc.rank = n.rank;
        tc.name = n.name;
        tc.commonName = n.commonName;
        tc.status = n.status;
        tc.introduced = n.origin == QLatin1String("introduced");
        tc.hasOwnPhotos = n.directCaptures > 0;
        tc.captureCount = n.directCaptures;
        tc.newestCapture = n.directNewest;
        tc.subtreeHasPhotos = tc.hasOwnPhotos;

        if (!visiting.contains(id)) {
            visiting.insert(id);
            for (qint64 childId : children.value(id)) {
                const TaxonCoverage child = roll(childId);
                tc.speciesTotal += child.speciesTotal;
                tc.speciesWithPhotos += child.speciesWithPhotos;
                tc.threatenedTotal += child.threatenedTotal;
                tc.threatenedWithPhotos += child.threatenedWithPhotos;
                tc.introducedTotal += child.introducedTotal;
                tc.introducedWithPhotos += child.introducedWithPhotos;
                tc.captureCount += child.captureCount;
                tc.newestCapture = maxDate(tc.newestCapture, child.newestCapture);
                tc.subtreeHasPhotos = tc.subtreeHasPhotos || child.subtreeHasPhotos;
                tc.subtreeThreatened = tc.subtreeThreatened || child.subtreeThreatened;
                tc.subtreeIntroduced = tc.subtreeIntroduced || child.subtreeIntroduced;
                tc.subtreeStatuses += child.subtreeStatuses;
            }
        }

        // A listed subspecies, variety or form is a threatened taxon in its
        // own right -- the conservation lists assess them separately, and
        // often list only the subspecies -- so threatened counts cover every
        // leaf rank, not just species. (A species and its listed subspecies
        // are then two threatened taxa.)
        if (!n.status.isEmpty() && taxonomy::TaxonomyStore::isLeafRank(n.rank)) {
            tc.threatenedTotal += 1;
            tc.subtreeThreatened = true;
            tc.subtreeStatuses.insert(n.status);
            if (tc.subtreeHasPhotos)
                tc.threatenedWithPhotos += 1;

            ProjectCoverage::Tier &tier = coverage.byStatus[n.status];
            tier.total += 1;
            if (tc.subtreeHasPhotos)
                tier.withPhotos += 1;
        }

        if (isSpeciesUnit(n.rank)) {
            tc.speciesTotal += 1;
            if (tc.subtreeHasPhotos)
                tc.speciesWithPhotos += 1;
            if (tc.introduced) {
                tc.subtreeIntroduced = true;
                tc.introducedTotal += 1;
                if (tc.subtreeHasPhotos)
                    tc.introducedWithPhotos += 1;
            }
        }

        coverage.byTaxon.insert(id, tc);
        return tc;
    };

    for (qint64 rootId : roots) {
        const TaxonCoverage rc = roll(rootId);
        coverage.speciesTotal += rc.speciesTotal;
        coverage.speciesWithPhotos += rc.speciesWithPhotos;
        coverage.threatenedTotal += rc.threatenedTotal;
        coverage.threatenedWithPhotos += rc.threatenedWithPhotos;
        coverage.introducedTotal += rc.introducedTotal;
        coverage.introducedWithPhotos += rc.introducedWithPhotos;
        coverage.captureCount += rc.captureCount;
        coverage.newestCapture = maxDate(coverage.newestCapture, rc.newestCapture);
    }

    return coverage;
}

int pickRepresentatives(const QString &connectionName, int projectId)
{
    QSqlDatabase db = QSqlDatabase::database(connectionName, false);
    if (!db.isOpen())
        return 0;

    struct Best
    {
        qint64 captureId = 0;
        double confidence = -1.0;
        QString capturedOn;

        bool betterThan(const Best &o) const
        {
            if (confidence != o.confidence)
                return confidence > o.confidence;
            return capturedOn > o.capturedOn;
        }
    };

    QHash<qint64, std::optional<qint64>> parentOf;   // inat_id -> parent inat_id
    QHash<qint64, qint64> localIdOf;                  // inat_id -> taxon.id
    QHash<qint64, Best> direct;

    {
        QSqlQuery q(db);
        q.setForwardOnly(true);
        q.prepare(QStringLiteral(
            "SELECT t.inat_id, t.parent_inat_id, t.id, t.ancestry FROM project_taxon pt "
            "JOIN taxon t ON t.id = pt.taxon_id WHERE pt.project_id = ?"));
        q.addBindValue(projectId);
        if (!q.exec())
            return 0;
        QHash<qint64, QString> ancestry;
        while (q.next()) {
            const qint64 id = q.value(0).toLongLong();
            parentOf.insert(id, q.value(1).isNull() ? std::optional<qint64>()
                                                    : std::optional<qint64>(q.value(1).toLongLong()));
            localIdOf.insert(id, q.value(2).toLongLong());
            ancestry.insert(id, q.value(3).toString());
        }
        const QSet<qint64> present(parentOf.keyBegin(), parentOf.keyEnd());
        for (auto it = parentOf.begin(); it != parentOf.end(); ++it)
            *it = taxonomy::TaxonomyStore::parentWithin(*it, ancestry.value(it.key()), present);
    }
    if (parentOf.isEmpty())
        return 0;

    {
        QSqlQuery q(db);
        q.setForwardOnly(true);
        q.prepare(QStringLiteral(
            "SELECT t.inat_id, m.capture_id, m.confidence, c.captured_on "
            "FROM capture_match m JOIN capture c ON c.id = m.capture_id "
            "JOIN taxon t ON t.id = m.taxon_id "
            "JOIN project_taxon pt ON pt.taxon_id = m.taxon_id AND pt.project_id = ? "
            "WHERE m.status IN ('auto', 'confirmed') AND ")
            + catalogue::RejectStore::notRejectedClause(QStringLiteral("c.id")));
        q.addBindValue(projectId);
        q.exec();
        while (q.next()) {
            const qint64 id = q.value(0).toLongLong();
            if (!parentOf.contains(id))
                continue;
            Best b{q.value(1).toLongLong(), q.value(2).toDouble(), q.value(3).toString()};
            auto it = direct.find(id);
            if (it == direct.end() || b.betterThan(*it))
                direct.insert(id, b);
        }
    }

    QHash<qint64, QList<qint64>> children;
    QList<qint64> roots;
    for (auto it = parentOf.constBegin(); it != parentOf.constEnd(); ++it) {
        if (it.value() && parentOf.contains(*it.value()))
            children[*it.value()].append(it.key());
        else
            roots.append(it.key());
    }

    QHash<qint64, Best> rollup;
    QSet<qint64> visiting;
    std::function<Best(qint64)> roll = [&](qint64 id) -> Best {
        Best best = direct.value(id);
        if (!visiting.contains(id)) {
            visiting.insert(id);
            for (qint64 child : children.value(id)) {
                const Best cb = roll(child);
                if (cb.captureId > 0 && cb.betterThan(best))
                    best = cb;
            }
        }
        if (best.captureId > 0)
            rollup.insert(id, best);
        return best;
    };
    for (qint64 r : roots)
        roll(r);

    // Write only what changed. This runs on every coverage refresh, and the
    // answer is nearly always what's stored already -- rewriting it row by
    // row costs a round trip per taxon on a remote catalogue.
    QHash<qint64, qint64> wanted;   // taxon.id -> capture id
    for (auto it = rollup.constBegin(); it != rollup.constEnd(); ++it)
        wanted.insert(localIdOf.value(it.key()), it.value().captureId);

    QHash<qint64, qint64> stored;
    {
        QSqlQuery q(db);
        q.setForwardOnly(true);
        q.prepare(QStringLiteral(
            "SELECT taxon_id, capture_id FROM representative WHERE project_id = ?"));
        q.addBindValue(projectId);
        if (!q.exec())
            return 0;
        while (q.next())
            stored.insert(q.value(0).toLongLong(), q.value(1).toLongLong());
    }

    QList<qint64> removals;                        // taxon ids to clear
    QList<std::pair<qint64, qint64>> additions;    // (taxon id, capture id)
    for (auto it = stored.constBegin(); it != stored.constEnd(); ++it) {
        if (wanted.value(it.key(), -1) != it.value())
            removals.append(it.key());
    }
    for (auto it = wanted.constBegin(); it != wanted.constEnd(); ++it) {
        if (stored.value(it.key(), -1) != it.value())
            additions.append({it.key(), it.value()});
    }
    if (removals.isEmpty() && additions.isEmpty())
        return 0;

    // Chunked well under SQLite's classic 999 bind-parameter limit.
    constexpr qsizetype kChunk = 300;
    if (!db.transaction())
        return 0;
    for (qsizetype i = 0; i < removals.size(); i += kChunk) {
        const QList<qint64> chunk = removals.mid(i, kChunk);
        QSqlQuery del(db);
        del.prepare(QStringLiteral("DELETE FROM representative WHERE project_id = ? "
                                   "AND taxon_id IN (%1)")
                        .arg(QStringList(chunk.size(), QStringLiteral("?")).join(QLatin1Char(','))));
        del.addBindValue(projectId);
        for (qint64 id : chunk)
            del.addBindValue(qlonglong(id));
        if (!del.exec()) {
            db.rollback();
            return 0;
        }
    }
    for (qsizetype i = 0; i < additions.size(); i += kChunk) {
        const auto chunk = additions.mid(i, kChunk);
        QSqlQuery ins(db);
        ins.prepare(QStringLiteral("INSERT INTO representative (project_id, taxon_id, capture_id) "
                                   "VALUES %1")
                        .arg(QStringList(chunk.size(), QStringLiteral("(?,?,?)"))
                                 .join(QLatin1Char(','))));
        for (const auto &[taxonId, captureId] : chunk) {
            ins.addBindValue(projectId);
            ins.addBindValue(qlonglong(taxonId));
            ins.addBindValue(qlonglong(captureId));
        }
        if (!ins.exec()) {
            db.rollback();
            return 0;
        }
    }
    if (!db.commit())
        return 0;
    return int(removals.size() + additions.size());
}

RepresentativeImage representativeFor(const QString &connectionName, int projectId,
                                      qint64 taxonInatId)
{
    RepresentativeImage image;
    QSqlQuery q(QSqlDatabase::database(connectionName, false));
    q.prepare(QStringLiteral(
        "SELECT c.id, "
        "  (SELECT r.path FROM rendition r WHERE r.capture_id = c.id "
        "     ORDER BY (r.kind = 'raw'), r.id LIMIT 1), "
        "  (SELECT r.content_hash FROM rendition r WHERE r.capture_id = c.id "
        "     ORDER BY (r.kind = 'raw'), r.id LIMIT 1) "
        "FROM representative rep JOIN capture c ON c.id = rep.capture_id "
        "JOIN taxon t ON t.id = rep.taxon_id "
        "WHERE rep.project_id = ? AND t.inat_id = ?"));
    q.addBindValue(projectId);
    q.addBindValue(qlonglong(taxonInatId));
    if (q.exec() && q.next()) {
        image.captureId = q.value(0).toLongLong();
        image.previewPath = q.value(1).toString();
        image.previewHash = q.value(2).toString();
    }
    return image;
}

} // namespace pl::coverage
