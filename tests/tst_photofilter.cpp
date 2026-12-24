#include <QtTest>

#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>

#include "coverage/CoverageCalculator.h"
#include "coverage/PhotoFilter.h"
#include "coverage/PhotoStats.h"
#include "db/Database.h"
#include "taxonomy/TaxonomyStore.h"

using namespace pl;
using namespace pl::coverage;

namespace {
const QDate kToday(2026, 12, 24);

PhotoFilter period(QDate from, QDate to)
{
    PhotoFilter f;
    f.from = from;
    f.to = to;
    return f;
}

PhotoFilter at(const char *place, const char *name)
{
    PhotoFilter f;
    f.place = QString::fromUtf8(place);
    f.placeName = QString::fromUtf8(name);
    return f;
}
} // namespace

// Taken and Where: which photos a filter lets through, and the counts that
// follow it -- the tree's coverage and Statistics.
class TestPhotoFilter : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();
    void periodsGoByTheDayTaken();
    void aPlaceTakesInEverywhereInsideIt();
    void wordsAndAreasStillWork();
    void noPlaceKeepsPhotosWithNothingLookedUp();
    void splitsPlacesIntoTownStateAndCountry();
    void coverageCountsOnlyTheFilteredPhotos();
    void yearsAndSightingsFoldSubspeciesIntoTheirSpecies();
    void placesMakeAnOutlineWithCounts();
    void yearsCountSpeciesOnceAndSayWhichWereNew();

private:
    QStringList taken(const PhotoFilter &filter) const;
    int capture(const char *name, const char *on, qint64 taxon, const char *locality = nullptr,
                const char *typed = nullptr);

    std::unique_ptr<Database> m_db;
    int m_project = 0;
    int m_folder = 0;
    double m_nextLat = -37.0;
};

void TestPhotoFilter::init()
{
    m_db = std::make_unique<Database>();
    m_nextLat = -37.0;
    QVERIFY(m_db->open(QStringLiteral(":memory:")));
    taxonomy::TaxonomyStore store(m_db->connectionName());
    m_project = store.ensureProject(QStringLiteral("Robins"), 1, std::nullopt, QStringLiteral("inat"));
    const auto add = [&](qint64 id, qint64 parent, const char *rank, const char *name) {
        taxonomy::Taxon t;
        t.inatId = id;
        if (parent > 0)
            t.parentInatId = parent;
        t.rank = QString::fromLatin1(rank);
        t.name = QString::fromLatin1(name);
        store.upsertTaxon(t);
        store.addProjectTaxon(m_project, id, true, false);
    };
    add(1, 0, "genus", "Petroica");
    add(10, 1, "species", "Petroica boodang");
    add(11, 10, "subspecies", "Petroica boodang leggii");
    add(20, 1, "species", "Petroica phoenicea");
    add(30, 1, "species", "Petroica rosea");
    QSqlQuery f(QSqlDatabase::database(m_db->connectionName(), false));
    QVERIFY(f.exec(QStringLiteral("INSERT INTO folder (path, name, depth) VALUES ('/photos', 'photos', 0)")));
    m_folder = f.lastInsertId().toInt();

    capture("a", "2016-02-02T08:00:00", 11, "Anakie, Victoria, Australia");
    capture("b", "2016-03-03", 20, "Hobart, Tasmania, Australia");
    capture("c", "2018-05-05", 20, nullptr, "Near Anakie Gorge");   // no GPS
    capture("d", "2018-06-01", 30, "Victoria, Australia");          // only the state looked up
    capture("e", "", 10);                                           // undated, no place
    capture("f", "2030-01-01", 30);                                 // a misread date
    capture("g", "2019-01-01", 10, "Victoria Park, Western Australia, Australia");
}

void TestPhotoFilter::cleanup()
{
    m_db.reset();
}

int TestPhotoFilter::capture(const char *name, const char *on, qint64 taxon, const char *locality, const char *typed)
{
    QSqlDatabase db = QSqlDatabase::database(m_db->connectionName(), false);
    QSqlQuery c(db);
    c.prepare(QStringLiteral("INSERT INTO capture (folder_id, base_name, captured_on, locality_text, latitude, "
                             "longitude) VALUES (?, ?, ?, ?, ?, ?)"));
    c.addBindValue(m_folder);
    c.addBindValue(QString::fromLatin1(name));
    c.addBindValue(*on ? QVariant(QString::fromLatin1(on)) : QVariant());
    c.addBindValue(typed ? QVariant(QString::fromUtf8(typed)) : QVariant());
    // A place looked up: its own coordinates, and the cache row for them.
    const double lat = m_nextLat;
    m_nextLat -= 0.25;
    c.addBindValue(locality ? QVariant(lat) : QVariant());
    c.addBindValue(locality ? QVariant(144.25) : QVariant());
    if (!c.exec())
        qWarning() << c.lastError().text();
    const int id = c.lastInsertId().toInt();
    if (locality) {
        QSqlQuery g(db);
        g.prepare(QStringLiteral("INSERT INTO geocode_cache (lat_round, lon_round, locality) VALUES (?, ?, ?)"));
        g.addBindValue(lat);
        g.addBindValue(144.25);
        g.addBindValue(QString::fromUtf8(locality));
        if (!g.exec())
            qWarning() << g.lastError().text();
    }
    QSqlQuery m(db);
    m.prepare(QStringLiteral("INSERT INTO capture_match (capture_id, taxon_id, method, confidence, status) "
                             "VALUES (?, (SELECT id FROM taxon WHERE inat_id = ?), 'file', 1.0, 'auto')"));
    m.addBindValue(id);
    m.addBindValue(taxon);
    if (!m.exec())
        qWarning() << m.lastError().text();
    return id;
}

QStringList TestPhotoFilter::taken(const PhotoFilter &filter) const
{
    QVariantList binds;
    const QString where = photoFilterClause(filter, binds, {}, kToday);
    QSqlQuery q(QSqlDatabase::database(m_db->connectionName(), false));
    q.prepare(QStringLiteral("SELECT c.base_name FROM capture c %1 WHERE %2 ORDER BY c.base_name")
                  .arg(localityJoin(), where));
    for (const QVariant &v : std::as_const(binds))
        q.addBindValue(v);
    if (!q.exec())
        qWarning() << q.lastError().text();
    QStringList out;
    while (q.next())
        out << q.value(0).toString();
    return out;
}

void TestPhotoFilter::periodsGoByTheDayTaken()
{
    QCOMPARE(taken({}), (QStringList{"a", "b", "c", "d", "e", "f", "g"}));
    QCOMPARE(taken(period(QDate(2016, 1, 1), QDate(2016, 12, 31))), (QStringList{"a", "b"}));
    QCOMPARE(taken(period(QDate(2018, 5, 1), QDate(2018, 5, 31))), QStringList{"c"});
    QCOMPARE(taken(period(QDate(2018, 6, 1), QDate(2018, 6, 1))), QStringList{"d"});
    // Open-ended: up to today, so a date misread as 2030 never counts; nor
    // does an undated photo.
    QCOMPARE(taken(period(QDate(2018, 1, 1), QDate())), (QStringList{"c", "d", "g"}));
}

void TestPhotoFilter::aPlaceTakesInEverywhereInsideIt()
{
    // The state: its towns too -- not Victoria Park in Western Australia.
    QCOMPARE(taken(at("Victoria, Australia", "Victoria")), (QStringList{"a", "d"}));
    QCOMPARE(taken(at("Australia", "Australia")), (QStringList{"a", "b", "d", "g"}));
    // A town: and a photo with no GPS whose file name has its name.
    QCOMPARE(taken(at("Anakie, Victoria, Australia", "Anakie")), (QStringList{"a", "c"}));
    // With dates too.
    PhotoFilter both = at("Anakie, Victoria, Australia", "Anakie");
    both.from = QDate(2018, 1, 1);
    both.to = QDate(2018, 12, 31);
    QCOMPARE(taken(both), QStringList{"c"});
    // LIKE's wildcards are only letters here.
    QCOMPARE(taken(at("%", "%")), QStringList());
}

void TestPhotoFilter::wordsAndAreasStillWork()
{
    PhotoFilter words;
    words.words = QStringLiteral("ANAKIE");
    QCOMPARE(taken(words), (QStringList{"a", "c"}));
    words.words = QStringLiteral("anakie gorge");
    QCOMPARE(taken(words), QStringList{"c"});
    PhotoFilter area;   // around a (-37.0) only
    area.area = geo::GeoBox{-37.1, 144.0, -36.9, 144.5};
    QCOMPARE(taken(area), QStringList{"a"});
}

void TestPhotoFilter::noPlaceKeepsPhotosWithNothingLookedUp()
{
    PhotoFilter none;
    none.noPlace = true;
    QVERIFY(none.hasPlace());
    QVERIFY(!none.isEmpty());
    QVERIFY(none.needsLocality());
    // c has only a place typed in its file name; e and f no place at all.
    QCOMPARE(taken(none), (QStringList{"c", "e", "f"}));
    PhotoFilter in2018 = period(QDate(2018, 1, 1), QDate(2018, 12, 31));
    in2018.whenLabel = QStringLiteral("2018");
    in2018.noPlace = true;
    QCOMPARE(taken(in2018), QStringList{"c"});
    QCOMPARE(in2018.describe(), QStringLiteral("2018 at an unknown place"));
    QVERIFY(in2018 != period(QDate(2018, 1, 1), QDate(2018, 12, 31)));

    // The counts follow: only Flame Robin's c, in 2018.
    const ProjectCoverage cov = computeCoverage(m_db->connectionName(), m_project, in2018);
    QCOMPARE(cov.speciesWithPhotos, 1);
}

void TestPhotoFilter::splitsPlacesIntoTownStateAndCountry()
{
    const PlaceParts town = placeParts(QStringLiteral("Halls Gap, Victoria, Australia"));
    QCOMPARE(town.town, QStringLiteral("Halls Gap"));
    QCOMPARE(town.state, QStringLiteral("Victoria"));
    QCOMPARE(town.country, QStringLiteral("Australia"));
    const PlaceParts state = placeParts(QStringLiteral("Victoria, Australia"));
    QVERIFY(state.town.isEmpty());
    QCOMPARE(state.state, QStringLiteral("Victoria"));
    QCOMPARE(placeParts(QStringLiteral("Australia")).country, QStringLiteral("Australia"));
    QVERIFY(placeParts(QStringLiteral("Australia")).state.isEmpty());
    QCOMPARE(placeParts(QStringLiteral("Anakie")).town, QStringLiteral("Anakie"));
    QCOMPARE(placeKeys(QStringLiteral("Halls Gap, Victoria, Australia")),
             (QStringList{"Australia", "Victoria, Australia", "Halls Gap, Victoria, Australia"}));
}

void TestPhotoFilter::coverageCountsOnlyTheFilteredPhotos()
{
    const QString conn = m_db->connectionName();
    const ProjectCoverage all = computeCoverage(conn, m_project);
    QCOMPARE(all.speciesTotal, 3);
    QCOMPARE(all.speciesWithPhotos, 3);
    QCOMPARE(all.captureCount, 7);

    const ProjectCoverage y2016 = computeCoverage(conn, m_project, period(QDate(2016, 1, 1), QDate(2016, 12, 31)));
    QCOMPARE(y2016.speciesTotal, 3);
    QCOMPARE(y2016.speciesWithPhotos, 2);   // Scarlet (by its subspecies) and Flame
    QCOMPARE(y2016.captureCount, 2);
    QVERIFY(y2016.byTaxon.value(10).subtreeHasPhotos);
    QVERIFY(!y2016.byTaxon.value(30).subtreeHasPhotos);
    QCOMPARE(y2016.byTaxon.value(20).newestCapture, QStringLiteral("2016-03-03"));
    QCOMPARE(all.byTaxon.value(20).newestCapture, QStringLiteral("2018-05-05"));

    const ProjectCoverage tasmania = computeCoverage(conn, m_project, at("Tasmania, Australia", "Tasmania"));
    QCOMPARE(tasmania.speciesWithPhotos, 1);
    QVERIFY(tasmania.byTaxon.value(20).hasOwnPhotos);
}

void TestPhotoFilter::yearsAndSightingsFoldSubspeciesIntoTheirSpecies()
{
    const QString conn = m_db->connectionName();
    QCOMPARE(photoYears(conn, m_project, kToday), (QList<int>{2019, 2018, 2016}));
    const QList<PhotoSighting> sightings = loadSightings(conn, m_project, {}, kToday);
    QCOMPARE(sightings.size(), 7);
    QSet<qint64> species;
    for (const PhotoSighting &s : sightings)
        species.insert(s.speciesId);
    QCOMPARE(species, (QSet<qint64>{10, 20, 30}));   // the subspecies counts as Scarlet Robin
    const PhotoTotals totals = photoTotals(loadSightings(conn, m_project, period(QDate(2018, 1, 1), QDate()), kToday));
    QCOMPARE(totals.species, 3);   // c (Flame), d (Rose), g (Scarlet)
    QCOMPARE(totals.photos, 3);
    QCOMPARE(totals.speciesWithoutPlace, 1);   // Flame Robin's only 2018 photo has no GPS
    QCOMPARE(totals.photosWithoutPlace, 1);
    // All time: c (Flame), e (Scarlet), f (Rose) -- though Scarlet and Rose
    // have other photos with places too.
    const PhotoTotals all = photoTotals(loadSightings(conn, m_project, {}, kToday));
    QCOMPARE(all.speciesWithoutPlace, 3);
    QCOMPARE(all.photosWithoutPlace, 3);
}

void TestPhotoFilter::placesMakeAnOutlineWithCounts()
{
    const QList<PlaceCount> outline = placeOutline(loadSightings(m_db->connectionName(), m_project, {}, kToday));
    QCOMPARE(outline.size(), 1);
    const PlaceCount &australia = outline.first();
    QCOMPARE(australia.key, QStringLiteral("Australia"));
    QCOMPARE(australia.level, PlaceCount::Country);
    QCOMPARE(australia.species, 3);
    QCOMPARE(australia.photos, 4);
    QCOMPARE(australia.children.size(), 3);
    // Most species first: Victoria (Scarlet, Rose), then the others by name.
    QCOMPARE(australia.children.at(0).key, QStringLiteral("Victoria, Australia"));
    QCOMPARE(australia.children.at(0).species, 2);
    QCOMPARE(australia.children.at(0).children.size(), 1);
    QCOMPARE(australia.children.at(0).children.first().key, QStringLiteral("Anakie, Victoria, Australia"));
    QCOMPARE(australia.children.at(1).name, QStringLiteral("Tasmania"));
    QCOMPARE(australia.children.at(2).name, QStringLiteral("Western Australia"));
}

void TestPhotoFilter::yearsCountSpeciesOnceAndSayWhichWereNew()
{
    const QString conn = m_db->connectionName();
    const QList<PhotoSighting> all = loadSightings(conn, m_project, {}, kToday);
    const QList<YearCount> years = yearCounts(all, all);
    QCOMPARE(years.size(), 3);
    QCOMPARE(years.at(0).year, 2016);
    QCOMPARE(years.at(0).species, 2);
    QCOMPARE(years.at(0).newSpecies, 2);
    QCOMPARE(years.at(0).monthSpecies.at(1), 1);   // February
    QCOMPARE(years.at(1).year, 2018);
    QCOMPARE(years.at(1).species, 2);
    QCOMPARE(years.at(1).newSpecies, 1);   // Rose; Flame was first in 2016
    QCOMPARE(years.at(2).year, 2019);
    QCOMPARE(years.at(2).newSpecies, 0);   // Scarlet, first in 2016
    // Filtered to Victoria, "new" still means new to the whole list.
    const QList<YearCount> vic =
        yearCounts(loadSightings(conn, m_project, at("Victoria, Australia", "Victoria"), kToday), all);
    QCOMPARE(vic.size(), 2);
    QCOMPARE(vic.at(1).year, 2018);
    QCOMPARE(vic.at(1).newSpecies, 1);
}

QTEST_GUILESS_MAIN(TestPhotoFilter)
#include "tst_photofilter.moc"
