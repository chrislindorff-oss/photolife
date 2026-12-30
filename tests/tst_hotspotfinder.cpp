// Finding a trip's hotspots: which iNaturalist places to suggest, how busy
// grid cells join into spots, and which map tiles to ask about.

#include "plan/HotspotFinder.h"
#include "plan/TripPlan.h"

#include <QtTest>

using namespace pl;
using namespace pl::plan;

namespace {
taxonomy::Place place(qint64 id, const QString &name, double swLat, double swLng, double neLat, double neLng,
                      std::optional<int> adminLevel = std::nullopt)
{
    taxonomy::Place p;
    p.inatId = id;
    p.name = name;
    p.adminLevel = adminLevel;
    p.bboxSwLat = swLat;
    p.bboxSwLng = swLng;
    p.bboxNeLat = neLat;
    p.bboxNeLng = neLng;
    p.geometryGeoJson = QStringLiteral(R"({"type":"Polygon","coordinates":[]})");
    return p;
}
} // namespace

class TestHotspotFinder : public QObject
{
    Q_OBJECT

private slots:
    void parksNotStates()
    {
        // 25 km round Anakie (-37.9, 144.2): its box is about 0.45 x 0.57 degrees.
        const QList<taxonomy::Place> places = {
            place(7830, QStringLiteral("Victoria"), -39, 141, -34, 150, 10),                    // a state
            place(14643, QStringLiteral("Golden Plains - South-East"), -38.1, 143.8, -37.8, 144.1, 20),   // a shire
            place(196597, QStringLiteral("Ballarat - 50km Radius"), -38.0, 143.3, -37.1, 144.4),          // too big
            place(68795, QStringLiteral("Brisbane Ranges"), -37.92, 144.12, -37.73, 144.32),
            place(207495, QStringLiteral("You Yangs Regional Park"), -37.97, 144.39, -37.92, 144.45),
            place(195829, QStringLiteral("Bert Boardman Recreation Area"), -37.885, 144.181, -37.883, 144.183),
            place(999, QStringLiteral("Far Away Reserve"), -36.01, 145.01, -36.0, 145.02),               // outside
        };
        const QList<Candidate> got = placeCandidates(places, -37.9, 144.2, 25);
        QStringList names;
        for (const Candidate &c : got)
            names << c.name;
        QCOMPARE(names, (QStringList{QStringLiteral("Brisbane Ranges"), QStringLiteral("You Yangs Regional Park"),
                                     QStringLiteral("Bert Boardman Recreation Area")}));   // the biggest first
        QVERIFY(got.first().isPlace());
        QCOMPARE(got.first().placeId, qint64(68795));
        QVERIFY(got.first().radiusKm >= 10);   // as big as the park, roughly
        QCOMPARE(got.last().radiusKm, 1);
        QVERIFY(!got.first().outline.isEmpty());
        QVERIFY(got.at(1).distanceKm > 15 && got.at(1).distanceKm < 25);
        QCOMPARE(placeCandidates(places, -37.9, 144.2, 25, 1).size(), 1);
    }

    void busySpotsFromTheGrid()
    {
        const QList<BusyCell> cells = {
            {-37.950, 144.150, 30}, {-37.952, 144.152, 10}, {-37.949, 144.155, 5},   // one spot, 45 records
            {-37.880, 144.260, 20},                                                  // another
            {-37.884, 144.182, 50},                                                  // inside a park already chosen
            {-36.0, 145.0, 99},                                                      // outside the circle
            {-37.800, 144.100, 2},
        };
        Candidate park;
        park.placeId = 195829;
        park.name = QStringLiteral("Bert Boardman Recreation Area");
        park.latitude = -37.884;
        park.longitude = 144.182;
        park.radiusKm = 1;
        const QList<taxonomy::Place> places = {
            place(240199, QStringLiteral("Inverleigh Nature Reserve"), -37.96, 144.14, -37.94, 144.16),
        };
        const QList<Candidate> got = busySpots(cells, -37.9, 144.2, 25, {park}, places, 2);
        QCOMPARE(got.size(), 2);
        QCOMPARE(got.at(0).observations, 45);
        QVERIFY(qAbs(got.at(0).latitude - (-37.9504)) < 0.001);
        QCOMPARE(got.at(0).name, QStringLiteral("Busy spot near Inverleigh Nature Reserve"));
        QVERIFY(!got.at(0).isPlace());
        QVERIFY(got.at(0).radiusKm >= 1 && got.at(0).radiusKm <= 3);
        QCOMPARE(got.at(1).observations, 20);
        // With no places to name them by, numbered.
        const QList<Candidate> plain = busySpots(cells, -37.9, 144.2, 25, {}, {}, 10);
        QCOMPARE(plain.first().observations, 50);
        QCOMPARE(plain.first().name, QStringLiteral("Busy spot 1"));
        QCOMPARE(plain.size(), 4);
    }

    void tilesToAsk()
    {
        const QList<GridTile> tiles = gridTiles(-37.9, 144.2, 25);
        QVERIFY(!tiles.isEmpty());
        QVERIFY(tiles.size() <= 9);
        QVERIFY(tiles.first().zoom >= 9 && tiles.first().zoom <= 11);
        for (const GridTile &t : tiles)
            QCOMPARE(t.zoom, tiles.first().zoom);
        // A small circle: more detail.
        const QList<GridTile> small = gridTiles(-37.9, 144.2, 2);
        QVERIFY(small.first().zoom > tiles.first().zoom);
        QVERIFY(small.size() <= 9);
    }
};

QTEST_GUILESS_MAIN(TestHotspotFinder)
#include "tst_hotspotfinder.moc"
