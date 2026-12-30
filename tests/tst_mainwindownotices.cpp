// The main window with an empty catalogue: the actions that need a tree or
// photos are grey and say why, and what used to be a message box comes as a
// notice. No network: both HTTP clients answer from a fake.

#include "FakeTransport.h"
#include "TestHome.h"

#include "app/Application.h"
#include "net/HttpClient.h"
#include "net/UpdateChecker.h"
#include "ui/MainWindow.h"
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
