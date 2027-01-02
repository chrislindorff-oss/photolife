#include "coverage/LibraryStats.h"

#include "catalogue/RejectStore.h"
#include "coverage/LifeList.h"
#include "coverage/PhotoFilter.h"
#include "coverage/SpeciesIndex.h"
#include "taxonomy/LifeGroups.h"

#include <QMap>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QVariant>

#include <algorithm>

namespace pl::coverage {

LibraryData loadLibrary(const QString &connectionName, const SpeciesIndex &index, const QDate &today)
{
    LibraryData data;
    data.today = today;
    QSqlDatabase db = QSqlDatabase::database(connectionName, false);
    if (!db.isOpen())
        return data;
    const QString kept = catalogue::RejectStore::notRejectedClause(QStringLiteral("c.id"));

    {
        QSqlQuery q(db);
        q.setForwardOnly(true);
        if (!q.exec(QStringLiteral("SELECT capture_id FROM best_shot")))
            return data;
        while (q.next())
            data.bestShots.insert(q.value(0).toInt());
    }
    QHash<int, int> rowOf;   // capture -> its place in `photos`
    {
        QSqlQuery q(db);
        q.setForwardOnly(true);
        if (!q.exec(QStringLiteral("SELECT c.id, c.captured_on, g.locality FROM capture c %1 WHERE %2")
                        .arg(localityJoin(), kept)))
            return data;
        while (q.next()) {
            LibraryPhoto p;
            p.id = q.value(0).toInt();
            if (rowOf.contains(p.id))
                continue;
            const QString on = q.value(1).toString();
            if (isUsableLifeListDate(on, today))
                p.day = on.left(10);
            p.locality = q.value(2).toString().trimmed();
            p.best = data.bestShots.contains(p.id);
            rowOf.insert(p.id, int(data.photos.size()));
            data.photos << p;
        }
    }
    {
        QSqlQuery q(db);
        q.setForwardOnly(true);
        if (!q.exec(QStringLiteral("SELECT t.inat_id, m.capture_id FROM capture_match m "
                                   "JOIN taxon t ON t.id = m.taxon_id WHERE m.status IN ('auto', 'confirmed')")))
            return data;
        QSet<QPair<qint64, int>> counted;   // a photo with two names of one species counts once
        while (q.next()) {
            const int capture = q.value(1).toInt();
            const auto row = rowOf.constFind(capture);
            const qint64 species = index.speciesOf(q.value(0).toLongLong());
            if (row == rowOf.constEnd() || species <= 0 || counted.contains({species, capture}))
                continue;
            counted.insert({species, capture});
            const LibraryPhoto &p = data.photos.at(*row);
            data.sightings.append({species, capture, p.day, p.locality});
            auto it = data.species.find(species);
            if (it == data.species.end()) {
                const SpeciesIndex::Entry e = index.entry(species);
                it = data.species.insert(
                    species, {e.name, e.commonName, taxonomy::lifeGroupOf(species, e.ancestry), QString()});
            }
            if (!p.day.isEmpty() && (it->firstDay.isEmpty() || p.day < it->firstDay))
                it->firstDay = p.day;
        }
    }
    data.ok = true;
    return data;
}

namespace {
bool inYear(const QString &day, int year)
{
    return year == 0 || (day.size() >= 4 && QStringView(day).left(4).toInt() == year);
}

void flatten(const QList<PlaceCount> &places, const QString &within, LibraryStats &out)
{
    for (const PlaceCount &p : places) {
        const PlaceTotal total{p.key, p.name, within, p.species, p.photos};
        const bool hasStates = std::any_of(p.children.cbegin(), p.children.cend(),
                                           [](const PlaceCount &c) { return c.level == PlaceCount::State; });
        if (p.level == PlaceCount::Town)
            out.townList << total;
        else if (p.level == PlaceCount::State || !hasStates)
            out.regions << total;
        flatten(p.children, p.key, out);
    }
}

void sortPlaces(QList<PlaceTotal> &places)
{
    std::sort(places.begin(), places.end(), [](const PlaceTotal &a, const PlaceTotal &b) {
        if (a.species != b.species)
            return a.species > b.species;
        if (a.photos != b.photos)
            return a.photos > b.photos;
        return a.key.localeAwareCompare(b.key) < 0;
    });
}
} // namespace

QList<int> libraryYears(const LibraryData &data)
{
    QSet<int> years;
    for (const LibraryPhoto &p : data.photos)
        if (!p.day.isEmpty())
            years.insert(QStringView(p.day).left(4).toInt());
    QList<int> out(years.cbegin(), years.cend());
    std::sort(out.begin(), out.end(), std::greater<int>());
    return out;
}

LibraryStats libraryStats(const LibraryData &data, int year, int topCount)
{
    LibraryStats out;
    out.year = year;

    // --- the photos, named or not -------------------------------------------
    QSet<QString> towns;
    QMap<QString, int> photosByDay, photosByMonth;
    QMap<int, int> photosByPeriod;
    for (const LibraryPhoto &p : data.photos) {
        if (!inYear(p.day, year))
            continue;
        ++out.photos;
        if (p.locality.isEmpty()) {
            ++out.photosWithoutPlace;
        } else if (!placeParts(p.locality).town.isEmpty()) {
            towns.insert(p.locality);
        }
        if (p.day.isEmpty()) {
            ++out.undatedPhotos;
            continue;
        }
        ++photosByDay[p.day];
        ++photosByMonth[p.day.left(7)];
        ++photosByPeriod[year == 0 ? p.day.left(4).toInt() : p.day.mid(5, 2).toInt()];
    }
    out.towns = int(towns.size());

    // --- the species ---------------------------------------------------------
    QList<PhotoSighting> here;
    QHash<qint64, int> photosOf;
    QHash<qint64, TopSpecies> best;
    QHash<qint64, QString> bestKey;
    QSet<int> named;
    QHash<qint64, QSet<int>> groupPhotos;
    QHash<QString, QSet<qint64>> speciesByDay;
    QMap<int, QSet<qint64>> speciesByPeriod;
    for (const PhotoSighting &s : data.sightings) {
        if (!inYear(s.day, year))
            continue;
        here << s;
        named.insert(s.captureId);
        ++photosOf[s.speciesId];
        groupPhotos[data.species.value(s.speciesId).group].insert(s.captureId);
        // The newest best shot, or the newest photo.
        const QString key = (data.bestShots.contains(s.captureId) ? QLatin1Char('1') : QLatin1Char('0')) + s.day
            + QStringLiteral("/%1").arg(s.captureId, 12, 10, QLatin1Char('0'));
        if (key > bestKey.value(s.speciesId)) {
            bestKey.insert(s.speciesId, key);
            best[s.speciesId].captureId = s.captureId;
        }
        if (s.day.isEmpty())
            continue;
        speciesByDay[s.day].insert(s.speciesId);
        speciesByPeriod[year == 0 ? s.day.left(4).toInt() : s.day.mid(5, 2).toInt()].insert(s.speciesId);
    }
    out.namedPhotos = int(named.size());
    out.species = int(photosOf.size());

    QHash<qint64, int> groupSpecies;
    for (auto it = photosOf.cbegin(); it != photosOf.cend(); ++it) {
        ++groupSpecies[data.species.value(it.key()).group];
        TopSpecies &t = best[it.key()];
        t.speciesId = it.key();
        t.photos = it.value();
        out.top << t;
    }
    std::sort(out.top.begin(), out.top.end(), [&](const TopSpecies &a, const TopSpecies &b) {
        if (a.photos != b.photos)
            return a.photos > b.photos;
        return data.species.value(a.speciesId).name < data.species.value(b.speciesId).name;
    });
    out.top = out.top.mid(0, topCount);

    for (auto it = groupSpecies.cbegin(); it != groupSpecies.cend(); ++it)
        out.groups.append({it.key(), it.value(), int(groupPhotos.value(it.key()).size())});
    std::sort(out.groups.begin(), out.groups.end(), [](const GroupCount &a, const GroupCount &b) {
        if ((a.group == 0) != (b.group == 0))
            return b.group == 0;
        if (a.species != b.species)
            return a.species > b.species;
        return a.group < b.group;
    });

    // --- over time -----------------------------------------------------------
    QMap<int, int> newByPeriod;
    const QList<int> years = libraryYears(data);
    out.newSpeciesYear = year > 0 ? year : years.value(0);
    for (const LibrarySpecies &s : data.species) {
        if (s.firstDay.isEmpty())
            continue;
        const int firstYear = s.firstDay.left(4).toInt();
        if (firstYear == out.newSpeciesYear)
            ++out.newSpecies;
        if (year == 0)
            ++newByPeriod[firstYear];
        else if (firstYear == year)
            ++newByPeriod[s.firstDay.mid(5, 2).toInt()];
    }
    const int from = year > 0 ? 1 : years.isEmpty() ? 0 : years.last();
    const int to = year > 0 ? 12 : years.isEmpty() ? -1 : years.first();
    for (int n = from; n <= to; ++n)
        out.periods.append({n, int(speciesByPeriod.value(n).size()), newByPeriod.value(n), photosByPeriod.value(n)});

    // --- records: the newest wins a tie --------------------------------------
    for (auto it = speciesByDay.cbegin(); it != speciesByDay.cend(); ++it) {
        const int n = int(it->size());
        if (n > out.bestDaySpecies || (n == out.bestDaySpecies && it.key() > out.bestDay)) {
            out.bestDaySpecies = n;
            out.bestDay = it.key();
        }
    }
    for (auto it = photosByMonth.cbegin(); it != photosByMonth.cend(); ++it) {
        if (it.value() >= out.busiestMonthPhotos) {
            out.busiestMonthPhotos = it.value();
            out.busiestMonth = it.key();
        }
    }
    QDate previous, start;
    for (auto it = photosByDay.cbegin(); it != photosByDay.cend(); ++it) {
        const QDate day = QDate::fromString(it.key(), Qt::ISODate);
        if (!day.isValid())
            continue;
        if (!previous.isValid() || previous.addDays(1) != day)
            start = day;
        previous = day;
        const int run = int(start.daysTo(day)) + 1;
        if (run >= out.longestRun) {
            out.longestRun = run;
            out.longestRunFrom = start.toString(Qt::ISODate);
            out.longestRunTo = it.key();
        }
    }

    // --- places --------------------------------------------------------------
    flatten(placeOutline(here), QString(), out);
    sortPlaces(out.regions);
    sortPlaces(out.townList);
    return out;
}

QHash<qint64, int> speciesFor(const LibraryData &data, const SpeciesQuery &query)
{
    QHash<qint64, int> out;
    for (const PhotoSighting &s : data.sightings) {
        if (!inYear(s.day, query.year))
            continue;
        const LibrarySpecies &species = *data.species.constFind(s.speciesId);
        if (query.group && species.group != *query.group)
            continue;
        if (query.onlyNew && (species.firstDay.isEmpty() || !inYear(species.firstDay, query.year)))
            continue;
        if (!query.placeKey.isEmpty() && !placeKeys(s.locality).contains(query.placeKey))
            continue;
        ++out[s.speciesId];
    }
    return out;
}

QHash<int, PhotoPreview> photoPreviews(const QString &connectionName, const QList<int> &captureIds)
{
    QHash<int, PhotoPreview> out;
    QSqlDatabase db = QSqlDatabase::database(connectionName, false);
    for (int id : captureIds) {
        QSqlQuery q(db);
        q.prepare(QStringLiteral("SELECT path, content_hash FROM rendition WHERE capture_id = ? "
                                 "ORDER BY (kind = 'raw'), id LIMIT 1"));
        q.addBindValue(id);
        if (q.exec() && q.next())
            out.insert(id, {q.value(0).toString(), q.value(1).toString()});
    }
    return out;
}

} // namespace pl::coverage
