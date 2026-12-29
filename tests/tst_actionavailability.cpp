// Actions that can't work now are greyed out and say why: the rules (a tree
// chosen, no scan running, photos in the library) and the gate that applies
// them, keeping an action's own tooltip and its "busy" state apart.

#include "ui/ActionGate.h"

#include <QAction>
#include <QtTest>

using namespace pl;

class TstActionAvailability : public QObject
{
    Q_OBJECT

private slots:
    void rules();
    void blockedThenAllowed();
    void busyAndBlockedApart();
    void noTooltipOfItsOwn();
};

void TstActionAvailability::rules()
{
    ActionConditions none;
    QVERIFY(whyNot(Needs::Tree, none).contains(QStringLiteral("reference tree")));
    QVERIFY(whyNot(Needs::NoScan, none).isEmpty());
    QVERIFY(whyNot(Needs::Library, none).contains(QStringLiteral("Add Folder to Library")));

    ActionConditions ready;
    ready.treeChosen = true;
    ready.hasLibrary = true;
    QVERIFY(whyNot(Needs::Tree, ready).isEmpty());
    QVERIFY(whyNot(Needs::Library, ready).isEmpty());

    ready.scanRunning = true;
    QVERIFY(whyNot(Needs::NoScan, ready).contains(QStringLiteral("scanned")));
}

void TstActionAvailability::blockedThenAllowed()
{
    QAction action(QStringLiteral("Refresh Reference Tree"));
    action.setToolTip(QStringLiteral("Fetches the tree again"));
    action.setStatusTip(QStringLiteral("Refresh"));
    ActionGate gate;

    const QString why = whyNot(Needs::Tree, {});
    gate.require(&action, why);
    QVERIFY(!action.isEnabled());
    QCOMPARE(gate.reason(&action), why);
    QCOMPARE(action.toolTip(), QStringLiteral("Fetches the tree again \u2014 ") + why);
    QCOMPARE(action.statusTip(), why);

    gate.require(&action, why);   // again: the reason isn't added twice
    QCOMPARE(action.toolTip(), QStringLiteral("Fetches the tree again \u2014 ") + why);

    gate.require(&action, QString());
    QVERIFY(action.isEnabled());
    QVERIFY(gate.reason(&action).isEmpty());
    QCOMPARE(action.toolTip(), QStringLiteral("Fetches the tree again"));
    QCOMPARE(action.statusTip(), QStringLiteral("Refresh"));
}

void TstActionAvailability::busyAndBlockedApart()
{
    QAction action(QStringLiteral("Match Library"));
    ActionGate gate;

    gate.setBusy(&action, true);   // matching: grey, but no reason to show
    QVERIFY(!action.isEnabled());
    QVERIFY(gate.reason(&action).isEmpty());

    gate.require(&action, QString());   // allowed doesn't end the busy
    QVERIFY(!action.isEnabled());
    gate.setBusy(&action, false);
    QVERIFY(action.isEnabled());

    gate.require(&action, whyNot(Needs::Library, {}));   // finishing work doesn't lift a rule
    gate.setBusy(&action, true);
    gate.setBusy(&action, false);
    QVERIFY(!action.isEnabled());
}

void TstActionAvailability::noTooltipOfItsOwn()
{
    // Qt shows the text as the tooltip: blocked, just the reason; allowed, the text again.
    QAction action(QStringLiteral("&Delete Reference Tree…"));
    const QString plain = action.toolTip();
    ActionGate gate;
    const QString why = whyNot(Needs::Tree, {});
    gate.require(&action, why);
    QCOMPARE(action.toolTip(), why);
    gate.require(&action, QString());
    QCOMPARE(action.toolTip(), plain);
}

QTEST_MAIN(TstActionAvailability)
#include "tst_actionavailability.moc"
