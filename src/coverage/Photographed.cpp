#include "coverage/Photographed.h"

#include "catalogue/RejectStore.h"
#include "coverage/SpeciesIndex.h"
#include "plan/TripPlan.h"

#include <QSet>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QVariant>

namespace pl::coverage {

QHash<qint64, int> photographedSpecies(const QString &connectionName, const PhotoFilter &filter,
                                       std::optional<Circle> circle, const geo::GeoShape *shape)
{
    QHash<qint64, int> out;
    QSqlDatabase db = QSqlDatabase::database(connectionName, false);
    if (!db.isOpen())
        return out;

    SpeciesIndex index;
    if (!index.load(connectionName))
        return out;

    QSqlQuery q(db);
    q.setForwardOnly(true);
    QVariantList binds;
    const QString where = photoFilterClause(filter, binds) + QStringLiteral(" AND ")
        + catalogue::RejectStore::notRejectedClause(QStringLiteral("c.id"));
    q.prepare(QStringLiteral("SELECT t.inat_id, c.id, c.latitude, c.longitude "
                             "FROM capture_match m JOIN capture c ON c.id = m.capture_id "
                             "JOIN taxon t ON t.id = m.taxon_id %1 "
                             "WHERE m.status IN ('auto', 'confirmed') AND %2")
                  .arg(filter.needsLocality() ? localityJoin() : QString(), where));
    for (const QVariant &v : std::as_const(binds))
        q.addBindValue(v);
    if (!q.exec())
        return out;
    QSet<QPair<qint64, int>> counted;   // a photo with two matches to one species counts once
    while (q.next()) {
        if (circle) {
            if (q.value(2).isNull() || q.value(3).isNull())
                continue;
            if (plan::distanceKm(circle->latitude, circle->longitude, q.value(2).toDouble(), q.value(3).toDouble())
                > circle->radiusKm)
                continue;
        }
        if (shape) {
            if (q.value(2).isNull() || q.value(3).isNull()
                || !geo::shapeContains(*shape, q.value(3).toDouble(), q.value(2).toDouble()))
                continue;
        }
        const qint64 species = index.speciesOf(q.value(0).toLongLong());
        if (species <= 0)
            continue;
        if (!counted.contains({species, q.value(1).toInt()})) {
            counted.insert({species, q.value(1).toInt()});
            ++out[species];
        }
    }
    return out;
}

} // namespace pl::coverage
