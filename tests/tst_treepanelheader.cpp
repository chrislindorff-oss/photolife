// The Reference Trees panel's header: the tree on show, and a menu of the
// trees, New Reference Tree… and the current tree's own items.

#include "ui/TreePanelHeader.h"

#include <QAction>
#include <QComboBox>
#include <QMenu>
#include <QtTest>

using namespace pl;

namespace {
QStringList texts(const QMenu *menu)
{
    QStringList out;
    for (const QAction *a : menu->actions())
        out << (a->isSeparator() ? QStringLiteral("--") : a->text());
    return out;
}
} // namespace

class TestTreePanelHeader : public QObject
{
    Q_OBJECT

private slots:
    void menuListsTheTrees()
    {
        QComboBox store;
        store.addItems({QStringLiteral("Orchids of Victoria"), QStringLiteral("Birds of Australia")});
        QAction newTree(QStringLiteral("New Reference Tree…"));
        TreePanelHeader header(&store);
        header.setNewTreeAction(&newTree);
        int filled = 0;
        header.setTreeItems([&filled](QMenu *menu) {
            ++filled;
            menu->addAction(QStringLiteral("Rename…"));
        });
        QCOMPARE(header.text(), QStringLiteral("Orchids of Victoria"));

        QMenu *menu = header.buildMenu();
        QCOMPARE(texts(menu), (QStringList{QStringLiteral("Orchids of Victoria"), QStringLiteral("Birds of Australia"),
                                           QStringLiteral("--"), QStringLiteral("New Reference Tree…"),
                                           QStringLiteral("--"), QStringLiteral("Rename…")}));
        QVERIFY(menu->actions().at(0)->isChecked());
        QVERIFY(!menu->actions().at(1)->isChecked());
        QCOMPARE(filled, 1);

        // Choosing a tree sets the store, and the header follows.
        menu->actions().at(1)->trigger();
        QCOMPARE(store.currentIndex(), 1);
        QCOMPARE(header.text(), QStringLiteral("Birds of Australia"));
        store.setItemText(1, QStringLiteral("Birds of Victoria"));
        QCOMPARE(header.text(), QStringLiteral("Birds of Victoria"));
    }

    void noTreesOnlyNew()
    {
        QComboBox store;
        QAction newTree(QStringLiteral("New Reference Tree…"));
        TreePanelHeader header(&store);
        header.setNewTreeAction(&newTree);
        bool filled = false;
        header.setTreeItems([&filled](QMenu *) { filled = true; });
        QCOMPARE(header.text(), QStringLiteral("No reference tree"));
        QCOMPARE(texts(header.buildMenu()), QStringList{QStringLiteral("New Reference Tree…")});
        QVERIFY(!filled);

        store.addItem(QStringLiteral("Orchids of Victoria"));   // a combo selects its first item
        QCOMPARE(header.text(), QStringLiteral("Orchids of Victoria"));
        store.clear();
        QCOMPARE(header.text(), QStringLiteral("No reference tree"));
    }
};

QTEST_MAIN(TestTreePanelHeader)
#include "tst_treepanelheader.moc"
