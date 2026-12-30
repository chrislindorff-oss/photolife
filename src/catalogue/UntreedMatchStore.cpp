#include "catalogue/UntreedMatchStore.h"

#include "catalogue/RejectStore.h"
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QVariant>

#include <algorithm>

namespace pl::catalogue {

UntreedMatchStore::UntreedMatchStore(QString connectionName)
    : m_connectionName(std::move(connectionName))
{
}

QList<UntreedTaxon> UntreedMatchStore::untreedTaxa(int projectId) const
{
    if (projectId > 0)
        return matchedTaxa(QStringLiteral("NOT EXISTS (SELECT 1 FROM project_taxon pt "
                                          "WHERE pt.taxon_id = t.id AND pt.project_id = ?)"),
                           {projectId});
    return matchedTaxa(
        QStringLiteral("NOT EXISTS (SELECT 1 FROM project_taxon pt WHERE pt.taxon_id = t.id)"), {});
}

QList<UntreedTaxon> UntreedMatchStore::aboveSpeciesTaxa() const
{
    // rank_level 10 is species; infraspecific ranks sit below it.
    return matchedTaxa(QStringLiteral("t.rank_level > 10"), {});
}

QList<UntreedTaxon> UntreedMatchStore::matchedTaxa(const QString &condition,
                                                   const QVariantList &binds) const
{
    m_error.clear();
    QList<UntreedTaxon> result;

    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.setForwardOnly(true);
    q.prepare(QStringLiteral(
        "SELECT t.inat_id, t.name, t.common_name, t.rank, t.rank_level, COUNT(*), "
        "       SUM(CASE WHEN m.status = 'confirmed' THEN 1 ELSE 0 END) "
        "FROM capture c "
        "JOIN capture_match m ON m.id = ("
        "   SELECT id FROM capture_match WHERE capture_id = c.id "
        "   ORDER BY (decided_by = 'user') DESC, confidence DESC LIMIT 1) "
        "JOIN taxon t ON t.id = m.taxon_id "
        "WHERE m.status IN ('auto', 'confirmed') AND %1 AND %2 "
        "GROUP BY t.inat_id, t.name, t.common_name, t.rank, t.rank_level "
        "ORDER BY t.name")
                  .arg(condition, RejectStore::notRejectedClause(QStringLiteral("c.id"))));
    for (const QVariant &v : binds)
        q.addBindValue(v);
    if (!q.exec()) {
        m_error = q.lastError().text();
        return result;
    }

    while (q.next()) {
        UntreedTaxon t;
        t.inatId = q.value(0).toLongLong();
        t.name = q.value(1).toString();
        t.commonName = q.value(2).toString();
        t.rank = q.value(3).toString();
        t.rankLevel = q.value(4).toInt();
        t.photoCount = q.value(5).toInt();
        t.confirmedCount = q.value(6).toInt();
        result << t;
    }
    return result;
}

QHash<qint64, QList<UntreedMatchStore::Tree>> UntreedMatchStore::fittingTrees(const QList<qint64> &inatIds) const
{
    QHash<qint64, QList<Tree>> out;
    if (inatIds.isEmpty())
        return out;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    QHash<qint64, QList<Tree>> byRoot;
    {
        QSqlQuery q(db);
        if (!q.exec(QStringLiteral("SELECT id, name, root_taxon_inat_id FROM project "
                                   "WHERE root_taxon_inat_id IS NOT NULL ORDER BY name")))
            return out;
        while (q.next())
            byRoot[q.value(2).toLongLong()] << Tree{q.value(0).toInt(), q.value(1).toString()};
    }
    if (byRoot.isEmpty())
        return out;
    constexpr int kChunk = 500;
    for (int at = 0; at < inatIds.size(); at += kChunk) {
        const QList<qint64> chunk = inatIds.mid(at, kChunk);
        QStringList marks;
        for (int i = 0; i < chunk.size(); ++i)
            marks << QStringLiteral("?");
        QSqlQuery q(db);
        q.setForwardOnly(true);
        q.prepare(QStringLiteral("SELECT inat_id, ancestry FROM taxon WHERE inat_id IN (%1)")
                      .arg(marks.join(QLatin1Char(','))));
        for (qint64 id : chunk)
            q.addBindValue(id);
        if (!q.exec()) {
            m_error = q.lastError().text();
            return out;
        }
        while (q.next()) {
            const qint64 id = q.value(0).toLongLong();
            QList<qint64> line{id};
            for (const QString &a : q.value(1).toString().split(QLatin1Char('/'), Qt::SkipEmptyParts))
                line << a.toLongLong();
            QList<Tree> fits;
            for (qint64 a : std::as_const(line))
                for (const Tree &t : byRoot.value(a))
                    fits << t;
            if (fits.isEmpty())
                continue;
            std::sort(fits.begin(), fits.end(),
                      [](const Tree &a, const Tree &b) { return a.name.localeAwareCompare(b.name) < 0; });
            out.insert(id, fits);
        }
    }
    return out;
}

} // namespace pl::catalogue
