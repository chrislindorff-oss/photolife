// Trip Planner plans kept as trips: the Trips editor's four fields, the
// plan's own after them, and the months a trip asks iNaturalist about.

#include "plan/TripPlan.h"

#include <QtTest>

using namespace pl::plan;

class TstTripPlan : public QObject
{
    Q_OBJECT

private slots:
    void oldTripsReadAsPlansWithNoPlace()
    {
        const TripPlan p = parseTrip(QStringLiteral("Grampians\t2025-10-01\t2025-10-04\tGrampians"));
        QCOMPARE(p.name, QStringLiteral("Grampians"));
        QCOMPARE(p.from, QDate(2025, 10, 1));
        QCOMPARE(p.to, QDate(2025, 10, 4));
        QCOMPARE(p.placeWords, QStringLiteral("Grampians"));
        QVERIFY(!p.hasPlace);
        QVERIFY(p.lookFor.isEmpty());
        QVERIFY(!p.circleBox());
        // Written back as it was: four fields.
        QCOMPARE(formatTrip(p), QStringLiteral("Grampians\t2025-10-01\t2025-10-04\tGrampians"));
    }

    void planRoundTrip()
    {
        TripPlan p;
        p.name = QStringLiteral("Anakie\tGorge");   // a tab can't get in
        p.from = QDate(2026, 12, 28);
        p.to = QDate(2027, 1, 3);
        p.hasPlace = true;
        p.latitude = -37.9027;
        p.longitude = 144.2233;
        p.radiusKm = 12;
        p.placeLabel = QStringLiteral("Anakie, Victoria");
        p.lookFor = TripPlan::taxonLookFor(3, QStringLiteral("Birds"));
        p.anyTime = true;
        p.pinned = {12936, 8000};
        const QString line = formatTrip(p);
        QCOMPARE(line.count(QLatin1Char('\t')), 8);
        const TripPlan back = parseTrip(line);
        QCOMPARE(back.name, QStringLiteral("Anakie Gorge"));
        QVERIFY(back.hasPlace);
        QCOMPARE(back.latitude, -37.9027);
        QCOMPARE(back.longitude, 144.2233);
        QCOMPARE(back.radiusKm, 12);
        QCOMPARE(back.placeLabel, p.placeLabel);
        QCOMPARE(back.lookForTaxon(), qint64(3));
        QCOMPARE(back.lookForName(), QStringLiteral("Birds"));
        QCOMPARE(back.lookForTree(), 0);
        QVERIFY(back.anyTime);
        QCOMPARE(back.pinned, (QList<qint64>{12936, 8000}));
        QVERIFY(back.months().isEmpty());   // any month

        TripPlan tree;
        tree.lookFor = TripPlan::treeLookFor(4);
        QCOMPARE(tree.lookForTree(), 4);
        QCOMPARE(tree.lookForTaxon(), qint64(0));
    }

    void monthsOfATrip()
    {
        QCOMPARE(monthsCovered(QDate(2026, 10, 12), QDate(2026, 10, 15)), QList<int>{10});
        QCOMPARE(monthsCovered(QDate(2026, 12, 28), QDate(2027, 1, 3)), (QList<int>{12, 1}));
        QCOMPARE(monthsCovered(QDate(2026, 3, 1), QDate(2026, 6, 30)), (QList<int>{3, 4, 5, 6}));
        QVERIFY(monthsCovered(QDate(2026, 1, 1), QDate(2026, 12, 31)).isEmpty());   // all year
        QVERIFY(monthsCovered(QDate(), QDate(2026, 1, 1)).isEmpty());
        QVERIFY(monthsCovered(QDate(2026, 2, 1), QDate(2026, 1, 1)).isEmpty());
        TripPlan p;
        p.from = QDate(2026, 9, 30);
        p.to = QDate(2026, 10, 2);
        QCOMPARE(p.months(), (QList<int>{9, 10}));
        QCOMPARE(p.tripMonths(), (QList<int>{9, 10}));

        // Other months searched too: after the trip's, kept with the plan.
        p.alsoMonths = {3, 10, 4};
        QCOMPARE(p.months(), (QList<int>{9, 10, 3, 4}));
        p.name = QStringLiteral("Spring");
        const TripPlan back = parseTrip(formatTrip(p));
        QCOMPARE(back.alsoMonths, (QList<int>{3, 4, 10}));
        QCOMPARE(back.months(), (QList<int>{9, 10, 3, 4}));
        QVERIFY(!back.anyTime);
        p.anyTime = true;   // any month wins
        QVERIFY(p.months().isEmpty());
        QVERIFY(parseTrip(formatTrip(p)).anyTime);
        QCOMPARE(parseTrip(formatTrip(p)).alsoMonths, (QList<int>{3, 4, 10}));
        p.anyTime = false;
        p.alsoMonths = {1, 2, 3, 4, 5, 6, 7, 8, 11, 12};   // with the trip's: all twelve
        QVERIFY(p.months().isEmpty());
        p.from = QDate(2026, 1, 1);   // a year: every month already
        p.to = QDate(2026, 12, 31);
        p.alsoMonths = {3};
        QVERIFY(p.months().isEmpty());
        TripPlan noDates;
        noDates.alsoMonths = {5};
        QCOMPARE(noDates.months(), QList<int>{5});
        // Nonsense in the flags is ignored.
        QVERIFY(parseTrip(QStringLiteral("T\t\t\t\t\t\t\talso13,alsox,also0")).alsoMonths.isEmpty());
    }

    void hotspots()
    {
        TripPlan p;
        p.name = QStringLiteral("Anakie");
        p.from = QDate(2027, 3, 1);
        p.to = QDate(2027, 3, 4);
        p.hasPlace = true;
        p.latitude = -37.9;
        p.longitude = 144.2;
        Hotspot park;
        park.name = QStringLiteral("Brisbane Ranges NP; the gorge | north");   // no separators get in
        park.placeId = 12345;
        park.latitude = -37.85;
        park.longitude = 144.25;
        park.radiusKm = 6;
        park.day = QDate(2027, 3, 3);
        park.pinned = {8000};
        Hotspot pond;
        pond.name = QStringLiteral("Sewage pond");
        pond.latitude = -37.95;
        pond.longitude = 144.15;
        Hotspot lookout;
        lookout.name = QStringLiteral("Lookout");
        lookout.latitude = -37.91;
        lookout.longitude = 144.21;
        lookout.radiusKm = 1;
        lookout.day = QDate(2027, 3, 2);
        p.hotspots = {park, pond, lookout};
        const QString line = formatTrip(p);
        QCOMPARE(line.count(QLatin1Char('\t')), 9);
        const TripPlan back = parseTrip(line);
        QCOMPARE(back.hotspots.size(), 3);
        QCOMPARE(back.hotspots.at(0).name, QStringLiteral("Brisbane Ranges NP, the gorge / north"));
        QVERIFY(back.hotspots.at(0).isPlace());
        QCOMPARE(back.hotspots.at(0).placeId, qint64(12345));
        QCOMPARE(back.hotspots.at(0).latitude, -37.85);
        QCOMPARE(back.hotspots.at(0).radiusKm, 6);
        QCOMPARE(back.hotspots.at(0).day, QDate(2027, 3, 3));
        QCOMPARE(back.hotspots.at(0).pinned, QList<qint64>{8000});
        QVERIFY(!back.hotspots.at(1).isPlace());
        QCOMPARE(back.hotspots.at(1).radiusKm, 2);
        QVERIFY(!back.hotspots.at(1).day.isValid());
        QVERIFY(back.hotspots.at(1).pinned.isEmpty());
        QCOMPARE(back.hotspots.at(2).radiusKm, 1);
        QVERIFY(!back.hotspots.at(2).isEbird());
        QVERIFY(line.endsWith(QStringLiteral("2027-03-02|")));   // as before without an eBird id

        // An eBird hotspot keeps its id; one that isn't a location's is dropped.
        TripPlan birds = p;
        birds.hotspots[2].ebirdId = QStringLiteral("L987");
        QCOMPARE(parseTrip(formatTrip(birds)).hotspots.at(2).ebirdId, QStringLiteral("L987"));
        birds.hotspots[2].ebirdId = QStringLiteral("x/../y");
        QVERIFY(!parseTrip(formatTrip(birds)).hotspots.at(2).isEbird());

        // Visiting order: by day, then those without one as added.
        QCOMPARE(back.itinerary(), (QList<int>{2, 0, 1}));
        QCOMPARE(back.hotspotNumber(2), 1);
        QCOMPARE(back.hotspotNumber(0), 2);
        QCOMPARE(back.hotspotNumber(1), 3);

        // Each search keyed by its area, months and what's looked for.
        QVERIFY(back.searchKey(0).startsWith(QStringLiteral("p12345|3|")));
        QVERIFY(back.searchKey(1).startsWith(QStringLiteral("c-37.95000,144.15000,2|3|")));
        QVERIFY(back.searchKey(-1) != back.searchKey(1));
        TripPlan other = back;
        other.lookFor = TripPlan::taxonLookFor(3, QStringLiteral("Birds"));
        QVERIFY(other.searchKey(0) != back.searchKey(0));

        // An older line (no field 9), and a broken hotspot, are fine.
        QVERIFY(parseTrip(QStringLiteral("T\t2027-03-01\t2027-03-02\tx")).hotspots.isEmpty());
        QCOMPARE(parseTrip(QStringLiteral("T\t\t\t\t\t\t\t\t\tbad|0|x,y,2;Ok|0|-37,144,3||")).hotspots.size(), 1);
    }

    void circles()
    {
        // Melbourne to Geelong, about 64 km.
        const double d = distanceKm(-37.8136, 144.9631, -38.1499, 144.3617);
        QVERIFY2(d > 60 && d < 68, qPrintable(QString::number(d)));
        const pl::geo::GeoBox b = boxAround(-37.9, 144.2, 10);
        QVERIFY(b.swLat < -37.9 && b.neLat > -37.9 && b.swLng < 144.2 && b.neLng > 144.2);
        QVERIFY(std::abs((b.neLat - b.swLat) / 2 - 10 / 111.19) < 0.01);
        QVERIFY(distanceKm(-37.9, 144.2, b.neLat, 144.2) > 9.9);
    }
};

QTEST_GUILESS_MAIN(TstTripPlan)
#include "tst_tripplan.moc"
