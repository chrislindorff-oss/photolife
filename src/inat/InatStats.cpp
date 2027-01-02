#include "inat/InatStats.h"

#include "coverage/SpeciesIndex.h"
#include "taxonomy/LifeGroups.h"

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QVariant>

#include <algorithm>

namespace pl::inat {

namespace {
// The scientific name from "Kangaroo Fern · Microsorum pustulatum pustulatum".
QString scientificName(const QString &kept)
{
    const qsizetype at = kept.lastIndexOf(QStringLiteral(" · "));
    return at < 0 ? kept.trimmed() : kept.mid(at + 3).trimmed();
}
QString commonName(const QString &kept)
{
    const qsizetype at = kept.lastIndexOf(QStringLiteral(" · "));
    return at < 0 ? QString() : kept.left(at).trimmed();
}
QStringList nameWords(const QString &name)
{
    static const QStringList marks = {QStringLiteral("×"), QStringLiteral("x"), QStringLiteral("ssp."),
                                      QStringLiteral("subsp."), QStringLiteral("var."), QStringLiteral("f.")};
    QStringList words = name.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    words.removeIf([](const QString &w) { return marks.contains(w); });
    return words;
}
} // namespace

qint64 observedSpeciesId(qint64 taxonId, const QList<qint64> &ancestorIds, const QString &name,
                         const coverage::SpeciesIndex &index, int knownRankLevel)
{
    if (taxonId <= 0 || knownRankLevel > 10)
        return 0;
    // Known, and its species is too.
    if (const qint64 id = index.speciesOf(taxonId); id > 0 && index.entry(id).level >= 10)
        return id;
    // Below a species the catalogue knows.
    for (auto it = ancestorIds.crbegin(); it != ancestorIds.crend(); ++it)
        if (*it != taxonId && index.contains(*it))
            return index.speciesOf(*it);
    const bool below = knownRankLevel > 0 ? knownRankLevel < 10 : nameWords(name).size() >= 3;
    if (!below)
        return knownRankLevel == 10 || nameWords(name).size() == 2 ? taxonId : 0;
    for (auto it = ancestorIds.crbegin(); it != ancestorIds.crend(); ++it)
        if (*it != taxonId)
            return *it;   // the one straight above it
    return taxonId;
}

ObservedSpecies loadObserved(const QString &connectionName, const QString &login,
                             const coverage::SpeciesIndex &index)
{
    ObservedSpecies out;
    out.login = login;
    if (login.isEmpty())
        return out;
    QSqlQuery q(QSqlDatabase::database(connectionName, false));
    q.setForwardOnly(true);
    q.prepare(QStringLiteral("SELECT o.taxon_inat_id, o.taxon_ancestor_ids, o.taxon_name, o.observed_on, o.fetched_at, "
                             "t.rank_level FROM inat_my_observation o "
                             "LEFT JOIN taxon t ON t.inat_id = o.taxon_inat_id WHERE o.login = ?"));
    q.addBindValue(login);
    if (!q.exec())
        return out;
    QString newest;
    while (q.next()) {
        const qint64 taxon = q.value(0).toLongLong();
        QList<qint64> ancestors;
        for (const QString &a : q.value(1).toString().split(QLatin1Char(','), Qt::SkipEmptyParts))
            ancestors << a.toLongLong();
        const QString kept = q.value(2).toString();
        ObservedSpecies::Row row;
        row.day = q.value(3).toString().left(10);
        row.speciesId = observedSpeciesId(taxon, ancestors, scientificName(kept), index, q.value(5).toInt());
        newest = std::max(newest, q.value(4).toString());
        if (row.speciesId > 0 && !out.species.contains(row.speciesId)) {
            coverage::LibrarySpecies s;
            if (index.contains(row.speciesId)) {
                const auto e = index.entry(row.speciesId);
                s.name = e.name;
                s.commonName = e.commonName;
            } else {
                // Not stored: named by the observation (a subspecies' first two words).
                s.name = scientificName(kept);
                if (row.speciesId == taxon)
                    s.commonName = commonName(kept);
                else
                    s.name = nameWords(s.name).mid(0, 2).join(QLatin1Char(' '));
            }
            s.group = taxonomy::lifeGroupOf(taxon, ancestors);
            out.species.insert(row.speciesId, s);
        }
        out.rows << row;
    }
    out.readAt = QDateTime::fromString(newest, Qt::ISODateWithMs);
    return out;
}

LibraryVsInat compareWithObserved(const coverage::LibraryData &library, const ObservedSpecies &observed, int year)
{
    LibraryVsInat out;
    const auto inYear = [year](const QString &day) {
        return year == 0 || (day.size() >= 4 && QStringView(day).left(4).toInt() == year);
    };
    for (const ObservedSpecies::Row &row : observed.rows) {
        if (!inYear(row.day))
            continue;
        if (row.speciesId <= 0) {
            ++out.observationsAboveSpecies;
            continue;
        }
        ++out.observationsCounted;
        ++out.observations[row.speciesId];
    }
    coverage::SpeciesQuery query;
    query.year = year;
    const QHash<qint64, int> photographed = coverage::speciesFor(library, query);

    QHash<qint64, SpeciesSplit> groups;
    for (auto it = photographed.cbegin(); it != photographed.cend(); ++it) {
        const qint64 group = library.species.value(it.key()).group;
        const bool both = out.observations.contains(it.key());
        (both ? out.all.both : out.all.onlyPhotos) << it.key();
        (both ? groups[group].both : groups[group].onlyPhotos) << it.key();
    }
    for (auto it = out.observations.cbegin(); it != out.observations.cend(); ++it) {
        if (photographed.contains(it.key()))
            continue;
        out.all.onlyInat << it.key();
        groups[observed.species.value(it.key()).group].onlyInat << it.key();
    }
    for (auto it = groups.begin(); it != groups.end(); ++it) {
        it->group = it.key();
        out.groups << *it;
    }
    const auto size = [](const SpeciesSplit &s) { return s.onlyPhotos.size() + s.both.size() + s.onlyInat.size(); };
    std::sort(out.groups.begin(), out.groups.end(), [&](const SpeciesSplit &a, const SpeciesSplit &b) {
        if ((a.group == 0) != (b.group == 0))
            return b.group == 0;
        if (size(a) != size(b))
            return size(a) > size(b);
        return a.group < b.group;
    });
    return out;
}

} // namespace pl::inat
