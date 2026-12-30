// A photo's taxon with both its names, in the order View > Display… sets,
// the scientific name in italics.

#include "util/TaxonNames.h"

#include <QtTest>

using namespace pl;

class TestTaxonNames : public QObject
{
    Q_OBJECT

private slots:
    void cleanup() { names::setCommonFirst(false); }

    void scientificFirstByDefault()
    {
        QVERIFY(!names::commonFirst());
        QCOMPARE(names::plain(QStringLiteral("Corvus mellori"), QStringLiteral("Little Raven")),
                 QStringLiteral("Corvus mellori \u00b7 Little Raven"));
        QCOMPARE(names::html(QStringLiteral("Corvus mellori"), QStringLiteral("Little Raven")),
                 QStringLiteral("<i>Corvus mellori</i> \u00b7 Little Raven"));
        const names::Ordered o = names::ordered(QStringLiteral("Corvus mellori"), QStringLiteral("Little Raven"));
        QCOMPARE(o.first, QStringLiteral("Corvus mellori"));
        QCOMPARE(o.second, QStringLiteral("Little Raven"));
        QVERIFY(o.firstIsScientific);
    }

    void commonFirstWhenChosen()
    {
        names::setCommonFirst(true);
        QCOMPARE(names::plain(QStringLiteral("Corvus mellori"), QStringLiteral("Little Raven")),
                 QStringLiteral("Little Raven \u00b7 Corvus mellori"));
        QCOMPARE(names::html(QStringLiteral("Corvus mellori"), QStringLiteral("Little Raven")),
                 QStringLiteral("Little Raven \u00b7 <i>Corvus mellori</i>"));
        QVERIFY(!names::ordered(QStringLiteral("Corvus mellori"), QStringLiteral("Little Raven")).firstIsScientific);
    }

    void justTheOneThereIs()
    {
        for (const bool commonFirst : {false, true}) {
            names::setCommonFirst(commonFirst);
            QCOMPARE(names::plain(QStringLiteral("Corvus mellori"), QString()), QStringLiteral("Corvus mellori"));
            QCOMPARE(names::html(QStringLiteral("Corvus mellori"), QStringLiteral("corvus mellori")),
                     QStringLiteral("<i>Corvus mellori</i>"));   // the same name twice: once
            QCOMPARE(names::html(QString(), QStringLiteral("Little Raven")), QStringLiteral("Little Raven"));
            QCOMPARE(names::html(QStringLiteral("Pterostylis <x>"), QString()),
                     QStringLiteral("<i>Pterostylis &lt;x&gt;</i>"));
        }
    }
};

QTEST_GUILESS_MAIN(TestTaxonNames)
#include "tst_taxonnames.moc"
