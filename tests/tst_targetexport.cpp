// The Trip Planner's list to take along: CSV fields quoted where they must
// be, and the PDF checklist's HTML.

#include "plan/TargetExport.h"

#include <QImage>
#include <QtTest>

using namespace pl::plan;

class TstTargetExport : public QObject
{
    Q_OBJECT

private slots:
    void csvQuotesWhatItMust()
    {
        TargetSheet sheet;
        TargetRow r;
        r.pinned = true;
        r.commonName = QStringLiteral("Robin, \"Flame\"");
        r.scientificName = QStringLiteral("Petroica phoenicea");
        r.records = 40;
        r.bestMonths = QStringLiteral("Oct, Nov");
        r.seen = true;
        r.yourPhotos = 3;
        sheet.rows << r;
        const QStringList lines = targetsCsv(sheet).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        QCOMPARE(lines.size(), 2);
        QCOMPARE(lines.at(0), QStringLiteral("Pinned,Common name,Scientific name,Records nearby,Best months,Seen,"
                                             "Your photos,On the trip"));
        QCOMPARE(lines.at(1), QStringLiteral("yes,\"Robin, \"\"Flame\"\"\",Petroica phoenicea,40,\"Oct, Nov\",yes,3,"));
    }

    void checklistHtml()
    {
        TargetSheet sheet;
        sheet.title = QStringLiteral("Anakie <spring>");
        sheet.subtitle = QStringLiteral("Near Anakie");
        TargetRow got;
        got.scientificName = QStringLiteral("Corvus mellori");
        got.commonName = QStringLiteral("Little Raven");
        got.onTrip = true;
        TargetRow plain;
        plain.scientificName = QStringLiteral("Acanthiza pusilla");
        sheet.rows << got << plain;
        const QString html = targetsHtml(sheet);
        QVERIFY(html.contains(QStringLiteral("Anakie &lt;spring&gt;")));
        QVERIFY(html.contains(QStringLiteral("<b>Little Raven</b> <i>Corvus mellori</i>")));
        QVERIFY(html.contains(QStringLiteral("<i>Acanthiza pusilla</i>")));
        QVERIFY(html.contains(QStringLiteral("\u2611")));   // ticked: got it
        QVERIFY(html.contains(QStringLiteral("\u2610")));
        QVERIFY(html.contains(QStringLiteral("got it on the trip")));
        QVERIFY(!html.contains(QStringLiteral("<img")));   // no place: no map

        // The place's map under the title, scaled to the page.
        sheet.map = QImage(1280, 640, QImage::Format_RGB32);
        const QString withMap = targetsHtml(sheet);
        QVERIFY(withMap.contains(QStringLiteral("<img src=\"plan-map.png\" width=\"640\" height=\"320\"")));
        QVERIFY(withMap.indexOf(QStringLiteral("<img")) < withMap.indexOf(QStringLiteral("Little Raven")));
    }

    void hotspotColumns()
    {
        TargetSheet sheet;
        sheet.title = QStringLiteral("Anakie");
        SheetHotspot gorge{1, QStringLiteral("Gorge"), QStringLiteral("21 Nov"), QStringLiteral("2 km circle"), 12};
        SheetHotspot park{2, QStringLiteral("Brisbane Ranges"), QString(), QStringLiteral("iNaturalist place"), -1};
        sheet.hotspots << gorge << park;
        TargetRow raven;
        raven.scientificName = QStringLiteral("Corvus mellori");
        raven.atHotspot = {true, true};
        TargetRow thornbill;
        thornbill.scientificName = QStringLiteral("Acanthiza pusilla");
        thornbill.atHotspot = {false, true};
        TargetRow wren;   // nowhere in particular
        wren.scientificName = QStringLiteral("Malurus cyaneus");
        sheet.rows << raven << thornbill << wren;

        // The CSV: a column per hotspot, headed by its number and name.
        const QStringList lines = targetsCsv(sheet).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        QVERIFY(lines.at(0).endsWith(QStringLiteral(",On the trip,1. Gorge,2. Brisbane Ranges")));
        QVERIFY(lines.at(1).endsWith(QStringLiteral(",yes,yes")));
        QVERIFY(lines.at(2).endsWith(QStringLiteral(",,yes")));
        QVERIFY(lines.at(3).endsWith(QStringLiteral(",,")));

        // The PDF: the hotspot table, then a tick column for each.
        const QString html = targetsHtml(sheet);
        QVERIFY(html.contains(QStringLiteral("<td>Gorge</td><td>21 Nov</td><td>2 km circle</td><td align=\"right\">12</td>")));
        QVERIFY(html.contains(QStringLiteral("<td>Brisbane Ranges</td><td></td><td>iNaturalist place</td>"
                                             "<td align=\"right\">\u2013</td>")));
        QVERIFY(html.contains(QStringLiteral("<th align=\"center\">1</th><th align=\"center\">2</th>")));
        QCOMPARE(html.count(QStringLiteral("<td align=\"center\">\u2713</td>")), 3);
        QVERIFY(html.indexOf(QStringLiteral("Gorge")) < html.indexOf(QStringLiteral("Corvus")));

        // More than fit as ticks: one column of their numbers.
        for (int n = 3; n <= 9; ++n)
            sheet.hotspots << SheetHotspot{n, QStringLiteral("Spot %1").arg(n), QString(), QString(), -1};
        sheet.rows[0].atHotspot = {true, false, false, false, false, false, false, false, true};
        const QString many = targetsHtml(sheet);
        QVERIFY(!many.contains(QStringLiteral("<th align=\"center\">")));
        QVERIFY(many.contains(QStringLiteral("<th align=\"left\">Hotspots</th>")));
        QVERIFY(many.contains(QStringLiteral("<td>1, 9</td>")));
        QVERIFY(many.contains(QStringLiteral("<td>2</td>")));
    }
};

QTEST_GUILESS_MAIN(TstTargetExport)
#include "tst_targetexport.moc"
