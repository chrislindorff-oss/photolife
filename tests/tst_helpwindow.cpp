#include <QtTest>

#include <QLabel>
#include <QLineEdit>
#include <QScrollBar>
#include <QTextBrowser>
#include <QTreeWidget>

#include "TestHome.h"
#include "settings/Settings.h"
#include "ui/HelpWindow.h"
#include "ui/ThemeManager.h"

using namespace pl;

class TestHelpWindow : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { testhome::use(); }
    void loadsBundledHelp();
    void contentsFromTheHeadings();
    void searchFindsAndCounts();
    void contentsFilterAsYouType();
    void geometryRemembered();
    void screenshots();
    void showPageScrollsToAnchor();
    void catalogueDiagramIsBundledAndShown();
};

void TestHelpWindow::loadsBundledHelp()
{
    HelpWindow window;
    auto *browser = window.findChild<QTextBrowser *>();
    QVERIFY(browser);

    const QString text = browser->toPlainText();
    QVERIFY(text.contains(QStringLiteral("PhotoLife Help")));
    QVERIFY(text.contains(QStringLiteral("Match Library")));
    QVERIFY(text.contains(QStringLiteral("Review")));
}

void TestHelpWindow::showPageScrollsToAnchor()
{
    HelpWindow window;
    window.showPage(QStringLiteral("shortcuts"));   // must not crash on a known anchor
    window.showPage(QStringLiteral("does-not-exist"));
    QVERIFY(true);
}

void TestHelpWindow::catalogueDiagramIsBundledAndShown()
{
    const QImage image(QStringLiteral(":/help/catalogues.png"));
    QVERIFY(!image.isNull());
    QCOMPARE(image.size(), QSize(2800, 1680));

    // The page refers to it, and the help viewer finds it from there.
    HelpWindow window;
    auto *browser = window.findChild<QTextBrowser *>();
    QVERIFY(browser->toHtml().contains(QStringLiteral("catalogues.png")));
    const QVariant loaded =
        browser->loadResource(QTextDocument::ImageResource, QUrl(QStringLiteral("catalogues.png")));
    QVERIFY(loaded.isValid());
}

namespace {
QTreeWidgetItem *contentsItem(QTreeWidget *tree, const QString &title)
{
    const auto found = tree->findItems(title, Qt::MatchExactly | Qt::MatchRecursive);
    return found.isEmpty() ? nullptr : found.first();
}
} // namespace

void TestHelpWindow::contentsFromTheHeadings()
{
    HelpWindow window;
    auto *tree = window.findChild<QTreeWidget *>(QStringLiteral("helpContents"));
    auto *page = window.findChild<QTextBrowser *>(QStringLiteral("helpPage"));
    QVERIFY(tree && page);
    QVERIFY(tree->topLevelItemCount() > 20);
    QCOMPARE(tree->topLevelItem(0)->text(0), QStringLiteral("The workflow at a glance"));
    QVERIFY(!contentsItem(tree, QStringLiteral("Contents")));   // the page's own list isn't repeated

    // An h3 sits under its h2.
    QTreeWidgetItem *treeFiles = contentsItem(tree, QStringLiteral("Exporting and importing a tree"));
    QVERIFY(treeFiles && treeFiles->parent());
    QCOMPARE(treeFiles->parent()->text(0), QStringLiteral("2. Build a reference tree"));

    // Clicking a heading goes there, and Back comes back.
    window.resize(900, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QTreeWidgetItem *shortcuts = contentsItem(tree, QStringLiteral("Keyboard shortcuts"));
    QVERIFY(shortcuts);
    emit tree->itemClicked(shortcuts, 0);
    QCOMPARE(page->source().fragment(), QStringLiteral("shortcuts"));
    QTRY_VERIFY(page->verticalScrollBar()->value() > 0);
    QVERIFY(page->isBackwardAvailable());

    // showPage(anchor) still works.
    window.showPage(QStringLiteral("workflow"));
    QVERIFY(page->verticalScrollBar()->value() < page->verticalScrollBar()->maximum());
}

void TestHelpWindow::searchFindsAndCounts()
{
    HelpWindow window;
    auto *count = window.findChild<QLabel *>(QStringLiteral("helpMatches"));
    auto *box = window.findChild<QLineEdit *>(QStringLiteral("helpSearch"));
    auto *page = window.findChild<QTextBrowser *>(QStringLiteral("helpPage"));
    window.search(QStringLiteral("GPX"));
    const int n = window.matchCount();
    QVERIFY(n > 2);
    QCOMPARE(window.currentMatch(), 0);
    QCOMPARE(count->text(), QStringLiteral("1 of %1").arg(n));
    QCOMPARE(page->textCursor().selectedText().toLower(), QStringLiteral("gpx"));

    QTest::keyClick(box, Qt::Key_Return);
    QCOMPARE(window.currentMatch(), 1);
    QCOMPARE(count->text(), QStringLiteral("2 of %1").arg(n));
    QTest::keyClick(box, Qt::Key_Return, Qt::ShiftModifier);
    QTest::keyClick(box, Qt::Key_Return, Qt::ShiftModifier);
    QCOMPARE(window.currentMatch(), n - 1);   // wraps round
    QCOMPARE(count->text(), QStringLiteral("%1 of %1").arg(n));

    window.search(QStringLiteral("zzqxnotthere"));
    QCOMPARE(window.matchCount(), 0);
    QCOMPARE(count->text(), QStringLiteral("No matches"));
    QTest::keyClick(box, Qt::Key_Escape);
    QVERIFY(box->text().isEmpty());
    QVERIFY(count->text().isEmpty());
}

void TestHelpWindow::contentsFilterAsYouType()
{
    HelpWindow window;
    auto *tree = window.findChild<QTreeWidget *>(QStringLiteral("helpContents"));
    auto visible = [tree] {
        int n = 0;
        for (QTreeWidgetItemIterator it(tree, QTreeWidgetItemIterator::NotHidden); *it; ++it)
            ++n;
        return n;
    };
    const int all = visible();
    window.search(QStringLiteral("GPX"));
    QVERIFY(visible() < all);
    QTreeWidgetItem *organise = contentsItem(tree, QStringLiteral("Organise new photos"));
    QVERIFY(organise && !organise->isHidden());   // GPX tracks are explained there
    QTreeWidgetItem *raw = contentsItem(tree, QStringLiteral("RAW files"));
    QVERIFY(raw && raw->isHidden());
    window.search(QString());
    QCOMPARE(visible(), all);
}

void TestHelpWindow::geometryRemembered()
{
    {
        HelpWindow window;
        window.show();
        window.setGeometry(100, 120, 700, 500);
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.close();
    }
    QVERIFY(!pl::Settings().helpGeometry().isEmpty());
    HelpWindow again;
    QCOMPARE(again.size(), QSize(700, 500));
}

// SHOT_OUT=<dir>: Help with a search, in light, dark and dark compact at 125%.
void TestHelpWindow::screenshots()
{
    const QString out = qEnvironmentVariable("SHOT_OUT");
    if (out.isEmpty())
        QSKIP("SHOT_OUT not set");
    struct Look { const char *name; ThemeMode mode; Density density; double scale; };
    for (const Look &look : {Look{"light", ThemeMode::Light, Density::Comfortable, 1.0},
                             Look{"dark", ThemeMode::Dark, Density::Comfortable, 1.0},
                             Look{"dark-compact125", ThemeMode::Dark, Density::Compact, 1.25}}) {
        AppearancePrefs p;
        p.themeMode = look.mode;
        p.density = look.density;
        p.fontScale = look.scale;
        ThemeManager::instance().apply(*qApp, p);
        HelpWindow window;
        window.resize(1000, 700);
        window.show();
        QTest::qWait(30);
        window.search(QStringLiteral("GPX"));
        window.findNext();
        QTest::qWait(30);
        window.grab().save(QStringLiteral("%1/help-%2.png").arg(out, QLatin1String(look.name)));
    }
}

QTEST_MAIN(TestHelpWindow)
#include "tst_helpwindow.moc"
