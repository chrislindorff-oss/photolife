// A tab's empty card: only the buttons its message lists show, and in the
// narrow Reference Trees panel (compact) it fills the width with its buttons
// one above the other.

#include "ui/EmptyCard.h"

#include <QAction>
#include <QPushButton>
#include <QtTest>

using namespace pl;

class TestEmptyCard : public QObject
{
    Q_OBJECT

private slots:
    void onlyTheListedButtonsShow()
    {
        EmptyCard card;
        QPushButton *a = card.addButton(QStringLiteral("Clear Filter"));
        QPushButton *b = card.addButton(QStringLiteral("Show Subspecies"));
        card.resize(600, 400);
        card.show();
        QVERIFY(QTest::qWaitForWindowExposed(&card));
        card.setMessage(QStringLiteral("No species match"), {}, {a});
        QVERIFY(a->isVisible());
        QVERIFY(!b->isVisible());
        card.clear();
        QVERIFY(!a->isVisible());
        QCOMPARE(card.title(), QString());
    }

    void compactInANarrowPanel()
    {
        QAction newTree(QStringLiteral("New Reference Tree…"));
        QAction choose(QStringLiteral("Choose a Reference Tree…"));
        EmptyCard card;
        card.setCompact(true);
        QPushButton *c = card.addButton(&choose);
        QPushButton *n = card.addButton(&newTree);
        card.setMessage(QStringLiteral("Choose a reference tree"),
                        QStringLiteral("Pick one of your trees above, or make a new one."), {c, n});
        card.resize(260, 500);
        card.show();
        QVERIFY(QTest::qWaitForWindowExposed(&card));
        // One above the other, each whole.
        QVERIFY(n->geometry().top() > c->geometry().bottom());
        for (QPushButton *b : {c, n})
            QVERIFY(b->width() >= b->sizeHint().width());
        // The card takes the width it has, less little.
        auto *frame = card.findChild<QWidget *>(QStringLiteral("emptyCard"));
        QVERIFY(frame);
        QVERIFY(frame->width() >= 260 - 20);

        // A hidden action hides its button, even listed.
        choose.setVisible(false);
        QVERIFY(!c->isVisible());
        QVERIFY(n->isVisible());
    }
};

QTEST_MAIN(TestEmptyCard)
#include "tst_emptycard.moc"
