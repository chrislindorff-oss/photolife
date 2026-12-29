// A photo grid's page: the size slider (and Ctrl+wheel, Ctrl+=), the
// single keys, the Panel button and P, and the panel following the selection.

#include "model/CaptureListModel.h"
#include "ui/CaptureGridPage.h"

#include <QApplication>
#include <QMenu>
#include <QListView>
#include <QScrollArea>
#include <QSignalSpy>
#include <QSlider>
#include <QStandardItemModel>
#include <QToolButton>
#include <QWheelEvent>
#include <QtTest>

using namespace pl;
using model::CaptureListModel;
using Action = CapturePanel::Action;

class TestCaptureGridPage : public QObject
{
    Q_OBJECT

private:
    static QStandardItemModel *photos(QObject *parent)
    {
        auto *m = new QStandardItemModel(parent);
        for (int i = 0; i < 4; ++i) {
            auto *item = new QStandardItem(QStringLiteral("DSC_%1").arg(4100 + i));
            item->setData(item->text(), CaptureListModel::DisplayNameRole);
            item->setData(QStringLiteral("2026-12-20T07:%1:00").arg(10 + i), CaptureListModel::CapturedOnRole);
            item->setData(QStringLiteral("/photos/2026-12-20"), CaptureListModel::FolderPathRole);
            m->appendRow(item);
        }
        return m;
    }

    static QListView *grid(QStandardItemModel *model)
    {
        auto *g = new QListView;
        g->setModel(model);
        g->setViewMode(QListView::IconMode);
        g->setSelectionMode(QAbstractItemView::ExtendedSelection);
        return g;
    }

    static Action lastAction(const QSignalSpy &spy)
    {
        return spy.constLast().at(0).value<Action>();
    }

private slots:
    void initTestCase()
    {
        qputenv("PHOTOLIFE_SYSTEM_THEME", "light");
    }

    void thumbnailSize()
    {
        CaptureGridPage page(grid(photos(this)));
        page.resize(1000, 700);
        page.show();
        QVERIFY(QTest::qWaitForWindowActive(&page));
        QSignalSpy changed(&page, &CaptureGridPage::thumbSizeChanged);
        auto *slider = page.findChild<QSlider *>();
        QVERIFY(slider);

        // The slider snaps to 16 px, and sets the icons and the cells.
        slider->setValue(200);
        QCOMPARE(page.thumbSize(), 208);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(page.grid()->iconSize(), QSize(208, 208));
        page.setCaptionLines(2);
        QCOMPARE(page.grid()->gridSize(), QSize(228, 208 + 20 + 32));

        // Bounded.
        page.setThumbSize(40);
        QCOMPARE(page.thumbSize(), CaptureGridPage::kMinThumb);
        page.setThumbSize(1000);
        QCOMPARE(page.thumbSize(), CaptureGridPage::kMaxThumb);
        QCOMPARE(slider->value(), CaptureGridPage::kMaxThumb);

        // Ctrl+wheel and Ctrl+-, Ctrl+= step it; at the top it stays.
        QWidget *viewport = page.grid()->viewport();
        QWheelEvent down(QPointF(10, 10), viewport->mapToGlobal(QPointF(10, 10)), QPoint(), QPoint(0, -120),
                         Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(viewport, &down);
        QCOMPARE(page.thumbSize(), 240);
        page.grid()->setFocus();
        QTest::keyClick(page.grid(), Qt::Key_Minus, Qt::ControlModifier);
        QCOMPARE(page.thumbSize(), 224);
        QTest::keyClick(page.grid(), Qt::Key_Equal, Qt::ControlModifier);
        QTest::keyClick(page.grid(), Qt::Key_Equal, Qt::ControlModifier);
        QTest::keyClick(page.grid(), Qt::Key_Equal, Qt::ControlModifier);
        QCOMPARE(page.thumbSize(), CaptureGridPage::kMaxThumb);
        QCOMPARE(changed.constLast().at(0).toInt(), CaptureGridPage::kMaxThumb);
    }

    // The Sort button: four orders in its menu; a choice relabels it and
    // says so, setSort() (from the settings) relabels it quietly.
    void sortButton()
    {
        CaptureGridPage page(grid(photos(this)));
        auto *sort = page.findChild<QToolButton *>(QStringLiteral("gridSort"));
        QVERIFY(sort && sort->menu());
        QCOMPARE(sort->text(), QStringLiteral("Newest first \u25BE"));
        QStringList choices;
        for (QAction *a : sort->menu()->actions())
            choices << a->text();
        QCOMPARE(choices, (QStringList{"Newest first", "Oldest first", "Species A\u2013Z", "Common name A\u2013Z"}));
        QVERIFY(sort->menu()->actions().first()->isChecked());

        QSignalSpy changed(&page, &CaptureGridPage::sortChanged);
        sort->menu()->actions().at(2)->trigger();
        QCOMPARE(changed.count(), 1);
        QCOMPARE(changed.constLast().at(0).toInt(), 2);
        QCOMPARE(page.sort(), 2);
        QCOMPARE(sort->text(), QStringLiteral("Species A\u2013Z \u25BE"));
        sort->menu()->actions().at(2)->trigger();   // the same again: nothing new
        QCOMPARE(changed.count(), 1);

        page.setSort(1);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(sort->text(), QStringLiteral("Oldest first \u25BE"));
        QVERIFY(sort->menu()->actions().at(1)->isChecked());
        page.setSort(9);   // out of range: the last
        QCOMPARE(page.sort(), 3);
    }

    void singleKeys()
    {
        CaptureGridPage page(grid(photos(this)));
        page.show();
        QSignalSpy asked(&page, &CaptureGridPage::actionRequested);
        QListView *g = page.grid();
        g->setCurrentIndex(g->model()->index(0, 0));

        const QList<QPair<int, Action>> keys{{Qt::Key_V, Action::FullSize},
                                             {Qt::Key_Space, Action::FullSize},
                                             {Qt::Key_B, Action::BestShot},
                                             {Qt::Key_L, Action::SetLocation},
                                             {Qt::Key_M, Action::MatchInat},
                                             {Qt::Key_O, Action::Reveal}};
        for (const auto &[key, action] : keys) {
            QTest::keyClick(g, Qt::Key(key));
            QCOMPARE(lastAction(asked), action);
        }
        QCOMPARE(asked.count(), int(keys.size()));

        // With Ctrl, or M in Basic: nothing.
        QTest::keyClick(g, Qt::Key_B, Qt::ControlModifier);
        page.setAdvanced(false);
        QTest::keyClick(g, Qt::Key_M);
        QCOMPARE(asked.count(), int(keys.size()));
        // Space didn't select anything either: the selection is as it was.
        QCOMPARE(g->currentIndex().row(), 0);
    }

    void panelToggleAndSelection()
    {
        CaptureGridPage page(grid(photos(this)));
        page.resize(1000, 700);
        page.show();
        QSignalSpy toggled(&page, &CaptureGridPage::panelShownChanged);
        auto *scroll = page.findChild<QScrollArea *>();
        QVERIFY(scroll && scroll->isVisible());

        // The panel follows the selection.
        QListView *g = page.grid();
        g->setCurrentIndex(g->model()->index(2, 0));
        QCOMPARE(page.panel()->title(), QStringLiteral("DSC_4102"));
        g->selectionModel()->select(QItemSelection(g->model()->index(0, 0), g->model()->index(3, 0)),
                                    QItemSelectionModel::Select);
        QCOMPARE(page.panel()->title(), QStringLiteral("4 photos selected"));

        // P hides it, and says so (every grid follows, in MainWindow).
        QTest::keyClick(g, Qt::Key_P);
        QCOMPARE(toggled.count(), 1);
        QCOMPARE(toggled.constLast().at(0).toBool(), false);
        QVERIFY(!page.panelShown());
        QVERIFY(!scroll->isVisible());
        // Shown from outside (another grid's toggle): no signal back.
        page.setPanelShown(true);
        QVERIFY(scroll->isVisible());
        QCOMPARE(toggled.count(), 1);
        QVERIFY(page.findChild<QToolButton *>()->isChecked());

        // Suppressed (the Library's empty card): hidden, whatever the setting.
        page.setPanelSuppressed(true);
        QVERIFY(!scroll->isVisible());
        page.setPanelSuppressed(false);
        QVERIFY(scroll->isVisible());
    }
};

QTEST_MAIN(TestCaptureGridPage)
#include "tst_capturegridpage.moc"
