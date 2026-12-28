// The strip along the bottom of an iNaturalist tool while it works: what
// it's doing, how far, Stop; its last message after; hidden when silent.

#include "ui/RunStrip.h"

#include <QProgressBar>
#include <QPushButton>
#include <QSignalSpy>
#include <QtTest>

using namespace pl;

class TestRunStrip : public QObject
{
    Q_OBJECT

private slots:
    void aRun()
    {
        QWidget host;
        auto *strip = new RunStrip(&host);
        host.show();
        QVERIFY(QTest::qWaitForWindowExposed(&host));
        QVERIFY(!strip->isVisible());   // idle, nothing to say

        QSignalSpy running(strip, &RunStrip::runningChanged);
        strip->start(QStringLiteral("Searching iNaturalist…"));
        QVERIFY(strip->isVisible());
        QVERIFY(strip->isRunning());
        auto *bar = strip->findChild<QProgressBar *>();
        QVERIFY(bar->isVisible());
        QCOMPARE(bar->maximum(), 0);   // busy: how much unknown
        QVERIFY(strip->stopButton()->isVisible());

        strip->progress(3, 10, QStringLiteral("Page 3 of 10"));
        QCOMPARE(bar->maximum(), 10);
        QCOMPARE(bar->value(), 3);
        QCOMPARE(strip->text(), QStringLiteral("Page 3 of 10"));

        QSignalSpy stop(strip, &RunStrip::stopRequested);
        strip->stopButton()->click();
        QCOMPARE(stop.count(), 1);
        QVERIFY(!strip->stopButton()->isEnabled());   // asked once

        strip->finish(QStringLiteral("Found 12 photos."));
        QVERIFY(!strip->isRunning());
        QVERIFY(strip->isVisible());   // the message stays
        QVERIFY(!bar->isVisible());
        QVERIFY(!strip->stopButton()->isVisible());
        QCOMPARE(running.count(), 2);
        QCOMPARE(running.at(1).at(0).toBool(), false);

        strip->finish();
        QVERIFY(!strip->isVisible());
        QCOMPARE(running.count(), 2);   // wasn't running
    }

    void notStoppable()
    {
        RunStrip strip;
        strip.setStoppable(false);
        strip.show();
        strip.start(QStringLiteral("Checking"), 5);
        QVERIFY(!strip.stopButton()->isVisible());
    }
};

QTEST_MAIN(TestRunStrip)
#include "tst_runstrip.moc"
