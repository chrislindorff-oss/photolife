// The main window with an empty catalogue: the actions that need a tree or
// photos are grey and say why, and what used to be a message box comes as a
// notice. No network: both HTTP clients answer from a fake.

#include "FakeTransport.h"

#include "app/Application.h"
#include "net/HttpClient.h"
#include "net/UpdateChecker.h"
#include "ui/MainWindow.h"

#include <QAction>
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
        qputenv("XDG_CONFIG_HOME", m_home.filePath(QStringLiteral("config")).toUtf8());
        qputenv("XDG_DATA_HOME", m_home.filePath(QStringLiteral("data")).toUtf8());
        qputenv("XDG_CACHE_HOME", m_home.filePath(QStringLiteral("cache")).toUtf8());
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
        QAction *missing = action(window, QStringLiteral("Remove Photos With Missing Files…"));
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
        action(window, QStringLiteral("Remove Photos With Missing Files…"))->trigger();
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
