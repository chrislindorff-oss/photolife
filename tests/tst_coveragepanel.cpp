#include "ui/CoveragePanel.h"

#include <QTest>

using namespace pl;

class TestCoveragePanel : public QObject
{
    Q_OBJECT

private slots:
    void stacksWhenNarrow()
    {
        coverage::ProjectCoverage c;
        c.speciesTotal = 120;
        c.speciesWithPhotos = 40;
        c.threatenedTotal = 9;
        c.threatenedWithPhotos = 2;
        c.byStatus.insert(QStringLiteral("Critically Endangered"), {3, 1});
        c.byStatus.insert(QStringLiteral("Vulnerable"), {6, 1});
        c.introducedTotal = 14;
        c.introducedWithPhotos = 5;

        CoveragePanel panel;
        panel.setCoverage(c);
        panel.resize(900, 300);
        panel.show();
        QVERIFY(QTest::qWaitForWindowExposed(&panel));
        QVERIFY(!panel.isStacked());

        // Too narrow for both side by side: introduced goes underneath.
        panel.resize(260, 300);
        QVERIFY(panel.isStacked());
        // Narrow never forces the panel wider than it's given.
        QVERIFY(panel.minimumSizeHint().width() <= 260);

        panel.resize(900, 300);
        QVERIFY(!panel.isStacked());
    }
};

QTEST_MAIN(TestCoveragePanel)
#include "tst_coveragepanel.moc"
