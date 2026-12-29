// The PhotoLife question: its words and list, the button named for what it
// does (red when risky, with Cancel then the default), extra choices, and
// Esc backing out.

#include "ui/ConfirmDialog.h"

#include <QApplication>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTimer>
#include <QtTest>

using namespace pl;

namespace {
// Clicks `text` on the dialog once it's up, or presses `key` on it.
void answer(const QString &text, int key = 0)
{
    QTimer::singleShot(0, [text, key] {
        QTRY_VERIFY(QApplication::activeModalWidget());
        QWidget *modal = QApplication::activeModalWidget();
        if (key) {
            QTest::keyClick(modal, Qt::Key(key));
            return;
        }
        for (QPushButton *b : modal->findChildren<QPushButton *>())
            if (b->text() == text) {
                b->click();
                return;
            }
    });
}
} // namespace

class TstConfirmDialog : public QObject
{
    Q_OBJECT

private slots:
    void wordsAndButtons()
    {
        Confirm c;
        c.title = QStringLiteral("Delete Reference Tree");
        c.text = QStringLiteral("Delete \u201cOrchids of Victoria\u201d?");
        c.detail = QStringLiteral("Its photos stay in your library.");
        c.accept = QStringLiteral("Delete");
        c.risky = true;
        ConfirmDialog dialog(c);
        QCOMPARE(dialog.windowTitle(), c.title);
        QCOMPARE(dialog.findChild<QLabel *>(QStringLiteral("confirmText"))->text(), c.text);
        QCOMPARE(dialog.findChild<QLabel *>(QStringLiteral("dialogIntro"))->text(), c.detail);
        auto *accept = dialog.findChild<QPushButton *>(QStringLiteral("confirmAccept"));
        auto *cancel = dialog.findChild<QPushButton *>(QStringLiteral("confirmCancel"));
        QCOMPARE(accept->text(), QStringLiteral("Delete"));
        QCOMPARE(accept->property("risk").toString(), QStringLiteral("danger"));
        QVERIFY(cancel->isDefault());      // Enter does the safe thing
        QVERIFY(!accept->isDefault());
        QVERIFY(!dialog.findChild<QPlainTextEdit *>());   // no list without items
    }

    void notRiskyDefaultsToIt()
    {
        Confirm c;
        c.text = QStringLiteral("Sync now?");
        c.accept = QStringLiteral("Sync");
        ConfirmDialog dialog(c);
        auto *accept = dialog.findChild<QPushButton *>(QStringLiteral("confirmAccept"));
        QVERIFY(accept->isDefault());
        QVERIFY(accept->property("risk").toString().isEmpty());
    }

    void choices()
    {
        Confirm c;
        c.text = QStringLiteral("3 of the selected photos already have a location.");
        c.accept = QStringLiteral("Replace");
        c.extra = {QStringLiteral("Keep Theirs")};
        answer(QStringLiteral("Keep Theirs"));
        QCOMPARE(ConfirmDialog::choose(nullptr, c), 1);
        answer(QStringLiteral("Replace"));
        QCOMPARE(ConfirmDialog::choose(nullptr, c), 0);
        answer(QStringLiteral("Cancel"));
        QCOMPARE(ConfirmDialog::choose(nullptr, c), -1);
        answer(QString(), Qt::Key_Escape);
        QVERIFY(!ConfirmDialog::ask(nullptr, c));
    }

    void theListIsCapped()
    {
        Confirm c;
        c.text = QStringLiteral("Remove these online?");
        for (int i = 0; i < ConfirmDialog::kMaxItems + 5; ++i)
            c.items << QStringLiteral("photo-%1.jpg").arg(i);
        ConfirmDialog dialog(c);
        auto *list = dialog.findChild<QPlainTextEdit *>(QStringLiteral("confirmItems"));
        QVERIFY(list);
        const QStringList lines = list->toPlainText().split(QLatin1Char('\n'));
        QCOMPARE(lines.size(), ConfirmDialog::kMaxItems + 1);
        QCOMPARE(lines.last(), QStringLiteral("\u2026 and 5 more"));
    }
};

QTEST_MAIN(TstConfirmDialog)
#include "tst_confirmdialog.moc"
