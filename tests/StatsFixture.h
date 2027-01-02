#pragma once

// A small made-up library for the Stats tests: a few species with photos on
// known days at known places, in a catalogue file (the page reads it on a
// connection of its own).

#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QString>
#include <QtTest>

namespace statsfixture {

constexpr qint64 kFlame = 12936, kScarlet = 12937, kScarletEast = 129370, kOrchid = 83357, kFern = 52000;

inline void exec(const QString &connection, const QString &sql)
{
    QSqlQuery q(QSqlDatabase::database(connection));
    QVERIFY2(q.exec(sql), qPrintable(q.lastError().text() + QStringLiteral(": ") + sql));
}

inline void taxon(const QString &conn, int id, qint64 inat, qint64 parent, const char *rank, int level,
                  const char *name, const char *common, const char *ancestry)
{
    exec(conn, QStringLiteral("INSERT INTO taxon (id, inat_id, parent_inat_id, rank, rank_level, name, common_name, ancestry, "
                              "is_active, fetched_at) VALUES (%1, %2, %3, '%4', %5, '%6', '%7', '%8', 1, '2027-01-01')")
                   .arg(id).arg(inat).arg(parent).arg(QLatin1String(rank)).arg(level)
                   .arg(QLatin1String(name), QLatin1String(common), QLatin1String(ancestry)));
}

// `day` and `place` may be empty; `taxon` 0: not named.
inline void photo(const QString &conn, int id, const char *day, const char *place, int taxon,
                  const char *status = "confirmed")
{
    const QString on = QLatin1String(day), where = QLatin1String(place);
    const QString lat = where.isEmpty() ? QStringLiteral("NULL") : QString::number(-30 - id * 0.01, 'f', 3);
    const QString lng = where.isEmpty() ? QStringLiteral("NULL") : QString::number(140 + id * 0.01, 'f', 3);
    exec(conn, QStringLiteral("INSERT INTO capture (id, folder_id, base_name, captured_on, first_seen, last_seen, latitude, "
                              "longitude) VALUES (%1, 1, 'photo%1', %2, '2027-01-01', '2027-01-01', %3, %4)")
                   .arg(id).arg(on.isEmpty() ? QStringLiteral("NULL") : QLatin1Char('\'') + on + QLatin1Char('\''), lat, lng));
    if (!where.isEmpty())
        exec(conn, QStringLiteral("INSERT INTO geocode_cache (lat_round, lon_round, locality, fetched_at) "
                                  "VALUES (%1, %2, '%3', '2027-01-01')").arg(lat, lng, where));
    if (taxon > 0)
        exec(conn, QStringLiteral("INSERT INTO capture_match (capture_id, taxon_id, matched_rank, method, confidence, status) "
                                  "VALUES (%1, %2, 'species', 'folder', 1.0, '%3')")
                       .arg(id).arg(taxon).arg(QLatin1String(status)));
}

inline void observation(const QString &conn, int id, qint64 taxon, const char *ancestors, const char *name,
                        const char *day)
{
    exec(conn, QStringLiteral("INSERT INTO inat_my_observation (id, login, taxon_inat_id, taxon_ancestor_ids, taxon_name, "
                              "observed_on, fetched_at) VALUES (%1, 'someone', %2, '%3', '%4', '%5', "
                              "'2026-12-28T07:00:50.327Z')")
                   .arg(id).arg(taxon).arg(QLatin1String(ancestors), QString::fromUtf8(name), QLatin1String(day)));
}

// Photographed: Flame Robin (3), Scarlet Robin (2, one as its eastern
// subspecies), an orchid (2). Not counted: a rejected one, a guess.
inline void fill(const QString &conn)
{
    exec(conn, QStringLiteral("INSERT INTO folder (id, path, name, depth) VALUES (1, '/made-up', 'made-up', 0)"));
    taxon(conn, 1, kFlame, 7000, "species", 10, "Petroica phoenicea", "Flame Robin", "48460/1/2/3/7000");
    taxon(conn, 2, kScarlet, 7000, "species", 10, "Petroica boodang", "Scarlet Robin", "48460/1/2/3/7000");
    taxon(conn, 3, kScarletEast, kScarlet, "subspecies", 5, "Petroica boodang boodang", "Eastern Scarlet Robin",
          "48460/1/2/3/7000/12937");
    taxon(conn, 4, kOrchid, 83358, "species", 10, "Glossodia major", "Waxlip Orchid", "48460/47126/83358");
    taxon(conn, 5, 7000, 3, "genus", 20, "Petroica", "Robins", "48460/1/2/3");
    photo(conn, 1, "2024-06-01T09:00:00", "Woodend, Victoria, Australia", 1);
    photo(conn, 2, "2024-06-02", "Woodend, Victoria, Australia", 1);
    photo(conn, 3, "2025-09-10", "Halls Gap, Victoria, Australia", 1, "auto");
    photo(conn, 4, "2025-09-10", "Halls Gap, Victoria, Australia", 3);   // the subspecies
    photo(conn, 5, "2026-03-01", "Hobart, Tasmania, Australia", 2);
    photo(conn, 6, "2025-09-11", "Halls Gap, Victoria, Australia", 4);
    photo(conn, 7, "", "", 4);                                           // undated, no place
    photo(conn, 8, "2025-09-12", "", 0);                                 // no name
    photo(conn, 9, "2025-09-13", "", 5);                                 // only a genus
    photo(conn, 10, "2026-03-02", "", 4, "pending");                     // a guess
    photo(conn, 11, "2026-03-03", "", 4);                                // rejected
    exec(conn, QStringLiteral("INSERT INTO rejected_capture (capture_id, created_at) VALUES (11, '2027-01-01')"));
    exec(conn, QStringLiteral("INSERT INTO best_shot (capture_id) VALUES (1)"));
}

// On iNaturalist: Flame Robin twice, the eastern Scarlet Robin, a fern not
// photographed, a genus and one with no name.
inline void fillObservations(const QString &conn)
{
    observation(conn, 101, kFlame, "48460,1,2,3,7000", "Flame Robin · Petroica phoenicea", "2024-06-01");
    observation(conn, 102, kFlame, "48460,1,2,3,7000", "Flame Robin · Petroica phoenicea", "2025-01-01");
    observation(conn, 103, kScarletEast, "48460,1,2,3,7000,12937", "Petroica boodang boodang", "2025-09-10");
    observation(conn, 104, 52001, "48460,47126,51000,52000", "Kangaroo Fern · Microsorum pustulatum pustulatum",
                "2025-10-01");
    observation(conn, 105, 7000, "48460,1,2,3", "Robins · Petroica", "2025-10-02");
    observation(conn, 106, 0, "", "", "2025-10-03");
}

} // namespace statsfixture
