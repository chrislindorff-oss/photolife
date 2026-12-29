// A Reference Tree tab's species list beside the panel: the panel follows the
// current row, the single keys ask for their action, / and Esc go to the
// filter and back, and P (or Panel) shows or hides the panel.

#include "ui/TaxonListPage.h"
#include "ui/TabHeader.h"

#include <QApplication>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalSpy>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtTest>

using namespace pl;
using Action = TaxonPanel::Action;

class TestTaxonListPage : public QObject
{
    Q_OBJECT

private:
    struct Page
    {
        std::unique_ptr<TaxonListPage> page;
        TabHeader *header = nullptr;
        QTreeWidget *list = nullptr;
        TaxonPanel *panel = nullptr;
    };

    static Page make(bool withPanel)
    {
        Page p;
        auto *content = new QWidget;
        auto *layout = new QVBoxLayout(content);
        p.header = new TabHeader(QStringLiteral("Filter…"), content);
        p.list = new QTreeWidget(content);
        p.list->setHeaderHidden(true);
        for (const auto &[id, name] : QList<QPair<qint64, QString>>{{900013, QStringLiteral("Caladenia fuscata")},
                                                                     {900022, QStringLiteral("Diuris chryseopsis")}}) {
            auto *item = new QTreeWidgetItem(p.list, {name});
            item->setData(0, Qt::UserRole, id);
        }
        layout->addWidget(p.header);
        layout->addWidget(p.list);
        p.panel = withPanel ? new TaxonPanel(nullptr) : nullptr;
        p.page = std::make_unique<TaxonListPage>(content, p.header, p.panel);
        p.page->addList(p.list, Qt::UserRole);
        p.page->setInfoSource([](qint64 id) {
            TaxonPanel::Info info;
            info.name = id == 900013 ? QStringLiteral("Caladenia fuscata") : QStringLiteral("Diuris chryseopsis");
            return info;
        });
        p.page->resize(900, 500);
        p.page->show();
        return p;
    }

    static void press(QWidget *w, int key, Qt::KeyboardModifiers mods = Qt::NoModifier)
    {
        QTest::keyClick(w, Qt::Key(key), mods);
    }

private slots:
    void initTestCase()
    {
        // Single keys must reach the list, not move the selection by
        // type-ahead: the page takes them first.
        QApplication::setKeyboardInputInterval(0);
    }

    void thePanelFollowsTheRow()
    {
        Page p = make(true);
        QVERIFY(QTest::qWaitForWindowExposed(p.page.get()));
        QVERIFY(p.panel->isEmptyShown());
        p.list->setCurrentItem(p.list->topLevelItem(1));
        QCOMPARE(p.page->currentTaxon(), qint64(900022));
        QCOMPARE(p.panel->title(), QStringLiteral("Diuris chryseopsis"));
        QCOMPARE(p.panel->inatId(), qint64(900022));
    }

    void singleKeys()
    {
        Page p = make(true);
        QVERIFY(QTest::qWaitForWindowExposed(p.page.get()));
        p.list->setCurrentItem(p.list->topLevelItem(0));
        QSignalSpy asked(p.page.get(), &TaxonListPage::actionRequested);
        press(p.list, Qt::Key_Return);
        press(p.list, Qt::Key_S);
        press(p.list, Qt::Key_Space);
        press(p.list, Qt::Key_O);
        QCOMPARE(asked.count(), 4);
        const QList<Action> expected{Action::ShowInTree, Action::ShowPhotos, Action::ViewLarger, Action::OpenInat};
        for (int i = 0; i < 4; ++i) {
            QCOMPARE(asked.at(i).at(0).value<Action>(), expected.at(i));
            QCOMPARE(asked.at(i).at(1).toLongLong(), qint64(900013));
        }
        // With a modifier, a key is the list's (or a menu's), not the page's.
        press(p.list, Qt::Key_S, Qt::ControlModifier);
        QCOMPARE(asked.count(), 4);
        // So is the panel's button.
        p.panel->button(Action::ShowInTree)->click();
        QCOMPARE(asked.count(), 5);
        QCOMPARE(asked.last().at(1).toLongLong(), qint64(900013));
    }

    void slashAndEscape()
    {
        Page p = make(true);
        p.page->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(p.page.get()));
        p.list->setFocus();
        press(p.list, Qt::Key_Slash);
        QVERIFY(p.header->filter()->hasFocus());
        press(p.header->filter(), Qt::Key_Escape);
        QVERIFY(p.list->hasFocus());
    }

    void pHidesThePanel()
    {
        Page p = make(true);
        QVERIFY(QTest::qWaitForWindowExposed(p.page.get()));
        auto *scroll = p.page->findChild<QScrollArea *>();
        QVERIFY(scroll && scroll->isVisible());
        QSignalSpy shown(p.page.get(), &TaxonListPage::panelShownChanged);
        press(p.list, Qt::Key_P);
        QCOMPARE(shown.count(), 1);
        QCOMPARE(shown.first().first().toBool(), false);
        QVERIFY(!scroll->isVisible());
        QVERIFY(!p.page->panelButton()->isChecked());
        p.page->panelButton()->click();
        QVERIFY(scroll->isVisible());

        // From the window (another page toggled it): no signal back.
        p.page->setPanelShown(false);
        QCOMPARE(shown.count(), 2);   // just the click's
        QVERIFY(!scroll->isVisible());
        p.page->setPanelShown(true);

        // Behind an empty card: hidden whatever the setting, and P leaves it be.
        p.page->setPanelSuppressed(true);
        QVERIFY(!scroll->isVisible());
        press(p.list, Qt::Key_P);
        QCOMPARE(shown.count(), 2);
        p.page->setPanelSuppressed(false);
        QVERIFY(scroll->isVisible());
    }

    void withoutAPanel()
    {
        Page p = make(false);
        QVERIFY(QTest::qWaitForWindowExposed(p.page.get()));
        QVERIFY(!p.page->panelButton());
        p.list->setCurrentItem(p.list->topLevelItem(1));
        QSignalSpy asked(p.page.get(), &TaxonListPage::actionRequested);
        press(p.list, Qt::Key_Return);
        press(p.list, Qt::Key_P);   // nothing to hide
        QCOMPARE(asked.count(), 1);
        QCOMPARE(asked.first().at(1).toLongLong(), qint64(900022));
    }

    // The Map: no list, but the tree's selection -- the panel shows it, and
    // the keys on the map act on it.
    void aSourceThatIsntAList()
    {
        auto *content = new QWidget;
        auto *layout = new QVBoxLayout(content);
        auto *header = new TabHeader(QString(), content);   // no filter
        auto *map = new QWidget(content);
        map->setFocusPolicy(Qt::ClickFocus);
        layout->addWidget(header);
        layout->addWidget(map, 1);
        auto *panel = new TaxonPanel(nullptr);
        TaxonListPage page(content, header, panel);
        qint64 selected = 0;
        page.addSource(map, [&selected] { return selected; });
        page.setInfoSource([](qint64) {
            TaxonPanel::Info info;
            info.name = QStringLiteral("Caladenia");
            info.rank = QStringLiteral("genus");
            return info;
        });
        panel->setEmptyText(QStringLiteral("Select a taxon in the tree"));
        panel->setFilterKey(false);
        page.resize(900, 500);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));

        QVERIFY(panel->isEmptyShown());
        QCOMPARE(panel->emptyText(), QStringLiteral("Select a taxon in the tree"));
        // No "/ filter" chip: the map has no filter.
        QStringList chipKeys;
        for (const KeyChips *chips : panel->findChildren<KeyChips *>())
            for (const KeyHint &k : chips->keys())
                chipKeys << k.key;
        QVERIFY(!chipKeys.contains(QStringLiteral("/")));
        QVERIFY(chipKeys.contains(QStringLiteral("P")));

        selected = 47605;
        page.refreshPanel();   // the window calls it when the tree's selection changes
        QCOMPARE(page.currentTaxon(), qint64(47605));
        QCOMPARE(panel->title(), QStringLiteral("Caladenia"));

        QSignalSpy asked(&page, &TaxonListPage::actionRequested);
        press(map, Qt::Key_S);
        press(map, Qt::Key_O);
        QCOMPARE(asked.count(), 2);
        QCOMPARE(asked.at(0).at(0).value<Action>(), Action::ShowPhotos);
        QCOMPARE(asked.at(1).at(1).toLongLong(), qint64(47605));
        press(map, Qt::Key_Slash);   // no filter: not the page's
        QCOMPARE(asked.count(), 2);
        press(map, Qt::Key_P);
        QVERIFY(!page.panelButton()->isChecked());
    }

    void theKeysWindowSection()
    {
        const KeySection s = TaxonListPage::keySection();
        QCOMPARE(s.title, QStringLiteral("In the species lists"));
        QStringList keys;
        for (const KeyHint &k : s.keys)
            keys << k.key;
        QCOMPARE(keys, (QStringList{QStringLiteral("Enter"), QStringLiteral("S"), QStringLiteral("Space"),
                                    QStringLiteral("O"), QStringLiteral("/"), QStringLiteral("P")}));
    }
};

QTEST_MAIN(TestTaxonListPage)
#include "tst_taxonlistpage.moc"
