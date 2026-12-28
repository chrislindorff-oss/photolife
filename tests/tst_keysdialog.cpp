// The Keys window: menu actions turned into key hints, and sections shown in
// order, in a window that doesn't take the keyboard.

#include "ui/ImageViewer.h"
#include "ui/KeysDialog.h"

#include <QAction>
#include <QLabel>
#include <QMenu>
#include <QtTest>

using namespace pl;

class TestKeysDialog : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        qputenv("PHOTOLIFE_SYSTEM_THEME", "light");
    }

    void keysFromMenuActions()
    {
        QMenu file;
        QAction *open = file.addAction(QStringLiteral("&Open Folder…"));
        open->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_O));
        file.addAction(QStringLiteral("No &Shortcut"));   // left out
        file.addSeparator();
        QAction *hidden = file.addAction(QStringLiteral("&Identify"));
        hidden->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_I));
        hidden->setVisible(false);   // an Advanced action in Basic
        QAction *amp = file.addAction(QStringLiteral("Save && &Close"));
        amp->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_W));
        QMenu *sub = file.addMenu(QStringLiteral("&More"));
        QAction *deep = sub->addAction(QStringLiteral("&Deep"));
        deep->setShortcut(QKeySequence(Qt::Key_F5));
        QAction *again = sub->addAction(QStringLiteral("Open &Again"));
        again->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_O));   // same key: listed once

        const QList<KeyHint> keys = keysFromActions(file.actions());
        QCOMPARE(keys.size(), 3);
        QCOMPARE(keys.at(0).what, QStringLiteral("Open Folder"));
        QCOMPARE(keys.at(0).key, QKeySequence(Qt::CTRL | Qt::Key_O).toString(QKeySequence::NativeText));
        QCOMPARE(keys.at(1).what, QStringLiteral("Save & Close"));
        QCOMPARE(keys.at(2).what, QStringLiteral("Deep"));
        QCOMPARE(keys.at(2).key, QStringLiteral("F5"));
    }

    void sectionsInOrder()
    {
        const QList<KeySection> sections{
            {QStringLiteral("First"), {{QStringLiteral("N"), QStringLiteral("name")}}},
            {QStringLiteral("Empty"), {}},   // not shown
            {QStringLiteral("Second"), {{QStringLiteral("R"), QStringLiteral("reject")}}},
        };
        KeysDialog dialog(sections);
        QVERIFY(!dialog.isModal());
        QVERIFY(dialog.testAttribute(Qt::WA_ShowWithoutActivating));
        QCOMPARE(dialog.sections().size(), 3);

        QStringList texts;
        for (QLabel *l : dialog.findChildren<QLabel *>())
            texts << l->text();
        const int first = texts.indexOf(QStringLiteral("First"));
        const int second = texts.indexOf(QStringLiteral("Second"));
        QVERIFY(first >= 0);
        QVERIFY(second > first);
        QVERIFY(!texts.contains(QStringLiteral("Empty")));
        QVERIFY(texts.contains(QStringLiteral("reject")));

        // Changing them replaces what's shown.
        dialog.setSections({{QStringLiteral("Only"), {{QStringLiteral("U"), QStringLiteral("undo")}}}});
        texts.clear();
        for (QLabel *l : dialog.findChildren<QLabel *>())
            texts << l->text();
        QVERIFY(texts.contains(QStringLiteral("Only")));
        QVERIFY(!texts.contains(QStringLiteral("First")));
    }

    void sizedToItsKeys()
    {
        // As wide as its longest line, when built and when changed while open.
        const QString longText = QStringLiteral("Choose the species of the selected observations, and more");
        KeysDialog dialog({{QStringLiteral("First"), {{QStringLiteral("N"), longText}}}});
        QLabel probe(longText);
        QVERIFY2(dialog.width() > probe.sizeHint().width(), qPrintable(QString::number(dialog.width())));
        dialog.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dialog));
        QVERIFY(dialog.width() > probe.sizeHint().width());
        const QString longer = longText + QStringLiteral(", and then some more besides");
        dialog.setSections({{QStringLiteral("Second"), {{QStringLiteral("U"), longer}}}});
        QLabel probe2(longer);
        QVERIFY2(dialog.width() > probe2.sizeHint().width(), qPrintable(QString::number(dialog.width())));
    }

    void viewerKeysListed()
    {
        QStringList keys;
        for (const KeyHint &k : ImageViewer::keys())
            keys << k.key;
        for (const char *k : {"A", "R", "N", "F11", "Esc", "P", "T", "B", "L", "O"})
            QVERIFY2(keys.contains(QString::fromLatin1(k)), k);
    }
};

QTEST_MAIN(TestKeysDialog)
#include "tst_keysdialog.moc"
