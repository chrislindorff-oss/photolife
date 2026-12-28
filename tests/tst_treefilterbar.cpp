// The Reference Trees panel's filters: chips while two rows hold them, one
// Filters button with a pop-up of the same filters when narrower.

#include "ui/TreeFilterBar.h"

#include <QAction>
#include <QCheckBox>
#include <QFrame>
#include <QMenu>
#include <QPushButton>
#include <QSignalSpy>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtTest>

using namespace pl;

class TestTreeFilterBar : public QObject
{
    Q_OBJECT

private:
    struct Fixture {
        QWidget host;
        TreeFilterBar *bar = nullptr;
        QAction photographed{QStringLiteral("Photographed")};
        QAction seen{QStringLiteral("Seen")};
        QMenu coverage;
        QMenu taken;
        QMenu ranks;
        int coverageId = -1, takenId = -1, whereId = -1, ranksId = -1;
        int whereClicks = 0;
        QWidget *whereAnchor = nullptr;

        Fixture()
        {
            auto *layout = new QVBoxLayout(&host);
            layout->setContentsMargins(0, 0, 0, 0);
            bar = new TreeFilterBar(&host);
            layout->addWidget(bar);
            layout->addStretch();
            photographed.setCheckable(true);
            seen.setCheckable(true);
            coverage.addAction(QStringLiteral("All coverage"));
            bar->addToggle(&photographed);
            bar->addToggle(&seen, false);
            coverageId = bar->addMenu(QStringLiteral("Coverage"), &coverage);
            takenId = bar->addMenu(QStringLiteral("Taken"), &taken);
            whereId = bar->addButton(QStringLiteral("Where"), [this](QWidget *anchor) {
                ++whereClicks;
                whereAnchor = anchor;
            });
            ranksId = bar->addMenu(QStringLiteral("Ranks"), &ranks);
        }
        void showAt(int width)
        {
            host.resize(width, 200);
            host.show();
            QVERIFY(QTest::qWaitForWindowExposed(&host));
            QCoreApplication::processEvents();
        }
    };

private slots:
    void chipsWhenWideFiltersWhenNarrow()
    {
        Fixture f;
        f.showAt(1200);
        QVERIFY(!f.bar->isPopupMode());
        QVERIFY(f.bar->chip(f.coverageId)->isVisible());
        QVERIFY(!f.bar->filtersButton()->isVisible());
        const int oneRow = f.bar->height();

        // Two rows still take chips.
        int twoRows = 1200;
        while (f.bar->rowsFor(twoRows) < 2)
            twoRows -= 10;
        f.showAt(twoRows);
        QVERIFY(!f.bar->isPopupMode());
        QVERIFY(f.bar->height() > oneRow);

        // Three would: the Filters button instead.
        f.showAt(f.bar->chip(f.coverageId)->sizeHint().width() + 20);
        QVERIFY(f.bar->rowsFor(f.bar->width()) > 2);
        QVERIFY(f.bar->isPopupMode());
        QVERIFY(f.bar->filtersButton()->isVisible());
        QVERIFY(!f.bar->chip(f.coverageId)->isVisible());
        QCOMPARE(f.bar->height(), f.bar->filtersButton()->sizeHint().height());
    }

    void countFollowsTheFilters()
    {
        Fixture f;
        f.showAt(200);
        QCOMPARE(f.bar->activeCount(), 0);
        QVERIFY(f.bar->filtersButton()->text().startsWith(QStringLiteral("Filters ")));
        f.photographed.setChecked(true);
        f.seen.setChecked(true);   // a column, not a filter
        QCOMPARE(f.bar->activeCount(), 1);
        f.bar->setValue(f.takenId, QStringLiteral("2025"), true);
        QCOMPARE(f.bar->activeCount(), 2);
        QVERIFY(f.bar->filtersButton()->text().startsWith(QStringLiteral("Filters · 2")));
        QCOMPARE(f.bar->chip(f.takenId)->text(), QStringLiteral("2025 ▾"));
        QVERIFY(f.bar->chip(f.takenId)->property("active").toBool());
        f.bar->setValue(f.takenId, QStringLiteral("Any time"), false);
        QCOMPARE(f.bar->chip(f.takenId)->text(), QStringLiteral("Taken ▾"));
        QCOMPARE(f.bar->activeCount(), 1);
    }

    void popupWorksTheSameFilters()
    {
        Fixture f;
        f.showAt(200);
        QVERIFY(f.bar->isPopupMode());
        f.bar->setValue(f.whereId, QStringLiteral("Anywhere"), false);
        QFrame *popup = f.bar->showPopup();
        QVERIFY(popup->isVisible());

        // A tick box is the action.
        QCheckBox *photographed = nullptr;
        for (QCheckBox *box : popup->findChildren<QCheckBox *>())
            if (box->text() == QStringLiteral("Photographed"))
                photographed = box;
        QVERIFY(photographed);
        photographed->click();
        QVERIFY(f.photographed.isChecked());
        f.photographed.setChecked(false);
        QVERIFY(!photographed->isChecked());

        // Values show, and follow.
        auto *where = popup->findChild<QToolButton *>(QStringLiteral("value%1").arg(f.whereId));
        QVERIFY(where);
        QCOMPARE(where->text(), QStringLiteral("Anywhere ▾"));
        f.bar->setValue(f.whereId, QStringLiteral("Victoria"), true);
        QCOMPARE(where->text(), QStringLiteral("Victoria ▾"));
        auto *coverage = popup->findChild<QToolButton *>(QStringLiteral("value%1").arg(f.coverageId));
        QVERIFY(coverage);
        QCOMPARE(coverage->menu(), &f.coverage);

        // Where's picker opens from the Filters button, the pop-up closed.
        where->click();
        QCOMPARE(f.whereClicks, 1);
        QCOMPARE(f.whereAnchor, static_cast<QWidget *>(f.bar->filtersButton()));
        QVERIFY(!popup->isVisible());

        // Clear Filters.
        popup = f.bar->showPopup();
        auto *clear = popup->findChild<QPushButton *>(QStringLiteral("clearFilters"));
        QVERIFY(clear && clear->isEnabled());
        QSignalSpy cleared(f.bar, &TreeFilterBar::clearRequested);
        clear->click();
        QCOMPARE(cleared.count(), 1);
        QVERIFY(!popup->isVisible());
    }

    void whereChipOpensBesideItself()
    {
        Fixture f;
        f.showAt(1200);
        f.bar->chip(f.whereId)->click();
        QCOMPARE(f.whereAnchor, static_cast<QWidget *>(f.bar->chip(f.whereId)));
    }
};

QTEST_MAIN(TestTreeFilterBar)
#include "tst_treefilterbar.moc"
