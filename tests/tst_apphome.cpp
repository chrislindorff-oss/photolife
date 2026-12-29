// PHOTOLIFE_HOME: settings, catalogue and caches all under one folder, the
// settings a file there on every system (on Windows, not the registry),
// so tests never share them with each other or with a real PhotoLife.

#include "app/AppHome.h"
#include "settings/Settings.h"

#include <QCoreApplication>
#include <QDir>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

using namespace pl;

class TstAppHome : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_home;

private slots:
    void initTestCase()
    {
        QVERIFY(m_home.isValid());
        QCoreApplication::setOrganizationName(QStringLiteral("PhotoLifeTests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_apphome"));
        // XDG somewhere else: the override has to win on its own.
        qputenv("XDG_CONFIG_HOME", m_home.filePath(QStringLiteral("elsewhere")).toUtf8());
        qputenv("XDG_DATA_HOME", m_home.filePath(QStringLiteral("elsewhere")).toUtf8());
        qputenv("PHOTOLIFE_HOME", m_home.path().toUtf8());
        AppHome::apply();
    }

    void everythingUnderTheHome()
    {
        const QString home = QDir(m_home.path()).absolutePath();
        QCOMPARE(AppHome::overrideDir(), home);
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
        const QSettings::Format format = QSettings::IniFormat;   // not the registry or a plist
        const QString ext = QStringLiteral(".ini");
#else
        const QSettings::Format format = QSettings::NativeFormat;   // already a file: the same .conf
        const QString ext = QStringLiteral(".conf");
#endif
        QCOMPARE(AppHome::settingsFormat(), format);
        QCOMPARE(AppHome::dataDir(), home + QStringLiteral("/data/PhotoLifeTests/tst_apphome"));
        QCOMPARE(AppHome::cacheDir(), home + QStringLiteral("/cache/PhotoLifeTests/tst_apphome"));

        // A plain QSettings too (as tests clear theirs with): the same INI file.
        QSettings plain;
        QCOMPARE(plain.format(), format);
        const QString file = home + QStringLiteral("/config/PhotoLifeTests/tst_apphome") + ext;
        QCOMPARE(QDir::cleanPath(plain.fileName()), file);

        {
            Settings settings;
            settings.setInatUsername(QStringLiteral("naturalist42"));
            QVERIFY(settings.databasePath().startsWith(home + QStringLiteral("/data/")));
        }
        QVERIFY(QFileInfo::exists(file));
        QSettings again;
        again.sync();
        QVERIFY(!again.allKeys().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TstAppHome)
#include "tst_apphome.moc"
