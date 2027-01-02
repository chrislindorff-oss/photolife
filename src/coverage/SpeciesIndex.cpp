#include "coverage/SpeciesIndex.h"

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QVariant>

namespace pl::coverage {

bool SpeciesIndex::load(const QString &connectionName, bool withNames)
{
    m_taxa.clear();
    QSqlQuery q(QSqlDatabase::database(connectionName, false));
    q.setForwardOnly(true);
    if (!q.exec(QStringLiteral("SELECT inat_id, parent_inat_id, rank_level%1 FROM taxon "
                               "WHERE rank_level IS NOT NULL AND rank_level <= 10")
                    .arg(withNames ? QStringLiteral(", name, common_name, ancestry") : QString())))
        return false;
    while (q.next()) {
        Entry e;
        e.parent = q.value(1).toLongLong();
        e.level = q.value(2).toInt();
        if (withNames) {
            e.name = q.value(3).toString();
            e.commonName = q.value(4).toString();
            e.ancestry = q.value(5).toString();
        }
        m_taxa.insert(q.value(0).toLongLong(), e);
    }
    return true;
}

qint64 SpeciesIndex::speciesOf(qint64 id) const
{
    for (int guard = 0; guard < 8; ++guard) {
        const auto it = m_taxa.constFind(id);
        if (it == m_taxa.constEnd())
            return 0;   // above species, or not known
        if (it->level >= 10)
            return id;
        if (!m_taxa.contains(it->parent))
            return id;   // its species isn't stored: the taxon itself
        id = it->parent;
    }
    return id;
}

} // namespace pl::coverage
