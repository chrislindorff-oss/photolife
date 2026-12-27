// Review Unmatched as a whole: the single keys on the queue, the progress
// line, the empty card's three reasons and its buttons, and what Basic hides.
// Keys that ask (C with several photos, Apply to Folder) aren't pressed here.

#include "app/Application.h"
#include "db/Database.h"
#include "match/MatchEngine.h"
#include "model/ReviewQueueModel.h"
#include "scan/CatalogueWriter.h"
#include "scan/FileScanner.h"
#include "taxonomy/TaxonomyStore.h"
#include "ui/KeysDialog.h"
#include "ui/ReviewPane.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QToolButton>
#include <QTreeView>
#include <QtTest>

using namespace pl;
using model::ReviewQueueModel;

class TestReviewView : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_home;
    std::unique_ptr<Application> m_app;

    std::unique_ptr<ReviewPane> makePane()
    {
        auto pane = std::make_unique<ReviewPane>(m_app->database(), m_app->thumbnails(), m_app->inat(),
                                                 m_app->photoCache());
        pane->resize(1300, 900);
        pane->show();
        QCoreApplication::processEvents();
        return pane;
    }

    static QLabel *labelContaining(QWidget *in, const QString &text)
    {
        for (QLabel *l : in->findChildren<QLabel *>())
            if (l->isVisibleTo(in) && l->text().contains(text))
                return l;
        return nullptr;
    }

    static QPushButton *button(QWidget *in, const QString &text)
    {
        for (QPushButton *b : in->findChildren<QPushButton *>())
            if (b->text() == text)
                return b;
        return nullptr;
    }

    static QString progress(QWidget *pane)
    {
        // The line over the filter: "... left to review", or "N decided this session · M left".
        for (QLabel *l : pane->findChildren<QLabel *>())
            if (l->text().contains(QStringLiteral("left to review")) || l->text().contains(QStringLiteral("decided this session \u00B7"))
                || l->text() == QStringLiteral("Nothing left to review"))
                return l->text();
        return {};
    }

    // The number on a list's chip: "Needs Identifying (2)" -> 2.
    static int chipCount(QWidget *pane, const QString &list)
    {
        for (QToolButton *b : pane->findChildren<QToolButton *>())
            if (b->text().startsWith(list + QStringLiteral(" (")))
                return b->text().section(QLatin1Char('('), 1).chopped(1).toInt();
        return -1;
    }

    static qint64 currentId(QTreeView *queue)
    {
        return queue->currentIndex().data(ReviewQueueModel::CaptureIdRole).toLongLong();
    }

    static void press(QWidget *w, int key, Qt::KeyboardModifiers mods = Qt::NoModifier)
    {
        QTest::keyClick(w, Qt::Key(key), mods);
        QCoreApplication::processEvents();
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_home.isValid());
        qputenv("XDG_CONFIG_HOME", m_home.filePath(QStringLiteral("config")).toUtf8());
        qputenv("XDG_DATA_HOME", m_home.filePath(QStringLiteral("data")).toUtf8());
        qputenv("XDG_CACHE_HOME", m_home.filePath(QStringLiteral("cache")).toUtf8());
        m_app = std::make_unique<Application>();
        m_app->setInteractive(false);
        QVERIFY(m_app->initialize());

        // Three photos the engine has a guess for, two it hasn't.
        const QString root = m_home.filePath(QStringLiteral("Lib"));
        auto touch = [](const QString &p) {
            QDir().mkpath(QFileInfo(p).absolutePath());
            QFile f(p);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("x");
        };
        for (int i = 1; i <= 3; ++i)
            touch(root + QStringLiteral("/Orchidaceae/Caladenia/Caladenia carnea/Caladenia carnea - Anglesea %1.jpg").arg(i));
        for (int i = 1; i <= 2; ++i)
            touch(root + QStringLiteral("/Mystery/no clue what this is/totally unknown thing %1.jpg").arg(i));

        const QString conn = m_app->database().connectionName();
        scan::CatalogueWriter writer(conn);
        scan::FileScanner scanner;
        writer.sync(scanner.scan({root}), {root});
        taxonomy::TaxonomyStore store(conn);
        auto add = [&](qint64 id, qint64 parent, const QString &rank, const QString &name) {
            taxonomy::Taxon t;
            t.inatId = id;
            if (parent > 0)
                t.parentInatId = parent;
            t.rank = rank;
            t.name = name;
            store.upsertTaxon(t);
        };
        add(1, 0, QStringLiteral("family"), QStringLiteral("Orchidaceae"));
        add(100, 1, QStringLiteral("genus"), QStringLiteral("Caladenia"));
        add(101, 100, QStringLiteral("species"), QStringLiteral("Caladenia carnea"));
        match::MatchEngine engine(conn);
        engine.setAutoThreshold(2.0);   // everything waits for review
        engine.matchAll();
    }

    void cleanupTestCase()
    {
        m_app.reset();
    }

    // First, as it doesn't decide anything.
    void basicHidesSuggestNames()
    {
        auto pane = makePane();
        QCOMPARE(pane->queueCount(), 5);
        QToolButton *needsIdentifying = nullptr;
        for (QToolButton *b : pane->findChildren<QToolButton *>())
            if (b->text().startsWith(QStringLiteral("Needs Identifying")))
                needsIdentifying = b;
        QVERIFY(needsIdentifying);
        QCOMPARE(needsIdentifying->text(), QStringLiteral("Needs Identifying (2)"));
        needsIdentifying->click();
        QCoreApplication::processEvents();

        QPushButton *suggest = nullptr;
        for (QPushButton *b : pane->findChildren<QPushButton *>())
            if (b->text().startsWith(QStringLiteral("Suggest Name")))
                suggest = b;
        QVERIFY(suggest);
        QVERIFY(suggest->isVisibleTo(pane.get()));
        pane->setAdvanced(false);
        QVERIFY(!suggest->isVisibleTo(pane.get()));

        // I does nothing in Basic, and the Keys window doesn't list it.
        auto *queue = pane->findChild<QTreeView *>();
        press(queue, Qt::Key_I);
        QCOMPARE(pane->queueCount(), 5);
        QStringList keys;
        for (const KeySection &s : pane->keySections())
            for (const KeyHint &k : s.keys)
                keys << k.key;
        QVERIFY(keys.contains(QStringLiteral("C or Ctrl+Enter")));
        QVERIFY(!keys.contains(QStringLiteral("I or Ctrl+Shift+I")));
        pane->setAdvanced(true);
        QVERIFY(suggest->isVisibleTo(pane.get()));
    }

    void keysProgressAndTheEmptyCard()
    {
        auto pane = makePane();
        QAction rescan(QStringLiteral("&Rescan Library"));
        QAction match(QStringLiteral("&Match Library"));
        QSignalSpy rescanned(&rescan, &QAction::triggered);
        pane->setNextStepActions({&rescan, &match});

        auto *queue = pane->findChild<QTreeView *>();
        auto *card = pane->findChild<QWidget *>(QStringLiteral("reviewEmpty"));
        QLineEdit *search = nullptr;
        QLineEdit *filter = nullptr;
        for (QLineEdit *e : pane->findChildren<QLineEdit *>()) {
            if (e->placeholderText().startsWith(QStringLiteral("Search for a taxon")))
                search = e;
            else if (e->placeholderText().startsWith(QStringLiteral("Filter photos")))
                filter = e;
        }
        QVERIFY(queue && card && search && filter);
        QVERIFY(!card->isVisible());
        QCOMPARE(progress(pane.get()), QStringLiteral("5 photo(s) left to review"));
        QVERIFY(currentId(queue) > 0);

        // S skips: another photo, nothing decided.
        queue->setFocus();
        const qint64 first = currentId(queue);
        press(queue, Qt::Key_S);
        QVERIFY(currentId(queue) != first);
        QCOMPARE(pane->queueCount(), 5);

        QPushButton *undo = nullptr;
        for (QPushButton *b : pane->findChildren<QPushButton *>())
            if (b->text().startsWith(QStringLiteral("&Undo")))
                undo = b;
        QVERIFY(undo);
        QVERIFY(!undo->isEnabled());
        const int toConfirm = chipCount(pane.get(), QStringLiteral("To Confirm"));
        const int toIdentify = chipCount(pane.get(), QStringLiteral("Needs Identifying"));
        QCOMPARE(toConfirm + toIdentify, 5);

        // N decides (not a taxon): one fewer, and counted.
        press(queue, Qt::Key_N);
        QCOMPARE(pane->queueCount(), 4);
        QCOMPARE(pane->sessionDecided(), 1);
        QCOMPARE(progress(pane.get()), QStringLiteral("1 decided this session \u00B7 4 left"));
        QVERIFY(undo->isEnabled());
        QCOMPARE(undo->text(), QStringLiteral("&Undo"));

        // A second decision: Undo counts them.
        press(queue, Qt::Key_N);
        QCOMPARE(pane->queueCount(), 3);
        QCOMPARE(pane->undoCount(), 2);
        QCOMPARE(undo->text(), QStringLiteral("&Undo (2)"));

        // U puts them back one at a time, each with its guess.
        press(queue, Qt::Key_U);
        QCOMPARE(pane->queueCount(), 4);
        QCOMPARE(pane->sessionDecided(), 1);
        QCOMPARE(undo->text(), QStringLiteral("&Undo"));
        press(queue, Qt::Key_U);
        QCOMPARE(pane->queueCount(), 5);
        QCOMPARE(pane->sessionDecided(), 0);
        QVERIFY(!undo->isEnabled());
        QCOMPARE(chipCount(pane.get(), QStringLiteral("To Confirm")), toConfirm);
        QCOMPARE(chipCount(pane.get(), QStringLiteral("Needs Identifying")), toIdentify);

        // / goes to the search, and Esc comes back.
        pane->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(pane.get()));
        queue->setFocus();
        press(queue, Qt::Key_Slash);
        QVERIFY(search->hasFocus());
        press(search, Qt::Key_Escape);
        QVERIFY(queue->hasFocus());

        // A filter that matches nothing: the card says so, and clears it.
        filter->setText(QStringLiteral("zzz-nothing"));
        QCoreApplication::processEvents();
        QVERIFY(card->isVisible());
        QVERIFY(labelContaining(card, QStringLiteral("No photos match the filter")));
        QPushButton *clear = button(card, QStringLiteral("Clear Filter"));
        QVERIFY(clear && clear->isVisible());
        clear->click();
        QCoreApplication::processEvents();
        QVERIFY(filter->text().isEmpty());
        QVERIFY(!card->isVisible());

        // Every guess decided: the card offers the other list.
        const int identifying = toIdentify;
        queue->setFocus();
        queue->selectAll();
        press(queue, Qt::Key_N);
        QCOMPARE(pane->queueCount(), identifying);
        QVERIFY(card->isVisible());
        QVERIFY(labelContaining(card, QStringLiteral("No guesses left to confirm")));
        QPushButton *other = button(card, QStringLiteral("Show Needs Identifying (%1)").arg(identifying));
        QVERIFY(other && other->isVisible());
        QVERIFY(!button(card, QStringLiteral("Rescan Library"))->isVisible());
        other->click();
        QCoreApplication::processEvents();
        QVERIFY(!card->isVisible());

        // And the rest: nothing to review, and the next steps.
        queue->setFocus();
        queue->selectAll();
        press(queue, Qt::Key_N);
        QCOMPARE(pane->queueCount(), 0);
        QVERIFY(card->isVisible());
        QVERIFY(labelContaining(card, QStringLiteral("Nothing to review")));
        QVERIFY(labelContaining(card, QStringLiteral("You decided 5 photo(s) this session")));
        QCOMPARE(progress(pane.get()), QStringLiteral("5 decided this session \u00B7 0 left"));
        QPushButton *next = button(card, QStringLiteral("Rescan Library"));
        QVERIFY(next && next->isVisible());
        QVERIFY(button(card, QStringLiteral("Match Library"))->isVisible());
        QVERIFY(!button(card, QStringLiteral("Clear Filter"))->isVisible());
        next->click();
        QCOMPARE(rescanned.count(), 1);
        // A disabled action, a disabled button.
        match.setEnabled(false);
        QVERIFY(!button(card, QStringLiteral("Match Library"))->isEnabled());
    }
};

QTEST_MAIN(TestReviewView)
#include "tst_reviewview.moc"
