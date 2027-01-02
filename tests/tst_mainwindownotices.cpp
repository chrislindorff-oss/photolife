// The main window with an empty catalogue: the actions that need a tree or
// photos are grey and say why, and what used to be a message box comes as a
// notice. No network: both HTTP clients answer from a fake.

#include "FakeTransport.h"
#include "TestHome.h"

#include "app/Application.h"
#include "net/HttpClient.h"
#include "net/UpdateChecker.h"
#include "app/NoticeCenter.h"
#include "match/MatchEngine.h"
#include "match/MatchReviewer.h"
#include "scan/CatalogueWriter.h"
#include "scan/FileScanner.h"
#include "settings/Settings.h"
#include "ui/MainWindow.h"
#include "ui/ReviewPane.h"
#include "taxonomy/TaxonomyStore.h"

#include <QAction>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QComboBox>
#include <QApplication>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

using namespace pl;

class TstMainWindowNotices : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_home;
    std::unique_ptr<Application> m_app;

    QAction *action(MainWindow &window, const QString &text)
    {
        for (QAction *a : window.findChildren<QAction *>())
            if (QString(a->text()).remove(QLatin1Char('&')) == text)
                return a;
        return nullptr;
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_home.isValid());
        testhome::use(m_home.path());
        m_app = std::make_unique<Application>();
        m_app->setInteractive(false);
        QVERIFY(m_app->initialize());
        m_app->settings().setGuideShowAtStartup(false);
        for (net::HttpClient *http : {&m_app->http(), &m_app->geocodeHttp()}) {
            auto fake = std::make_unique<FakeTransport>();
            fake->responder = [](const net::Transport::Request &, int) { return FakeTransport::httpStatus(404); };
            http->setTransportForTesting(std::move(fake));
        }
    }

    void cleanupTestCase() { m_app.reset(); }

    // The tree it opens with: the one chosen in Settings, else the one last
    // used, else the first; choosing one makes it the one last used.
    void opensWithTheStartupTree()
    {
        taxonomy::TaxonomyStore store(m_app->database().connectionName());
        const int birds = store.ensureProject(QStringLiteral("Birds"), 3, std::nullopt, QStringLiteral("inat"));
        const int orchids = store.ensureProject(QStringLiteral("Orchids"), 4, std::nullopt, QStringLiteral("inat"));
        const int wattles = store.ensureProject(QStringLiteral("Wattles"), 5, std::nullopt, QStringLiteral("inat"));
        QVERIFY(birds > 0 && orchids > 0 && wattles > 0);
        auto opened = [this] {
            MainWindow window(*m_app);
            auto *combo = window.findChild<QComboBox *>(QStringLiteral("referenceTreeSelector"));
            return combo ? combo->currentData().toInt() : -1;
        };
        m_app->settings().setStartupTree(0);
        m_app->settings().setLastTree(0);
        QCOMPARE(opened(), birds);   // nothing chosen or used: the first
        m_app->settings().setLastTree(wattles);
        QCOMPARE(opened(), wattles);
        m_app->settings().setStartupTree(orchids);
        QCOMPARE(opened(), orchids);
        QCOMPARE(m_app->settings().lastTree(), wattles);   // opening isn't choosing
        m_app->settings().setStartupTree(9999);            // gone: the one last used
        QCOMPARE(opened(), wattles);
        {
            MainWindow window(*m_app);
            auto *combo = window.findChild<QComboBox *>(QStringLiteral("referenceTreeSelector"));
            combo->setCurrentIndex(combo->findData(birds));
            QCOMPARE(m_app->settings().lastTree(), birds);
        }
        m_app->settings().setStartupTree(0);
        QSqlQuery(QSqlDatabase::database(m_app->database().connectionName(), false))
            .exec(QStringLiteral("DELETE FROM project"));   // as the other tests expect
    }

    // Review's Refresh: a photo renamed with its species gets that name and
    // leaves; one whose file is gone leaves; one decided by hand isn't touched.
    void reviewRefreshTakesRenamesAndGoneFiles()
    {
        const QString root = m_home.filePath(QStringLiteral("Lib"));
        const QString folder = root + QStringLiteral("/Trip");
        QVERIFY(QDir().mkpath(folder));
        for (int i = 1; i <= 4; ++i) {
            QFile f(folder + QStringLiteral("/DSC_%1.jpg").arg(i));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QByteArray("photo ") + QByteArray::number(i));
        }
        const QString conn = m_app->database().connectionName();
        taxonomy::TaxonomyStore store(conn);
        const auto add = [&](qint64 id, qint64 parent, const QString &rank, const QString &name) {
            taxonomy::Taxon t;
            t.inatId = id;
            if (parent > 0)
                t.parentInatId = parent;
            t.rank = rank;
            t.name = name;
            store.upsertTaxon(t);
        };
        add(100, 0, QStringLiteral("genus"), QStringLiteral("Petroica"));
        add(101, 100, QStringLiteral("species"), QStringLiteral("Petroica boodang"));
        add(102, 100, QStringLiteral("species"), QStringLiteral("Petroica rosea"));
        scan::CatalogueWriter writer(conn);
        scan::FileScanner scanner;
        writer.sync(scanner.scan({root}), {root});
        match::MatchEngine(conn).matchAll();
        m_app->settings().setWatchedRoots({root});
        const auto idOf = [&](const QString &name) {
            QSqlQuery q(QSqlDatabase::database(conn, false));
            q.prepare(QStringLiteral("SELECT id FROM capture WHERE base_name = ?"));
            q.addBindValue(name);
            return q.exec() && q.next() ? q.value(0).toLongLong() : 0;
        };
        const auto statusOf = [&](qint64 id) {
            QSqlQuery q(QSqlDatabase::database(conn, false));
            return q.exec(QStringLiteral("SELECT m.status || ' ' || t.name FROM capture_match m "
                                         "JOIN taxon t ON t.id = m.taxon_id WHERE m.capture_id = %1").arg(id))
                           && q.next()
                       ? q.value(0).toString()
                       : QString();
        };
        const qint64 renamed = idOf(QStringLiteral("DSC_1")), byHand = idOf(QStringLiteral("DSC_3"));
        QVERIFY(renamed > 0 && byHand > 0);
        QVERIFY(match::MatchReviewer(conn).confirm(byHand, 102, false));

        {
            MainWindow window(*m_app);
            auto *pane = window.findChild<ReviewPane *>();
            QVERIFY(pane);
            QCOMPARE(pane->queueCount(), 3);
            QVERIFY(QFile::rename(folder + QStringLiteral("/DSC_1.jpg"),
                                  folder + QStringLiteral("/Petroica boodang - Woodend.jpg")));
            QVERIFY(QFile::remove(folder + QStringLiteral("/DSC_2.jpg")));
            emit pane->refreshRequested();
            QTRY_VERIFY_WITH_TIMEOUT(m_app->notices().last().text.startsWith(QStringLiteral("Review is up to date")), 15000);
            QCOMPARE(m_app->notices().last().text,
                     QStringLiteral("Review is up to date: 1 photo now has a name, 1 photo isn't where it was."));
            QCOMPARE(pane->queueIds(), QList<qint64>{idOf(QStringLiteral("DSC_4"))});
            QCOMPARE(pane->goneCount(), 1);
            QCOMPARE(statusOf(renamed), QStringLiteral("auto Petroica boodang"));
            QCOMPARE(statusOf(byHand), QStringLiteral("confirmed Petroica rosea"));

            const int posted = m_app->notices().postedCount();
            emit pane->refreshRequested();
            QTRY_VERIFY_WITH_TIMEOUT(m_app->notices().postedCount() > posted, 15000);
            QCOMPARE(m_app->notices().last().text, QStringLiteral("Review is up to date: nothing has changed."));
        }
        // As the other tests expect.
        m_app->settings().setWatchedRoots({});
        QSqlQuery q(QSqlDatabase::database(conn, false));
        for (const char *table : {"capture_match", "rendition", "capture", "folder", "taxon", "match_state"})
            QVERIFY(q.exec(QStringLiteral("DELETE FROM %1").arg(QLatin1String(table))));
    }

    void greyedWithTheReason()
    {
        MainWindow window(*m_app);
        for (const QString &text : {QStringLiteral("Refresh Reference Tree"), QStringLiteral("Delete Reference Tree…"),
                                    QStringLiteral("Export Photo Collection…")}) {
            QAction *a = action(window, text);
            QVERIFY2(a, qPrintable(text));
            QVERIFY2(!a->isEnabled(), qPrintable(text));
            QVERIFY2(a->toolTip().contains(QStringLiteral("Needs a reference tree")), qPrintable(a->toolTip()));
            QVERIFY(a->statusTip().contains(QStringLiteral("Needs a reference tree")));
        }
        QAction *match = action(window, QStringLiteral("Match Library"));
        QVERIFY(match);
        QVERIFY(!match->isEnabled());
        QVERIFY(match->toolTip().contains(QStringLiteral("Add Folder to Library")));
        // Its own tooltip is still there, before the reason.
        QVERIFY(match->toolTip().startsWith(QStringLiteral("Matches the photos that need it")));
        QAction *missing = action(window, QStringLiteral("Missing Photos…"));
        QVERIFY(missing && missing->isEnabled());   // no scan running
    }

    void resultsAreNotices()
    {
        MainWindow window(*m_app);
        bool popped = false;
        QTimer watch;
        connect(&watch, &QTimer::timeout, this, [&popped] {
            for (QWidget *w : QApplication::topLevelWidgets())
                if (w->isVisible() && w->inherits("QMessageBox")) {
                    popped = true;
                    w->close();
                }
        });
        watch.start(20);

        // Nothing missing in an empty library: a result that goes by itself.
        const int before = m_app->notices().postedCount();
        action(window, QStringLiteral("Missing Photos…"))->trigger();
        QCOMPARE(m_app->notices().postedCount(), before + 1);
        QCOMPARE(m_app->notices().last().tone, QStringLiteral("ok"));
        QVERIFY(m_app->notices().last().text.contains(QStringLiteral("still on your drive")));
        QVERIFY(m_app->notices().last().effectiveTimeout() > 0);

        // Where the backups go, with its buttons.
        action(window, QStringLiteral("Catalogue Backup Folder…"))->trigger();
        QVERIFY(m_app->notices().last().text.contains(QStringLiteral("backed up in")));
        QVERIFY(!m_app->notices().last().actions.isEmpty());
        QCOMPARE(m_app->notices().last().actions.last().label, QStringLiteral("Change…"));

        // Check for Updates: every outcome is a notice, each with the way to the downloads.
        emit m_app->updateChecker().upToDate(QStringLiteral("0.2.4"));
        QVERIFY(m_app->notices().last().text.contains(QStringLiteral("is the latest version")));
        emit m_app->updateChecker().updateAvailable(QStringLiteral("v9.0.0"), QStringLiteral("https://example.invalid/notes"));
        QVERIFY(m_app->notices().last().text.startsWith(QStringLiteral("PhotoLife 9.0.0 is available")));
        QCOMPARE(m_app->notices().last().effectiveTimeout(), 0);   // stays
        QCOMPARE(m_app->notices().last().actions.size(), 2);
        QCOMPARE(m_app->notices().last().actions.first().label, QStringLiteral("Go to Downloads"));
        emit m_app->updateChecker().checkFailed(QStringLiteral("no connection"));
        QCOMPARE(m_app->notices().last().tone, QStringLiteral("error"));
        QVERIFY(m_app->notices().last().text.contains(QStringLiteral("no connection")));

        QCoreApplication::processEvents();
        watch.stop();
        QVERIFY(!popped);
    }
};

QTEST_MAIN(TstMainWindowNotices)
#include "tst_mainwindownotices.moc"
