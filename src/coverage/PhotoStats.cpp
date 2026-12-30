#include "coverage/PhotoStats.h"

#include "catalogue/RejectStore.h"

#include "coverage/LifeList.h"

#include <QHash>
#include <QMap>
#include <QStringList>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QVariant>

#include <algorithm>

namespace pl::coverage {

QList<PhotoSighting> loadSightings(const QString &connectionName, int projectId, const PhotoFilter &filter,
                                   const QDate &today)
{
    QList<PhotoSighting> out;
    QSqlDatabase db = QSqlDatabase::database(connectionName, false);
    if (!db.isOpen() || projectId <= 0)
        return out;
    QSqlQuery q(db);
    q.setForwardOnly(true);
    QVariantList binds{projectId};
    const QString where = photoFilterClause(filter, binds, {}, today)
        + QStringLiteral(" AND ") + catalogue::RejectStore::notRejectedClause(QStringLiteral("c.id"));
    // A subspecies counts for its species: its parent, when that's a species.
    q.prepare(QStringLiteral(
                  "SELECT CASE WHEN t.rank = 'species' THEN t.inat_id ELSE COALESCE(p.inat_id, t.inat_id) END, "
                  "       c.id, c.captured_on, g.locality "
                  "FROM capture_match m JOIN capture c ON c.id = m.capture_id "
                  "JOIN taxon t ON t.id = m.taxon_id "
                  "JOIN project_taxon pt ON pt.taxon_id = m.taxon_id AND pt.project_id = ? "
                  "LEFT JOIN taxon p ON p.inat_id = t.parent_inat_id AND p.rank = 'species' %1 "
                  "WHERE m.status IN ('auto', 'confirmed') "
                  "  AND t.rank IN ('species', 'subspecies', 'variety', 'form', 'hybrid') AND %2")
                  .arg(localityJoin(), where));
    for (const QVariant &v : std::as_const(binds))
        q.addBindValue(v);
    if (!q.exec())
        return out;
    while (q.next()) {
        PhotoSighting s;
        s.speciesId = q.value(0).toLongLong();
        s.captureId = q.value(1).toInt();
        const QString on = q.value(2).toString();
        if (isUsableLifeListDate(on, today))
            s.day = on.left(10);
        s.locality = q.value(3).toString().trimmed();
        out << s;
    }
    return out;
}

QList<int> photoYears(const QString &connectionName, int projectId, const QDate &today)
{
    QList<int> out;
    QSqlDatabase db = QSqlDatabase::database(connectionName, false);
    if (!db.isOpen() || projectId <= 0)
        return out;
    QSqlQuery q(db);
    q.setForwardOnly(true);
    q.prepare(QStringLiteral(
        "SELECT DISTINCT SUBSTR(c.captured_on, 1, 4) "
        "FROM capture_match m JOIN capture c ON c.id = m.capture_id "
        "JOIN project_taxon pt ON pt.taxon_id = m.taxon_id AND pt.project_id = ? "
        "WHERE m.status IN ('auto', 'confirmed') AND LENGTH(c.captured_on) >= 10 "
        "  AND SUBSTR(c.captured_on, 1, 10) <= ? AND ")
        + catalogue::RejectStore::notRejectedClause(QStringLiteral("c.id")));
    q.addBindValue(projectId);
    q.addBindValue(today.toString(Qt::ISODate));
    if (!q.exec())
        return out;
    while (q.next()) {
        bool ok = false;
        const int year = q.value(0).toString().toInt(&ok);
        if (ok && year > 0)
            out << year;
    }
    std::sort(out.begin(), out.end(), std::greater<int>());
    return out;
}

namespace {
// Species and photos under one place, as sets while counting.
struct Tally
{
    QString key;
    QString name;
    PlaceCount::Level level = PlaceCount::Town;
    QSet<qint64> species;
    QSet<int> photos;
};

QString joined(const QStringList &parts)
{
    QStringList out;
    for (const QString &p : parts) {
        if (!p.isEmpty())
            out << p;
    }
    return out.join(QStringLiteral(", "));
}

void sortByCount(QList<PlaceCount> &list)
{
    std::sort(list.begin(), list.end(), [](const PlaceCount &a, const PlaceCount &b) {
        if (a.species != b.species)
            return a.species > b.species;
        return a.name.localeAwareCompare(b.name) < 0;
    });
    for (PlaceCount &p : list)
        sortByCount(p.children);
}
} // namespace

QStringList placeKeys(const QString &locality)
{
    const PlaceParts parts = placeParts(locality);
    QStringList keys;
    if (!parts.country.isEmpty())
        keys << parts.country;
    if (!parts.state.isEmpty())
        keys << joined({parts.state, parts.country});
    if (!parts.town.isEmpty())
        keys << joined({parts.town, parts.state, parts.country});
    return keys;
}

QList<PlaceCount> placeOutline(const QList<PhotoSighting> &sightings)
{
    // Up to three levels; each node's tally keyed by its filter key.
    QHash<QString, Tally> tallies;
    QHash<QString, QString> parentOf;   // key -> parent key ("" at the top)
    QList<QString> order;
    for (const PhotoSighting &s : sightings) {
        if (s.locality.isEmpty())
            continue;
        const PlaceParts parts = placeParts(s.locality);
        const QStringList names{parts.country, parts.state, parts.town};
        const PlaceCount::Level levels[] = {PlaceCount::Country, PlaceCount::State, PlaceCount::Town};
        QString parent;
        int k = 0;
        const QStringList keys = placeKeys(s.locality);
        for (int level = 0; level < 3; ++level) {
            if (names.at(level).isEmpty())
                continue;
            const QString key = keys.at(k++);
            auto it = tallies.find(key);
            if (it == tallies.end()) {
                it = tallies.insert(key, Tally{key, names.at(level), levels[level], {}, {}});
                parentOf.insert(key, parent);
                order << key;
            }
            it->species.insert(s.speciesId);
            it->photos.insert(s.captureId);
            parent = key;
        }
    }
    // Build children before parents: deepest keys first.
    QHash<QString, PlaceCount> built;
    std::sort(order.begin(), order.end(), [&](const QString &a, const QString &b) {
        return int(tallies.value(a).level) > int(tallies.value(b).level);
    });
    QHash<QString, QList<PlaceCount>> childrenOf;
    QList<PlaceCount> top;
    for (const QString &key : std::as_const(order)) {
        const Tally &t = tallies[key];
        PlaceCount p;
        p.key = t.key;
        p.name = t.name;
        p.level = t.level;
        p.species = int(t.species.size());
        p.photos = int(t.photos.size());
        p.children = childrenOf.take(key);
        const QString parent = parentOf.value(key);
        if (parent.isEmpty())
            top << p;
        else
            childrenOf[parent] << p;
    }
    sortByCount(top);
    return top;
}

QList<YearCount> yearCounts(const QList<PhotoSighting> &sightings, const QList<PhotoSighting> &allTime)
{
    // The first day each species was ever photographed.
    QHash<qint64, QString> firstEver;
    for (const PhotoSighting &s : allTime) {
        if (s.day.isEmpty())
            continue;
        auto it = firstEver.find(s.speciesId);
        if (it == firstEver.end() || s.day < *it)
            firstEver.insert(s.speciesId, s.day);
    }
    struct Sets
    {
        QSet<qint64> species, newSpecies;
        QSet<int> photos;
        QList<QSet<qint64>> monthSpecies = QList<QSet<qint64>>(12);
        QList<QSet<int>> monthPhotos = QList<QSet<int>>(12);
    };
    QMap<int, Sets> byYear;
    for (const PhotoSighting &s : sightings) {
        if (s.day.size() < 7)
            continue;
        const int year = s.day.left(4).toInt();
        const int month = s.day.mid(5, 2).toInt();
        Sets &y = byYear[year];
        y.species.insert(s.speciesId);
        y.photos.insert(s.captureId);
        if (firstEver.value(s.speciesId).left(4).toInt() == year)
            y.newSpecies.insert(s.speciesId);
        if (month >= 1 && month <= 12) {
            y.monthSpecies[month - 1].insert(s.speciesId);
            y.monthPhotos[month - 1].insert(s.captureId);
        }
    }
    QList<YearCount> out;
    for (auto it = byYear.cbegin(); it != byYear.cend(); ++it) {
        YearCount y;
        y.year = it.key();
        y.species = int(it->species.size());
        y.photos = int(it->photos.size());
        y.newSpecies = int(it->newSpecies.size());
        for (int m = 0; m < 12; ++m) {
            y.monthSpecies[m] = int(it->monthSpecies.at(m).size());
            y.monthPhotos[m] = int(it->monthPhotos.at(m).size());
        }
        out << y;
    }
    return out;
}

PhotoTotals photoTotals(const QList<PhotoSighting> &sightings)
{
    QSet<qint64> species, withoutPlace;
    QSet<int> photos, photosWithoutPlace;
    for (const PhotoSighting &s : sightings) {
        species.insert(s.speciesId);
        photos.insert(s.captureId);
        if (s.locality.isEmpty()) {
            withoutPlace.insert(s.speciesId);
            photosWithoutPlace.insert(s.captureId);
        }
    }
    return {int(species.size()), int(photos.size()), int(withoutPlace.size()), int(photosWithoutPlace.size())};
}

} // namespace pl::coverage
