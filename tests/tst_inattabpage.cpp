// An iNaturalist tool's tab: single keys act on the list, keys with a
// modifier don't, / and Esc go to the filter and back, P hides the panel, the
// card takes the list's place, and the bottom row shows only when needed.

#include "ui/EmptyCard.h"
#include "ui/InatObservationPanel.h"
#include "ui/InatTabPage.h"
#include "ui/RunStrip.h"
#include "ui/TabHeader.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalSpy>
#include <QToolButton>
#include <QtTest>

using namespace pl;

class TestInatTabPage : public QObject
{
    Q_OBJECT

private slots:
    void keysAndFilter()
    {
        InatTabPage page(QStringLiteral("Filter…"));
        page.addQueryRow()->addWidget(new QLabel(QStringLiteral("Tree:")));
        auto *list = new QListWidget;
        list->addItems({QStringLiteral("a"), QStringLiteral("b")});
        page.setList(list, list);
        int downloads = 0;
        page.setKeys({{Qt::Key_D, QStringLiteral("D"), QStringLiteral("Download"), [&] { ++downloads; }},
                      {Qt::Key_Return, QStringLiteral("Enter"), QStringLiteral("Show"), [&] { downloads += 10; }}});
        page.resize(800, 500);
        page.show();
        page.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&page));
        list->setFocus();

        QTest::keyClick(list, Qt::Key_D);
        QCOMPARE(downloads, 1);
        QTest::keyClick(list, Qt::Key_D, Qt::ControlModifier);
        QCOMPARE(downloads, 1);
        QTest::keyClick(list, Qt::Key_Enter, Qt::KeypadModifier);
        QCOMPARE(downloads, 11);

        QTest::keyClick(list, Qt::Key_Slash);
        QVERIFY(page.header()->filter()->hasFocus());
        QTest::keyClick(page.header()->filter(), Qt::Key_Escape);
        QVERIFY(list->hasFocus());

        const KeySection keys = page.keySection(QStringLiteral("Download"));
        QStringList texts;
        for (const KeyHint &k : keys.keys)
            texts << k.key;
        QCOMPARE(texts, (QStringList{QStringLiteral("D"), QStringLiteral("Enter"), QStringLiteral("/")}));   // no panel: no P
    }

    void panelAndCard()
    {
        InatTabPage page(QStringLiteral("Filter…"));
        auto *list = new QListWidget;
        page.setList(list, list);
        page.setPanel(new InatObservationPanel(nullptr, nullptr));
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        auto *scroll = page.findChild<QScrollArea *>();
        QVERIFY(scroll->isVisible());

        QSignalSpy shown(&page, &InatTabPage::panelShownChanged);
        QTest::keyClick(list, Qt::Key_P);
        QCOMPARE(shown.count(), 1);
        QVERIFY(!scroll->isVisible());
        page.setPanelShown(true);   // another tab's toggle: no signal back
        QCOMPARE(shown.count(), 1);
        QVERIFY(scroll->isVisible());
        QVERIFY(page.keySection({}).keys.last().key == QStringLiteral("P"));

        QPushButton *search = page.card()->addButton(QStringLiteral("Search iNaturalist"));
        page.showCard(QStringLiteral("Not searched yet"), {}, {search});
        QVERIFY(page.isCardShown());
        QVERIFY(!list->isVisible());
        QVERIFY(search->isVisible());
        QVERIFY(!scroll->isVisible());   // nothing to show details of
        QVERIFY(!page.panelButton()->isVisible());
        page.showList();
        QVERIFY(!page.isCardShown());
        QVERIFY(list->isVisible());
        QVERIFY(scroll->isVisible());
        QVERIFY(search->isHidden());
    }

    void bottomRowOnlyWhenNeeded()
    {
        InatTabPage page({});
        QVERIFY(!page.header()->filter());
        page.setList(new QListWidget, nullptr);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        QWidget *bottom = page.runStrip()->parentWidget();
        QVERIFY(!bottom->isVisible());
        page.runStrip()->start(QStringLiteral("Checking"));
        QVERIFY(bottom->isVisible());
        page.runStrip()->finish();
        QVERIFY(!bottom->isVisible());
        page.addBottomWidget(new QPushButton(QStringLiteral("Upload")));
        QVERIFY(bottom->isVisible());
    }
};

QTEST_MAIN(TestInatTabPage)
#include "tst_inattabpage.moc"
