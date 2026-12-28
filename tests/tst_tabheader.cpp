// The Reference Tree tabs' header row (count, filter, toggle chips; two rows
// when narrow) and their empty card (only the buttons asked for; never
// sized by buttons it hid).

#include "ui/EmptyCard.h"
#include "ui/TabHeader.h"

#include <QAction>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QToolButton>
#include <QtTest>

using namespace pl;

class TestTabHeader : public QObject
{
    Q_OBJECT

private slots:
    void countAndChips()
    {
        TabHeader header(QStringLiteral("Filter…"));
        header.setCount(QStringLiteral("7 species missing"), QStringLiteral("\u00B7 1 below species"));
        QCOMPARE(header.countText(), QStringLiteral("7 species missing \u00B7 1 below species"));
        header.setCount(QStringLiteral("No species"));
        QCOMPARE(header.countText(), QStringLiteral("No species"));

        QToolButton *chip = header.addToggle(QStringLiteral("Subspecies"), QStringLiteral("tip"), true);
        QVERIFY(chip->isCheckable());
        QVERIFY(chip->isChecked());
        QVERIFY(chip->property("toggle").toBool());
        QSignalSpy toggled(chip, &QToolButton::toggled);
        chip->click();
        QCOMPARE(toggled.count(), 1);
        QVERIFY(!chip->isChecked());

        TabHeader noFilter{QString()};
        QVERIFY(!noFilter.filter());
    }

    void escapeClearsThenGoesBack()
    {
        TabHeader header(QStringLiteral("Filter…"));
        int back = 0;
        header.setReturnFocus([&back] { ++back; });
        header.filter()->setText(QStringLiteral("dius"));
        QTest::keyClick(header.filter(), Qt::Key_Escape);
        QVERIFY(header.filter()->text().isEmpty());
        QCOMPARE(back, 0);
        QTest::keyClick(header.filter(), Qt::Key_Escape);
        QCOMPARE(back, 1);
    }

    void twoRowsWhenNarrow()
    {
        TabHeader header(QStringLiteral("Filter by common or scientific name…"));
        header.setCount(QStringLiteral("5 species photographed"));
        header.addToggle(QStringLiteral("Only new"), {}, false);
        header.addToggle(QStringLiteral("Subspecies (12)"), {}, false);
        header.addToggle(QStringLiteral("Thumbnails"), {}, true);
        header.addWidget(new QToolButton);
        header.resize(1400, 40);
        header.show();
        QVERIFY(QTest::qWaitForWindowExposed(&header));
        QTRY_VERIFY(!header.isTwoRows());
        // Narrow: the chips move down, and never hold it wider than two rows need.
        header.resize(header.minimumWidth(), 60);
        QTRY_VERIFY(header.isTwoRows());
        QVERIFY(header.minimumWidth() < 500);
        header.resize(1400, 40);
        QTRY_VERIFY(!header.isTwoRows());
    }

    void cardShowsOnlyItsButtons()
    {
        EmptyCard card;
        QPushButton *clear = card.addButton(QStringLiteral("Clear Filter"));
        QAction review(QStringLiteral("&Review Unmatched"));
        QPushButton *open = card.addButton(&review);
        QVERIFY(clear->isHidden() && open->isHidden());   // start hidden

        card.setMessage(QStringLiteral("Nothing photographed yet"), QStringLiteral("Review it."), {open});
        QCOMPARE(card.title(), QStringLiteral("Nothing photographed yet"));
        QVERIFY(!open->isHidden());
        QVERIFY(clear->isHidden());

        // It is the action: its text, its state, and triggering it.
        QSignalSpy triggered(&review, &QAction::triggered);
        open->click();
        QCOMPARE(triggered.count(), 1);
        review.setText(QStringLiteral("&Review Unmatched (3)"));
        QCOMPARE(open->text(), QStringLiteral("&Review Unmatched (3)"));
        review.setEnabled(false);
        QVERIFY(!open->isEnabled());

        // A hidden action hides its button though the message lists it
        // (Choose a Reference Tree… with no trees), and back.
        review.setVisible(false);
        QVERIFY(open->isHidden());
        card.setMessage(QStringLiteral("Again"), {}, {open});
        QVERIFY(open->isHidden());
        review.setVisible(true);
        QVERIFY(!open->isHidden());
        card.clear();
        review.setVisible(false);
        review.setVisible(true);
        QVERIFY(open->isHidden());   // not listed now
    }

    // With no tree to choose, the Tree tabs' cards say to make one.
    void noTreesSaysMakeOne()
    {
        EmptyCard card;
        QAction choose(QStringLiteral("Choose a Reference Tree…"));
        QPushButton *button = card.addButton(&choose);
        QCOMPARE(card.actionOf(button), &choose);
        QVERIFY(card.anyTrees(button));
        QCOMPARE(EmptyCard::noTreeTitle(true), QStringLiteral("Choose a reference tree"));
        choose.setVisible(false);   // no trees
        QVERIFY(!card.anyTrees(button));
        QCOMPARE(EmptyCard::noTreeTitle(false), QStringLiteral("Make a reference tree"));
        QCOMPARE(EmptyCard::noTreeEnding(false), QStringLiteral("Make one to start."));
        QVERIFY(EmptyCard::noTreeEnding(true).contains(QStringLiteral("Reference Trees panel")));
    }

    void aClearedCardDoesNotSizeTheWindow()
    {
        EmptyCard card;
        QPushButton *a = card.addButton(QStringLiteral("Choose a Reference Tree…"));
        QPushButton *b = card.addButton(QStringLiteral("New Reference Tree…"));
        card.setMessage(QStringLiteral("Choose a reference tree"), {}, {a, b});
        card.show();
        QVERIFY(QTest::qWaitForWindowExposed(&card));
        const int withButtons = card.minimumSizeHint().width();
        // Off screen (a stack's page not on show), then cleared: as narrow as
        // its text allows, not as wide as the buttons it hid.
        card.hide();
        card.clear();
        QVERIFY2(card.minimumSizeHint().width() < withButtons / 2,
                 qPrintable(QStringLiteral("%1 vs %2").arg(card.minimumSizeHint().width()).arg(withButtons)));
    }
};

QTEST_MAIN(TestTabHeader)
#include "tst_tabheader.moc"
