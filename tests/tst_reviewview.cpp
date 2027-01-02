// Review Unmatched as a whole: the single keys on the queue, the progress
// line, the empty card's three reasons and its buttons, and what Basic hides.
// Keys that ask (C with several photos, Apply to Folder) aren't pressed here.

#include "app/Application.h"
#include "FakeTransport.h"
#include "TestHome.h"
#include "net/HttpClient.h"
#include "settings/Settings.h"
#include "ui/IdentifyPanel.h"
#include "ui/ImageViewer.h"
#include "db/Database.h"
#include "match/MatchEngine.h"
#include "model/ReviewQueueModel.h"
#include "scan/CatalogueWriter.h"
#include "scan/FileScanner.h"
#include "taxonomy/TaxonomyStore.h"
#include "ui/KeysDialog.h"
#include "app/NoticeCenter.h"
#include "ui/ReviewDecisionBar.h"
#include "ui/ReviewPane.h"
#include "ui/ReviewRunStrip.h"

#include <QAction>
#include <QApplication>
#include <QListWidget>
#include <QImage>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QListView>
#include <QSignalSpy>
#include <QSqlDatabase>
#include <QSqlQuery>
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
        testhome::use(m_home.path());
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

    // Identify with iNaturalist from Review, against a scripted reply: I shows
    // the suggestions among the candidates, and picking one selects it there,
    // ready to confirm. Last: it swaps the app's transport and a photo's file.
    void identifyChoosesACandidate()
    {
        auto fake = std::make_unique<FakeTransport>();
        FakeTransport *transport = fake.get();
        transport->responder = [](const net::Transport::Request &req, int) {
            if (!req.url.path().endsWith(QStringLiteral("/computervision/score_image")))
                return FakeTransport::httpStatus(404);
            return FakeTransport::ok(R"({"total_results": 2, "results": [
                {"combined_score": 91.0, "vision_score": 88.0, "frequency_score": 1,
                 "taxon": {"id": 101, "rank": "species", "name": "Caladenia carnea",
                           "preferred_common_name": "Pink Fingers"}},
                {"combined_score": 5.0, "vision_score": 7.0, "frequency_score": 0,
                 "taxon": {"id": 102, "rank": "species", "name": "Caladenia catenata",
                           "preferred_common_name": "White Fingers"}}]})");
        };
        m_app->http().setTransportForTesting(std::move(fake));
        m_app->setInatApiToken(QStringLiteral("eyJ.token"));
        m_app->settings().setInatIdentifyTreesOnly(false);

        auto pane = makePane();
        pane->setAdvanced(true);
        bool ensured = false;
        pane->setIdentify([this] { return new IdentifyPanel(*m_app); },
                          [&ensured](const taxonomy::Taxon &, std::function<void()> then) {
                              ensured = true;
                              then();
                          });
        auto *identify = pane->findChild<IdentifyPanel *>();
        auto *queue = pane->findChild<QTreeView *>();
        QPushButton *confirmButton = nullptr;
        for (QPushButton *b : pane->findChildren<QPushButton *>())
            if (b->text().startsWith(QStringLiteral("&Confirm")))
                confirmButton = b;
        QVERIFY(identify && queue && confirmButton);
        QVERIFY(!identify->isVisible());
        QVERIFY(currentId(queue) > 0);

        // The photo has to be a real one for iNaturalist to be asked.
        const QString path = queue->currentIndex().data(ReviewQueueModel::PreviewPathRole).toString();
        QVERIFY(!path.isEmpty());
        QImage image(64, 48, QImage::Format_RGB32);
        image.fill(Qt::darkGreen);
        QVERIFY(image.save(path, "JPEG"));

        queue->setFocus();
        press(queue, Qt::Key_I);
        QVERIFY(identify->isVisible());
        QTRY_VERIFY(identify->hasSuggestions());
        QCOMPARE(transport->received.size() >= 1, true);
        QCOMPARE(transport->received.first().bearerToken, QStringLiteral("eyJ.token"));

        auto *suggestions = identify->findChild<QListWidget *>();
        QVERIFY(suggestions && suggestions->isVisible());
        QListWidgetItem *carnea = nullptr;
        for (int i = 0; i < suggestions->count(); ++i)
            if (suggestions->item(i)->text().contains(QStringLiteral("Caladenia carnea")))
                carnea = suggestions->item(i);
        QVERIFY(carnea);
        QVERIFY(identify->height() > 100);

        // Picking it makes it the chosen name, ready to confirm.
        emit suggestions->itemClicked(carnea);
        QCoreApplication::processEvents();
        QVERIFY(ensured);
        QCOMPARE(pane->findChild<ReviewDecisionBar *>()->chosen().inatId, 101);
        QVERIFY(confirmButton->isEnabled());
    }

    void cleanupTestCase()
    {
        m_app.reset();
    }

    // V: the full-size viewer, its details naming the engine's guess as one.
    void viewerShowsTheGuess()
    {
        auto pane = makePane();
        auto *queue = pane->findChild<QTreeView *>();
        QVERIFY(queue);
        queue->setFocus();
        press(queue, Qt::Key_V);
        auto *viewer = pane->findChild<ImageViewer *>();
        QVERIFY(viewer && viewer->isVisible());
        // The list on show (To Confirm): each with its folder, and its guess.
        int shown = 0;
        for (; !viewer->item(shown).path.isEmpty(); ++shown) {
            const ImageViewer::Item item = viewer->item(shown);
            QVERIFY(item.folder.endsWith(QStringLiteral("Caladenia carnea")));
            QCOMPARE(item.species, QStringLiteral("Caladenia carnea"));
            QCOMPARE(item.commonName, QStringLiteral("Suggested, not confirmed yet"));
        }
        QVERIFY(shown > 0);
        viewer->close();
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

    // Confirming several at once doesn't ask first: it's done, and the
    // notice offers Undo, which puts them all back.
    void confirmSeveralOffersUndo()
    {
        auto pane = makePane();
        NoticeCenter notices;
        pane->setNoticeCenter(&notices);
        auto *queue = pane->findChild<QTreeView *>();
        QVERIFY(queue);
        const int before = pane->queueCount();
        const int toConfirm = chipCount(pane.get(), QStringLiteral("To Confirm"));
        QCOMPARE(toConfirm, 3);
        queue->setFocus();
        queue->selectAll();
        press(queue, Qt::Key_C);
        QVERIFY(!QApplication::activeModalWidget());
        QCOMPARE(pane->queueCount(), before - 3);
        QCOMPARE(notices.postedCount(), 1);
        QCOMPARE(notices.last().text, QStringLiteral("Confirmed 3 photos as Caladenia carnea."));
        QCOMPARE(notices.last().actions.size(), 1);
        QCOMPARE(notices.last().actions.first().label, QStringLiteral("Undo"));

        notices.last().actions.first().run();
        QCoreApplication::processEvents();
        QCOMPARE(pane->queueCount(), before);
        QCOMPARE(chipCount(pane.get(), QStringLiteral("To Confirm")), 3);
        QCOMPARE(pane->undoCount(), 0);
    }

    // The guess is the question and already chosen; without one nothing is,
    // and C does nothing.
    void theQuestionAndTheSearch()
    {
        auto pane = makePane();
        auto *bar = pane->findChild<ReviewDecisionBar *>();
        auto *queue = pane->findChild<QTreeView *>();
        QVERIFY(bar && queue);
        QCOMPARE(bar->chosen().inatId, 101);
        QVERIFY(labelContaining(bar, QStringLiteral("Is this <b>Caladenia carnea</b>?")));
        QCOMPARE(bar->noMatch->text(), QStringLiteral("No Match  (R)"));
        QVERIFY(bar->genusAction->text().contains(QStringLiteral("Caladenia")));
        QVERIFY(bar->genusAction->isEnabled());

        for (QToolButton *b : pane->findChildren<QToolButton *>())
            if (b->text().startsWith(QStringLiteral("Needs Identifying")))
                b->click();
        QCoreApplication::processEvents();
        QVERIFY(labelContaining(bar, QStringLiteral("What is this?")));
        QCOMPARE(bar->chosen().inatId, 0);
        QVERIFY(!bar->confirm->isEnabled());
        queue->setFocus();
        press(queue, Qt::Key_C);
        QCOMPARE(pane->queueCount(), 5);

        // Searched for, and Enter takes the first found.
        bar->search->setFocus();
        QTest::keyClicks(bar->search, QStringLiteral("carnea"));
        press(bar->search, Qt::Key_Return);
        QCOMPARE(bar->chosen().inatId, 101);
        QVERIFY(bar->search->text().isEmpty());
        QVERIFY(bar->confirm->isEnabled());

        // A refresh that changes nothing leaves the name chosen alone.
        const qint64 shown = currentId(queue);
        pane->reload();
        QCOMPARE(currentId(queue), shown);
        QCOMPARE(bar->chosen().inatId, 101);

        // Confirmed, it's a name used lately: 1 chooses it for the next.
        queue->setFocus();
        press(queue, Qt::Key_C);
        QCOMPARE(pane->queueCount(), 4);
        QCOMPARE(bar->chosen().inatId, 0);
        press(queue, Qt::Key_1);
        QCOMPARE(bar->chosen().inatId, 101);
        QCOMPARE(pane->queueCount(), 4);
        press(queue, Qt::Key_U);
        QCOMPARE(pane->queueCount(), 5);
    }

    // Photos taken together are one row; the ticked ones are decided, and
    // the rest stay.
    void runsAndTicks()
    {
        QSqlQuery q(QSqlDatabase::database(m_app->database().connectionName(), false));
        QVERIFY(q.exec(QStringLiteral("SELECT id FROM capture WHERE base_name LIKE 'Caladenia%' ORDER BY base_name")));
        QList<qint64> ids;
        while (q.next())
            ids << q.value(0).toLongLong();
        QCOMPARE(ids.size(), 3);
        const auto take = [&](int i, const QString &when) {
            QVERIFY(q.exec(QStringLiteral("UPDATE capture SET captured_on = '%1' WHERE id = %2").arg(when).arg(ids.at(i))));
        };
        take(0, QStringLiteral("2025-10-01T10:00:00"));
        take(1, QStringLiteral("2025-10-01T10:00:20"));
        take(2, QStringLiteral("2025-10-01T10:00:45"));

        auto pane = makePane();
        auto *bar = pane->findChild<ReviewDecisionBar *>();
        auto *strip = pane->findChild<ReviewRunStrip *>();
        auto *queue = pane->findChild<QTreeView *>();
        QCOMPARE(queue->model()->rowCount(queue->model()->index(0, 0)), 1);
        QVERIFY(strip->isVisible());
        QCOMPARE(strip->chosen(), ids);
        QCOMPARE(bar->confirm->text(), QStringLiteral("&Confirm 3  (C)"));

        // Unticked with a click on its tick; a click elsewhere shows it.
        QListView *view = strip->view();
        const QRect second = view->visualRect(view->model()->index(1, 0));
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, second.topLeft() + QPoint(12, 12));
        QCOMPARE(strip->chosen(), (QList<qint64>{ids.at(0), ids.at(2)}));
        QCOMPARE(bar->confirm->text(), QStringLiteral("&Confirm 2  (C)"));
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, second.center() + QPoint(10, 10));
        QCOMPARE(strip->chosen().size(), 2);
        QVERIFY(labelContaining(pane.get(), QStringLiteral("10:00")));
        QCOMPARE(strip->count(), 3);

        // Kept through a reload, and decisions leave it out.
        pane->reload();
        QCOMPARE(strip->chosen().size(), 2);
        queue->setFocus();
        press(queue, Qt::Key_C);
        QCOMPARE(pane->queueCount(), 3);
        QCOMPARE(currentId(queue), ids.at(1));
        QVERIFY(!strip->isVisible());
        press(queue, Qt::Key_U);
        QCOMPARE(pane->queueCount(), 5);
        QCOMPARE(strip->count(), 3);

        // All unticked: nothing to decide.
        for (qint64 id : ids)
            strip->setChosen(id, false);
        QVERIFY(!bar->confirm->isEnabled());
        press(queue, Qt::Key_C);
        press(queue, Qt::Key_R);
        QCOMPARE(pane->queueCount(), 5);
        QVERIFY(q.exec(QStringLiteral("UPDATE capture SET captured_on = NULL")));
    }

    // A photo whose file is gone leaves the list, the next is shown, and it's
    // back when the file is. Undo doesn't bring it back before.
    void goneFilesLeaveAndReturn()
    {
        auto pane = makePane();
        auto *queue = pane->findChild<QTreeView *>();
        const QString root = m_home.filePath(QStringLiteral("Lib"));
        pane->setLibraryRoots([root] { return QStringList{root}; });
        QSignalSpy counted(pane.get(), &ReviewPane::countChanged);
        queue->setFocus();
        press(queue, Qt::Key_Down);
        const qint64 second = currentId(queue);
        press(queue, Qt::Key_Down);
        const qint64 third = currentId(queue);
        press(queue, Qt::Key_Up);
        QCOMPARE(currentId(queue), second);
        const QString path = queue->currentIndex().data(ReviewQueueModel::PreviewPathRole).toString();
        QVERIFY(QFile::rename(path, path + QStringLiteral(".away")));

        int newly = -1;
        const auto check = [&] {
            newly = -1;
            pane->checkFiles([&newly](int n) { newly = n; });
            QTRY_VERIFY(newly >= 0);
        };
        check();
        QCOMPARE(newly, 1);
        QCOMPARE(pane->queueCount(), 4);
        QCOMPARE(pane->goneCount(), 1);
        QCOMPARE(pane->unavailableCount(), 0);
        QCOMPARE(currentId(queue), third);
        QCOMPARE(counted.count(), 1);
        QPushButton *look = button(pane.get(), QStringLiteral("Look for It…"));
        QPushButton *remove = button(pane.get(), QStringLiteral("Remove…"));
        QVERIFY(look && look->isVisible() && remove && remove->isVisible());
        QSignalSpy asked(pane.get(), &ReviewPane::lookForGoneRequested);
        look->click();
        QCOMPARE(asked.first().first().value<QList<int>>(), QList<int>{int(second)});

        press(queue, Qt::Key_R);
        press(queue, Qt::Key_U);
        QCOMPARE(pane->queueCount(), 4);

        QVERIFY(QFile::rename(path + QStringLiteral(".away"), path));
        check();
        QCOMPARE(newly, 0);
        QCOMPARE(pane->queueCount(), 5);
        QVERIFY(!look->isVisible());

        // The whole library folder away: said so, and nothing to remove.
        QVERIFY(QDir().rename(root, root + QStringLiteral("-away")));
        check();
        QCOMPARE(pane->queueCount(), 0);
        QCOMPARE(pane->unavailableCount(), 5);
        QCOMPARE(pane->goneCount(), 0);
        QVERIFY(labelContaining(pane.get(), QStringLiteral("5 photos are on a drive")));
        QVERIFY(!remove->isVisible());
        QVERIFY(QDir().rename(root + QStringLiteral("-away"), root));
        check();
        QCOMPARE(pane->queueCount(), 5);
    }

    // F5 in Review is Refresh, whatever the window's own F5 does.
    void f5Refreshes()
    {
        auto pane = makePane();
        QSignalSpy refresh(pane.get(), &ReviewPane::refreshRequested);
        auto *queue = pane->findChild<QTreeView *>();
        queue->setFocus();
        press(queue, Qt::Key_F5);
        QCOMPARE(refresh.count(), 1);
        pane->setRefreshing(true);
        press(queue, Qt::Key_F5);
        QCOMPARE(refresh.count(), 1);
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
        QCOMPARE(progress(pane.get()), QStringLiteral("5 photos left to review"));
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
        QCOMPARE(undo->text(), QStringLiteral("&Undo  (U)"));

        // A second decision: Undo counts them.
        press(queue, Qt::Key_N);
        QCOMPARE(pane->queueCount(), 3);
        QCOMPARE(pane->undoCount(), 2);
        QCOMPARE(undo->text(), QStringLiteral("&Undo (2)  (U)"));

        // U puts them back one at a time, each with its guess.
        press(queue, Qt::Key_U);
        QCOMPARE(pane->queueCount(), 4);
        QCOMPARE(pane->sessionDecided(), 1);
        QCOMPARE(undo->text(), QStringLiteral("&Undo  (U)"));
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
        QVERIFY(labelContaining(card, QStringLiteral("You decided 5 photos this session")));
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
