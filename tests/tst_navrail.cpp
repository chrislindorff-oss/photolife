// The nav rail: its buttons are the views' own actions (rail and menu move
// together, one view at a time, a hidden view has no button), the foot's
// toggle follows its dock, and the catalogue tile shows what it's given.

#include "ui/NavRail.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QDockWidget>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QtTest>

using namespace pl;

class TestNavRail : public QObject
{
    Q_OBJECT

private:
    struct Window
    {
        QMainWindow main;
        QMenu *view = nullptr;
        QActionGroup *group = nullptr;
        QList<QAction *> views;
        NavRail *rail = nullptr;
        QDockWidget *dock = nullptr;
    };

    static void build(Window &w)
    {
        w.view = w.main.menuBar()->addMenu(QStringLiteral("&View"));
        w.group = new QActionGroup(&w.main);
        w.group->setExclusive(true);
        for (const QString &name : {QStringLiteral("&Reference Tree"), QStringLiteral("&All Library Photos"),
                                    QStringLiteral("&iNaturalist")}) {
            QAction *a = w.view->addAction(name);
            a->setCheckable(true);
            w.group->addAction(a);
            w.views << a;
        }
        w.main.setCentralWidget(new QLabel(QStringLiteral("centre")));
        w.rail = new NavRail(&w.main);
        w.main.addToolBar(Qt::LeftToolBarArea, w.rail);
        w.rail->addView(w.views[0], icons::Id::Tree, QStringLiteral("Tree"));
        w.rail->addView(w.views[1], icons::Id::Library, QStringLiteral("Library"));
        w.rail->addView(w.views[2], icons::Id::Inat, QStringLiteral("iNat"));
        w.dock = new QDockWidget(QStringLiteral("Getting Started"), &w.main);
        w.main.addDockWidget(Qt::RightDockWidgetArea, w.dock);
        w.rail->addFootToggle(w.dock->toggleViewAction(), icons::Id::Guide, QStringLiteral("Guide"));
        w.views[1]->setChecked(true);
        w.main.resize(700, 500);
        w.main.show();
        QCoreApplication::processEvents();
    }

private slots:
    void railAndMenuMoveTogether()
    {
        Window w;
        build(w);
        QToolButton *tree = w.rail->buttonFor(w.views[0]);
        QToolButton *library = w.rail->buttonFor(w.views[1]);
        QVERIFY(tree && library);
        QVERIFY(library->isChecked());
        QCOMPARE(w.rail->toolButtonStyle(), Qt::ToolButtonTextUnderIcon);
        QCOMPARE(w.rail->objectName(), QStringLiteral("navRail"));

        tree->click();   // the rail switches...
        QVERIFY(w.views[0]->isChecked());
        QVERIFY(!w.views[1]->isChecked());
        QVERIFY(!library->isChecked());

        w.views[2]->trigger();   // ...and the menu shows on the rail
        QVERIFY(w.rail->buttonFor(w.views[2])->isChecked());
        QVERIFY(!tree->isChecked());
    }

    void shortLabelsIconsAndFullTooltips()
    {
        Window w;
        build(w);
        QCOMPARE(w.views[0]->iconText(), QStringLiteral("Tree"));
        QCOMPARE(w.rail->buttonFor(w.views[0])->text(), QStringLiteral("Tree"));
        QCOMPARE(w.views[0]->text(), QStringLiteral("&Reference Tree"));       // the menu's own
        QCOMPARE(w.views[0]->toolTip(), QStringLiteral("Reference Tree"));     // not the short label
        QVERIFY(!w.views[0]->icon().isNull());
        QVERIFY(!w.views[0]->isIconVisibleInMenu());
    }

    void hiddenViewHasNoButton()
    {
        Window w;
        build(w);
        QToolButton *inat = w.rail->buttonFor(w.views[2]);
        QVERIFY(inat->isVisible());
        w.views[2]->setVisible(false);   // e.g. Basic mode
        QCoreApplication::processEvents();
        QVERIFY(!inat->isVisible());
        w.views[2]->setVisible(true);
        QCoreApplication::processEvents();
        QVERIFY(inat->isVisible());
    }

    void footToggleFollowsItsDock()
    {
        Window w;
        build(w);
        QToolButton *guide = w.rail->buttonFor(w.dock->toggleViewAction());
        QVERIFY(guide);
        QCOMPARE(guide->text(), QStringLiteral("Guide"));
        QVERIFY(guide->isChecked());
        guide->click();
        QVERIFY(!w.dock->isVisible());
        w.dock->show();
        QVERIFY(guide->isChecked());
        // At the foot: below the views.
        QVERIFY(guide->geometry().top() > w.rail->buttonFor(w.views[2])->geometry().bottom());
    }

    void catalogueTile()
    {
        Window w;
        build(w);
        CatalogueTile *tile = w.rail->catalogueTile();
        QVERIFY(tile);
        w.rail->setCatalogueVisible(true);
        QCoreApplication::processEvents();
        QVERIFY(tile->isVisible());
        tile->setCatalogue(false, QStringLiteral("Local"), QColor(Qt::green), QStringLiteral("LOCAL CATALOGUE\nmore"));
        QCOMPARE(tile->text(), QStringLiteral("Local"));
        QCOMPARE(tile->dot(), QColor(Qt::green));
        QVERIFY(!tile->isServer());
        QCOMPARE(tile->accessibleName(), QStringLiteral("LOCAL CATALOGUE"));

        tile->setCatalogue(true, QStringLiteral("A very long server catalogue name indeed"), QColor(Qt::red),
                           QStringLiteral("Server"));
        QVERIFY(tile->isServer());
        QVERIFY(tile->text().size() < 40);   // elided for the rail
        QVERIFY(tile->text().endsWith(QChar(0x2026)));

        w.rail->setCatalogueVisible(false);
        QCoreApplication::processEvents();
        QVERIFY(!tile->isVisible());
    }
};

QTEST_MAIN(TestNavRail)
#include "tst_navrail.moc"
