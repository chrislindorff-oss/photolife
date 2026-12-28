// The coverage line under the Reference Trees panel's tree, which opens the
// whole summary.

#include "ui/CoverageFooter.h"
#include "ui/CoveragePanel.h"

#include <QSignalSpy>
#include <QToolButton>
#include <QtTest>

using namespace pl;

class TestCoverageFooter : public QObject
{
    Q_OBJECT

private slots:
    void opensOnAClick()
    {
        CoverageFooter footer;
        footer.resize(360, 400);
        footer.show();
        QVERIFY(QTest::qWaitForWindowExposed(&footer));
        QVERIFY(!footer.isOpen());
        QVERIFY(!footer.isOpenedOut());

        coverage::ProjectCoverage c;
        c.speciesTotal = 12;
        c.speciesWithPhotos = 5;
        footer.panel()->setCoverage(c);
        QCOMPARE(footer.summaryText(), QStringLiteral("5 of 12 species photographed 42%"));

        // A click on the line opens it, and says so (to be remembered).
        QSignalSpy toggled(&footer, &CoverageFooter::openToggled);
        auto *toggle = footer.findChild<QToolButton *>();
        QVERIFY(toggle && toggle->isVisible());
        toggle->click();
        QCOMPARE(toggled.count(), 1);
        QCOMPARE(toggled.first().first().toBool(), true);
        QVERIFY(footer.isOpenedOut());
        toggle->click();
        QVERIFY(!footer.isOpenedOut());
        QCOMPARE(toggled.last().first().toBool(), false);
    }

    void noTreeNothingToOpen()
    {
        CoverageFooter footer;
        footer.show();
        QVERIFY(QTest::qWaitForWindowExposed(&footer));
        footer.setOpen(true);   // as last left
        footer.panel()->clear();
        QCOMPARE(footer.summaryText(), QStringLiteral("No reference tree selected"));
        QVERIFY(!footer.isOpenedOut());
        QVERIFY(!footer.findChild<QToolButton *>()->isVisible());

        // A tree with species: open again, as it was left.
        coverage::ProjectCoverage c;
        c.speciesTotal = 4;
        c.speciesWithPhotos = 4;
        footer.panel()->setCoverage(c);
        QVERIFY(footer.isOpenedOut());
        QCOMPARE(footer.summaryText(), QStringLiteral("4 of 4 species photographed 100%"));
    }
};

QTEST_MAIN(TestCoverageFooter)
#include "tst_coveragefooter.moc"
