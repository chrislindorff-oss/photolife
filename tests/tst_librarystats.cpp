// The Stats page's counts: the whole library, a species once, by group, year
// and place; rejects and guesses left out.

#include "StatsFixture.h"

#include "coverage/LibraryStats.h"
#include "coverage/Photographed.h"
#include "coverage/SpeciesIndex.h"
#include "db/Database.h"
#include "taxonomy/LifeGroups.h"

using namespace pl;
using namespace pl::coverage;
using namespace statsfixture;

class TstLibraryStats : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<Database> m_db;
    LibraryData m_data;

private slots:
    void initTestCase()
    {
        m_db = std::make_unique<Database>();
        QVERIFY(m_db->open(QStringLiteral(":memory:")));
        fill(m_db->connectionName());
        SpeciesIndex index;
        QVERIFY(index.load(m_db->connectionName(), true));
        m_data = loadLibrary(m_db->connectionName(), index, QDate(2027, 1, 2));
        QVERIFY(m_data.ok);
    }

    void countsEverythingOnce()
    {
        const LibraryStats s = libraryStats(m_data);
        QCOMPARE(s.photos, 10);        // the reject isn't one
        QCOMPARE(s.namedPhotos, 7);    // not the unnamed, the genus or the guess
        QCOMPARE(s.species, 3);        // the subspecies counts for its species
        QCOMPARE(s.undatedPhotos, 1);
        QCOMPARE(s.photosWithoutPlace, 4);
        QCOMPARE(s.towns, 3);
    }

    void agreesWithTheTripPlanner()
    {
        QCOMPARE(speciesFor(m_data, {}), photographedSpecies(m_db->connectionName()));
        SpeciesQuery q;
        q.year = 2025;
        PhotoFilter f;
        f.from = QDate(2025, 1, 1);
        f.to = QDate(2025, 12, 31);
        QCOMPARE(speciesFor(m_data, q), photographedSpecies(m_db->connectionName(), f));
    }

    void groupsAddUp()
    {
        const LibraryStats s = libraryStats(m_data);
        QCOMPARE(s.groups.size(), 2);
        QCOMPARE(s.groups.at(0).group, qint64(3));   // birds: the most species
        QCOMPARE(s.groups.at(0).species, 2);
        QCOMPARE(s.groups.at(0).photos, 5);
        QCOMPARE(s.groups.at(1).group, qint64(47126));
        QCOMPARE(s.groups.at(1).species, 1);
        int species = 0;
        for (const GroupCount &g : s.groups)
            species += g.species;
        QCOMPARE(species, s.species);
        QCOMPARE(taxonomy::lifeGroupName(0), QStringLiteral("Other"));
    }

    void yearsAndNewSpecies()
    {
        const LibraryStats s = libraryStats(m_data);
        QCOMPARE(s.periods.size(), 3);   // 2024, 2025, 2026
        QCOMPARE(s.periods.at(0).number, 2024);
        QCOMPARE(s.periods.at(0).newSpecies, 1);
        QCOMPARE(s.periods.at(1).species, 3);
        QCOMPARE(s.periods.at(1).newSpecies, 2);
        QCOMPARE(s.periods.at(1).photos, 5);
        QCOMPARE(s.periods.at(2).newSpecies, 0);
        QCOMPARE(s.newSpeciesYear, 2026);   // nothing yet in 2027: the newest with photos
        QCOMPARE(libraryYears(m_data), (QList<int>{2026, 2025, 2024}));
    }

    void oneYear()
    {
        const LibraryStats s = libraryStats(m_data, 2025);
        QCOMPARE(s.photos, 5);
        QCOMPARE(s.species, 3);
        QCOMPARE(s.newSpecies, 2);
        QCOMPARE(s.undatedPhotos, 0);
        QCOMPARE(s.periods.size(), 12);
        QCOMPARE(s.periods.at(8).species, 3);
        QCOMPARE(s.periods.at(8).newSpecies, 2);
        QCOMPARE(s.periods.at(0).photos, 0);
        SpeciesQuery q;
        q.year = 2025;
        q.onlyNew = true;
        QList<qint64> fresh = speciesFor(m_data, q).keys();
        std::sort(fresh.begin(), fresh.end());
        QCOMPARE(fresh, (QList<qint64>{kScarlet, kOrchid}));
    }

    void records()
    {
        const LibraryStats s = libraryStats(m_data);
        QCOMPARE(s.bestDay, QStringLiteral("2025-09-10"));
        QCOMPARE(s.bestDaySpecies, 2);
        QCOMPARE(s.busiestMonth, QStringLiteral("2025-09"));
        QCOMPARE(s.busiestMonthPhotos, 5);
        QCOMPARE(s.longestRun, 4);
        QCOMPARE(s.longestRunFrom, QStringLiteral("2025-09-10"));
        QCOMPARE(s.longestRunTo, QStringLiteral("2025-09-13"));
    }

    void mostPhotographedShowsTheBestShot()
    {
        const LibraryStats s = libraryStats(m_data, 0, 2);
        QCOMPARE(s.top.size(), 2);
        QCOMPARE(s.top.at(0).speciesId, kFlame);
        QCOMPARE(s.top.at(0).photos, 3);
        QCOMPARE(s.top.at(0).captureId, 1);   // starred, though not the newest
        QCOMPARE(libraryStats(m_data, 2025).top.at(0).photos, 1);
    }

    void places()
    {
        const LibraryStats s = libraryStats(m_data);
        QCOMPARE(s.regions.size(), 2);   // states, not the country over them
        QCOMPARE(s.regions.at(0).name, QStringLiteral("Victoria"));
        QCOMPARE(s.regions.at(0).species, 3);
        QCOMPARE(s.townList.first().name, QStringLiteral("Halls Gap"));
        SpeciesQuery q;
        q.placeKey = s.regions.at(1).key;
        QCOMPARE(speciesFor(m_data, q).keys(), (QList<qint64>{kScarlet}));
    }

    void anEmptyLibrary()
    {
        Database db;
        QVERIFY(db.open(QStringLiteral(":memory:")));
        SpeciesIndex index;
        QVERIFY(index.load(db.connectionName(), true));
        const LibraryData none = loadLibrary(db.connectionName(), index);
        QVERIFY(none.ok);
        const LibraryStats s = libraryStats(none);
        QVERIFY(s.isEmpty());
        QVERIFY(s.periods.isEmpty());
        QVERIFY(s.bestDay.isEmpty());
    }
};

QTEST_MAIN(TstLibraryStats)
#include "tst_librarystats.moc"
