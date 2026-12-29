// The notice strip: tones, results that go by themselves and problems that
// stay, the same key replacing, the stack with its "+N", buttons, Details…
// and Esc.

#include "app/NoticeCenter.h"
#include "ui/NoticeBar.h"
#include "ui/NoticeDetailsDialog.h"

#include <QApplication>
#include <QClipboard>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QToolButton>
#include <QtTest>

using namespace pl;

namespace {
Notice notice(const QString &text, const QString &tone = QStringLiteral("ok"), int timeout = -1)
{
    Notice n;
    n.text = text;
    n.tone = tone;
    n.timeoutMs = timeout;
    return n;
}

QPushButton *button(NoticeBar &bar, const QString &text)
{
    for (QPushButton *b : bar.findChildren<QPushButton *>())
        if (b->text() == text && b->isVisibleTo(&bar))
            return b;
    return nullptr;
}
} // namespace

class TestNoticeBar : public QObject
{
    Q_OBJECT

private slots:
    void tonesAndText()
    {
        NoticeBar bar;
        QVERIFY(!bar.isVisibleTo(nullptr) || bar.isHidden());
        bar.show(notice(QStringLiteral("Every catalogued photo's file is still on your drive.")));
        QVERIFY(!bar.isHidden());
        QCOMPARE(bar.property("tone").toString(), QStringLiteral("ok"));
        QCOMPARE(bar.findChild<QLabel *>(QStringLiteral("noticeGlyph"))->text(), QStringLiteral("\u2713"));
        QCOMPARE(bar.findChild<QLabel *>(QStringLiteral("noticeText"))->toolTip(),
                 QStringLiteral("Every catalogued photo's file is still on your drive."));
        bar.show(notice(QStringLiteral("Couldn't fetch the common names."), QStringLiteral("error")));
        QCOMPARE(bar.property("tone").toString(), QStringLiteral("error"));
        QVERIFY(!bar.findChild<QToolButton *>(QStringLiteral("noticeMore"))->isHidden());
    }

    void resultsGoErrorsStay()
    {
        QWidget host;   // inside a window, as in the app (alone it'd be a window under the pointer)
        NoticeBar bar(&host);
        bar.show(notice(QStringLiteral("Saved."), QStringLiteral("ok"), 50));
        QTRY_COMPARE(bar.count(), 0);
        QVERIFY(bar.isHidden());
        Notice e = notice(QStringLiteral("Failed."), QStringLiteral("error"));
        QCOMPARE(e.effectiveTimeout(), 0);
        QCOMPARE(notice(QStringLiteral("x")).effectiveTimeout(), 6000);
        bar.show(e);
        QTest::qWait(100);
        QCOMPARE(bar.count(), 1);
    }

    void hoverPauses()
    {
        QWidget host;
        NoticeBar bar(&host);
        bar.resize(600, 40);
        bar.show(notice(QStringLiteral("Saved."), QStringLiteral("ok"), 80));
        QEnterEvent enter(QPointF(5, 5), QPointF(5, 5), QPointF(5, 5));
        QApplication::sendEvent(&bar, &enter);
        QTest::qWait(200);
        QCOMPARE(bar.count(), 1);   // paused
        QEvent leave(QEvent::Leave);
        QApplication::sendEvent(&bar, &leave);
        QTRY_COMPARE(bar.count(), 0);
    }

    void sameKeyReplacesAndTheStack()
    {
        NoticeBar bar;
        Notice a = notice(QStringLiteral("Looking up 3 places…"), QStringLiteral("muted"), 0);
        a.key = QStringLiteral("places");
        bar.show(a);
        bar.show(notice(QStringLiteral("Other"), QStringLiteral("warn")));
        a.text = QStringLiteral("Looked up 3 places.");
        bar.show(a);
        QCOMPARE(bar.count(), 2);
        QCOMPARE(bar.current()->text, QStringLiteral("Looked up 3 places."));
        auto *more = bar.findChild<QToolButton *>(QStringLiteral("noticeMore"));
        QCOMPARE(more->text(), QStringLiteral("+1"));
        more->click();
        QCOMPARE(bar.current()->text, QStringLiteral("Other"));
        for (int i = 0; i < 8; ++i)
            bar.show(notice(QString::number(i), QStringLiteral("warn")));
        QCOMPARE(bar.count(), NoticeBar::kMaxNotices);
        bar.closeCurrent();
        QCOMPARE(bar.current()->text, QStringLiteral("6"));
    }

    void actionsRunAndClose()
    {
        NoticeBar bar;
        int undone = 0;
        Notice n = notice(QStringLiteral("Confirmed 12 photos."));
        n.actions = {{QStringLiteral("Undo"), [&] { ++undone; }}};
        bar.show(n);
        QPushButton *undo = button(bar, QStringLiteral("Undo"));
        QVERIFY(undo);
        undo->click();
        QCOMPARE(undone, 1);
        QCOMPARE(bar.count(), 0);
    }

    void detailsAndCopy()
    {
        QWidget window;
        auto *bar = new NoticeBar(&window);
        Notice n = notice(QStringLiteral("2 photos couldn't be moved."), QStringLiteral("error"));
        n.detailsTitle = QStringLiteral("Organise into Folders");
        n.details = {QStringLiteral("a.jpg: Permission denied"), QStringLiteral("b.jpg: Permission denied")};
        bar->show(n);
        QPushButton *details = button(*bar, QStringLiteral("Details\u2026"));
        QVERIFY(details);
        details->click();
        NoticeDetailsDialog *dialog = window.findChild<NoticeDetailsDialog *>();
        QVERIFY(dialog);
        QCOMPARE(dialog->windowTitle(), QStringLiteral("Organise into Folders"));
        QCOMPARE(dialog->findChild<QPlainTextEdit *>()->toPlainText(),
                 QStringLiteral("a.jpg: Permission denied\nb.jpg: Permission denied"));
        for (QPushButton *b : dialog->findChildren<QPushButton *>())
            if (b->text() == QStringLiteral("Copy"))
                b->click();
        QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("a.jpg: Permission denied\nb.jpg: Permission denied"));
        dialog->close();
    }

    void escCloses()
    {
        NoticeBar bar;
        bar.show(notice(QStringLiteral("Failed."), QStringLiteral("error")));
        QTest::keyClick(&bar, Qt::Key_Escape);
        QCOMPARE(bar.count(), 0);
    }

    void centreRemembersTheLast()
    {
        NoticeCenter centre;
        NoticeBar bar;
        connect(&centre, &NoticeCenter::posted, &bar, &NoticeBar::show);
        centre.problems(QStringLiteral("1 file couldn't be renamed."), QStringLiteral("Rename"),
                        {QStringLiteral("x.jpg: busy")});
        QCOMPARE(centre.last().tone, QStringLiteral("error"));
        QCOMPARE(centre.postedCount(), 1);
        QCOMPARE(bar.count(), 1);
        QVERIFY(button(bar, QStringLiteral("Details\u2026")));
    }
};

QTEST_MAIN(TestNoticeBar)
#include "tst_noticebar.moc"
