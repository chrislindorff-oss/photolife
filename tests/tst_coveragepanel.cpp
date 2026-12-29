#include "ui/CoveragePanel.h"

#include <QTest>
#include <QWidget>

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

        // Inside a host, as in the app (in the Reference Trees panel's scroll
        // area): a window of its own would be held at its layout's minimum.
        QWidget host;
        host.resize(900, 300);
        auto *panel = new CoveragePanel(&host);
        panel->setCoverage(c);
        panel->resize(900, 300);
        host.show();
        QVERIFY(QTest::qWaitForWindowExposed(&host));
        QVERIFY(!panel->isStacked());

        // Too narrow for both side by side: introduced goes underneath.
        panel->resize(260, 300);
        QCOMPARE(panel->width(), 260);
        QVERIFY(panel->isStacked());
        // Narrow never asks for more than it's given, whatever the font (CI's
        // DejaVu Sans is wider than most), once the layout has caught up.
        QTRY_VERIFY(panel->minimumSizeHint().width() <= 260);

        panel->resize(900, 300);
        QVERIFY(!panel->isStacked());
    }
};

QTEST_MAIN(TestCoveragePanel)
#include "tst_coveragepanel.moc"
