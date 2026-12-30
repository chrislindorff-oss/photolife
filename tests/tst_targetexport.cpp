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
};

QTEST_GUILESS_MAIN(TstTargetExport)
#include "tst_targetexport.moc"
