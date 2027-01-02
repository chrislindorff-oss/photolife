#include "plan/EbirdSightings.h"

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStringList>
#include <QVariant>

#include <functional>

namespace pl::plan {
namespace {
constexpr int kChunk = 400;   // values in one query

// Runs `sql` (with %1 for the list) over `values`, a chunk at a time.
void each(const QString &connectionName, const QString &sql, const QStringList &values,
          const std::function<void(const QSqlQuery &)> &row)
{
    QSqlDatabase db = QSqlDatabase::database(connectionName, false);
    if (!db.isOpen())
        return;
    for (qsizetype at = 0; at < values.size(); at += kChunk) {
        const QStringList chunk = values.mid(at, kChunk);
        QSqlQuery q(db);
        q.setForwardOnly(true);
        q.prepare(sql.arg(QStringList(chunk.size(), QStringLiteral("?")).join(QLatin1Char(','))));
        for (const QString &v : chunk)
            q.addBindValue(v);
        if (q.exec())
            while (q.next())
                row(q);
    }
}

QStringList ancestorsIn(const QString &ancestry)
{
    return ancestry.split(QLatin1Char('/'));
}
} // namespace

std::optional<bool> hasBirds(const QString &connectionName, qint64 root)
{
    // Birds themselves, and what they're in: all life, animals, chordates, vertebrates.
    for (qint64 id : {qint64(0), kBirds, qint64(48460), qint64(1), qint64(2), qint64(355675)})
        if (root == id)
            return true;
    QSqlQuery q(QSqlDatabase::database(connectionName, false));
    q.prepare(QStringLiteral("SELECT ancestry FROM taxon WHERE inat_id = ?"));
    q.addBindValue(root);
    if (q.exec() && q.next() && !q.value(0).toString().isEmpty())
        return ancestorsIn(q.value(0).toString()).contains(QString::number(kBirds));
    return std::nullopt;
}

bool checksEbirdItself(const TripPlan &trip, const QDate &today)
{
    if (!trip.from.isValid())
        return false;
    const QDate to = trip.to.isValid() ? trip.to : trip.from;
    return to >= today && trip.from <= today.addDays(net::EbirdClient::kDaysBack);
}

QHash<QString, EbirdSighting> ebirdSightings(const EbirdNames &names, const QList<net::EbirdReport> &recent,
                                             const QList<net::EbirdReport> &rare, double latitude, double longitude)
{
    QHash<QString, EbirdSighting> out;
    auto take = [&](const net::EbirdReport &r, bool notable) {
        const QString code = names.speciesCode(r.code, r.scientificName);
        if (code.isEmpty())
            return;
        const bool had = out.contains(code);
        EbirdSighting &s = out[code];
        if (!had || r.when > s.last.when) {
            s.last = r;
            s.km = distanceKm(latitude, longitude, r.latitude, r.longitude);
        }
        if (notable) {
            s.confirmed = r.confirmed || (s.rare && s.confirmed);
            s.rare = true;
        }
    };
    for (const net::EbirdReport &r : recent)
        take(r, false);
    for (const net::EbirdReport &r : rare)
        take(r, true);
    return out;
}

QHash<qint64, QString> ebirdCodes(const QString &connectionName, const EbirdNames &names,
                                  const QList<taxonomy::Taxon> &birds)
{
    QHash<qint64, QString> out;
    QStringList left;
    for (const taxonomy::Taxon &t : birds) {
        QString code = names.codeForScientific(t.name);
        if (code.isEmpty())
            code = names.codeForScientific(t.name.section(QLatin1Char(' '), 0, 1));
        if (code.isEmpty())
            code = names.codeForCommon(t.commonName);
        if (code.isEmpty())
            left << QString::number(t.inatId);
        else
            out.insert(t.inatId, code);
    }
    // The ids are numbers of our own: no quoting needed, and Postgres wants them as such.
    for (qsizetype at = 0; at < left.size(); at += kChunk) {
        QSqlQuery q(QSqlDatabase::database(connectionName, false));
        q.setForwardOnly(true);
        if (!q.exec(QStringLiteral("SELECT t.inat_id, n.name FROM taxon_name n JOIN taxon t ON t.id = n.taxon_id "
                                   "WHERE t.inat_id IN (%1)")
                        .arg(left.mid(at, kChunk).join(QLatin1Char(',')))))
            continue;
        while (q.next()) {
            const QString name = q.value(1).toString();
            QString code = names.codeForScientific(name);
            if (code.isEmpty())
                code = names.codeForCommon(name);
            if (!code.isEmpty())
                out.insert(q.value(0).toLongLong(), code);
        }
    }
    return out;
}

QHash<QString, KnownBird> knownBirds(const QString &connectionName, const EbirdNames &names, const QSet<QString> &codes)
{
    QHash<QString, KnownBird> out;
    // By one kind of name at a time, for those still not found.
    auto look = [&](const QString &sql, bool scientific) {
        QHash<QString, QString> wanted;   // name -> code
        for (const QString &code : codes) {
            const auto n = out.contains(code) ? std::nullopt : names.namesOf(code);
            if (const QString name = n ? (scientific ? n->scientific : n->common) : QString(); !name.isEmpty())
                wanted.insert(name, code);
        }
        each(connectionName, sql, wanted.keys(), [&](const QSqlQuery &q) {
            const QString code = wanted.value(q.value(0).toString());
            const QString ancestry = q.value(4).toString();
            if (!code.isEmpty() && !out.contains(code) && ancestorsIn(ancestry).contains(QString::number(kBirds)))
                out.insert(code, {q.value(1).toLongLong(), q.value(2).toString(), q.value(3).toString(), ancestry});
        });
    };
    const QString fields = QStringLiteral("t.inat_id, t.name, t.common_name, t.ancestry");
    look(QStringLiteral("SELECT t.name, %1 FROM taxon t WHERE t.rank = 'species' AND t.name IN (%2)").arg(fields, QStringLiteral("%1")), true);
    look(QStringLiteral("SELECT t.common_name, %1 FROM taxon t WHERE t.rank = 'species' AND t.common_name IN (%2)")
             .arg(fields, QStringLiteral("%1")), false);
    const QString other = QStringLiteral("SELECT n.name, %1 FROM taxon_name n JOIN taxon t ON t.id = n.taxon_id "
                                         "WHERE t.rank = 'species' AND n.name IN (%2)")
                              .arg(fields, QStringLiteral("%1"));
    look(other, true);
    look(other, false);
    return out;
}

} // namespace pl::plan
