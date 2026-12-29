#include "TestHome.h"

#include <QtTest>

#include <QCoreApplication>
#include <QDir>
#include <QTemporaryDir>
#include <QStandardPaths>

#include "db/CatalogueDescriptor.h"
#include "pl/Version.h"
#include "settings/Settings.h"
#include "settings/SecretStore.h"

#include <QFile>

using namespace pl;

class TestSettings : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup() { Settings::setSecretStore(nullptr); }
    void watchedRootsRoundTrip();
    void appearanceDefaultsAndRoundTrip();
    void appearanceCarriesDarkModeOverAndRejectsNonsense();
    void lastViewRoundTripAndUnknown();
    void treeHiddenRanksRoundTrip();
    void organiseRecentFolders();
    void settingsFileIsOwnerOnly();
    void databasePathDefaultsToAppData();
    void databasePathHonoursOverride();
    void databasePathExpandsLeadingTilde();
    void catalogueDescriptorDefaultsToSqlite();
    void startsWithOnlyTheLocalCatalogue();
    void serverProfileHasItsOwnFileFoldersAndSources();
    void migratesEachOldSettingsShape_data();
    void migratesEachOldSettingsShape();
    void removingTheActiveServerFallsBackToLocal();
    void photoStorageRoundTrip();
    void windowStateRoundTrip();
    void captureCaptionFieldsDefaultsToNameOnly();
    void captureCaptionFieldsRoundTrip();
    void treePanelShownOnlyWhereTheTreeIsUsed();
    void inatSettingsDefaultEmptyAndRoundTrip();
    void secretsGoToTheKeychainNotTheFile();
    void secretsMoveFromTheFileWithABackup();
    void withoutAKeychainSecretsStayInTheFile();
    void removingAServerRemovesItsSecrets();

private:
    // Wipes any values a previous test wrote to the (test-mode) store.
    void clearStore() { QSettings().clear(); }
};

void TestSettings::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName(QString::fromLatin1(kOrgName));
    QCoreApplication::setOrganizationDomain(QString::fromLatin1(kOrgDomain));
    QCoreApplication::setApplicationName(QString::fromLatin1(kAppName));
    testhome::use();   // its own settings file: not the registry, nor the real one
}

void TestSettings::init()
{
    clearStore();
}

void TestSettings::watchedRootsRoundTrip()
{
    const QStringList roots{QStringLiteral("/photos/2024"), QStringLiteral("/photos/2025")};

    Settings writer;
    writer.setWatchedRoots(roots);

    QCOMPARE(Settings().watchedRoots(), roots);
}

void TestSettings::appearanceDefaultsAndRoundTrip()
{
    // Nothing stored: System, forest, comfortable, 100%, matching the theme.
    QCOMPARE(Settings().appearance(), AppearancePrefs{});

    AppearancePrefs p;
    p.themeMode = ThemeMode::Dark;
    p.accent = AccentPreset::Custom;
    p.customAccentHex = QStringLiteral("#12ab34");
    p.density = Density::Compact;
    p.fontScale = 1.25;
    p.viewerCanvas = ViewerCanvasTone::NeutralGrey;
    Settings().setAppearance(p);
    const AppearancePrefs back = Settings().appearance();
    QCOMPARE(back.themeMode, ThemeMode::Dark);
    QCOMPARE(back.accent, AccentPreset::Custom);
    QCOMPARE(back.customAccentHex, QStringLiteral("#12AB34"));
    QCOMPARE(back.density, Density::Compact);
    QCOMPARE(back.fontScale, 1.25);
    QCOMPARE(back.viewerCanvas, ViewerCanvasTone::NeutralGrey);

    Settings().setDarkModeEnabled(true);
    Settings().resetAppearance();
    QCOMPARE(Settings().appearance().themeMode, ThemeMode::Dark);   // from ui/darkMode, which stays
    QCOMPARE(Settings().appearance().accent, AccentPreset::Forest);
    QVERIFY(Settings().darkModeEnabled());
}

void TestSettings::lastViewRoundTripAndUnknown()
{
    QCOMPARE(Settings().lastView(), QStringLiteral("library"));   // never set
    for (const QString &view : {QStringLiteral("tree"), QStringLiteral("review"), QStringLiteral("inat"),
                                QStringLiteral("organise"), QStringLiteral("library")}) {
        Settings().setLastView(view);
        QCOMPARE(Settings().lastView(), view);
    }
    Settings().setLastView(QStringLiteral("somewhere else"));
    QCOMPARE(Settings().lastView(), QStringLiteral("library"));
}

// The default ranks: none hidden until chosen; kept sorted, once each.
void TestSettings::treeHiddenRanksRoundTrip()
{
    QVERIFY(Settings().treeHiddenRanks().isEmpty());
    Settings().setTreeHiddenRanks({QStringLiteral("tribe"), QStringLiteral("subfamily"), QString(),
                                   QStringLiteral("tribe")});
    QCOMPARE(Settings().treeHiddenRanks(), (QStringList{QStringLiteral("subfamily"), QStringLiteral("tribe")}));
    Settings().setTreeHiddenRanks({});
    QVERIFY(Settings().treeHiddenRanks().isEmpty());
}

void TestSettings::organiseRecentFolders()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QStringList dirs;
    for (int i = 0; i < 10; ++i) {
        dirs << tmp.filePath(QStringLiteral("day%1").arg(i));
        QVERIFY(QDir().mkpath(dirs.last()));
    }
    Settings s;
    QVERIFY(s.organiseRecentFolders().isEmpty());
    // Before any is kept: the last folder opened.
    s.setOrganiseFolder(dirs[0]);
    QCOMPARE(s.organiseRecentFolders(), QStringList{dirs[0]});

    s.addOrganiseRecentFolder(dirs[1]);
    s.addOrganiseRecentFolder(dirs[2]);
    s.addOrganiseRecentFolder(dirs[1] + QStringLiteral("/"));   // again: to the front, once
    QCOMPARE(s.organiseRecentFolders(), (QStringList{dirs[1], dirs[2]}));

    for (const QString &d : dirs)
        s.addOrganiseRecentFolder(d);
    const QStringList recent = s.organiseRecentFolders();
    QCOMPARE(recent.size(), Settings::kRecentOrganiseFolders);
    QCOMPARE(recent.first(), dirs[9]);

    // A folder gone since is left out; the next in line takes its place.
    QVERIFY(QDir(dirs[8]).removeRecursively());
    QVERIFY(!s.organiseRecentFolders().contains(dirs[8]));
    QCOMPARE(s.organiseRecentFolders().size(), Settings::kRecentOrganiseFolders);
    QCOMPARE(s.organiseRecentFolders().last(), dirs[1]);
}

void TestSettings::appearanceCarriesDarkModeOverAndRejectsNonsense()
{
    // Dark Mode, set before there was a theme choice, carries over...
    Settings().setDarkModeEnabled(true);
    QCOMPARE(Settings().appearance().themeMode, ThemeMode::Dark);
    Settings().setDarkModeEnabled(false);
    QCOMPARE(Settings().appearance().themeMode, ThemeMode::Light);
    // ...until the theme is chosen.
    AppearancePrefs p;
    p.themeMode = ThemeMode::System;
    Settings().setAppearance(p);
    QCOMPARE(Settings().appearance().themeMode, ThemeMode::System);

    // Values written by hand (or by a newer build) that make no sense.
    QSettings raw;
    raw.setValue(QStringLiteral("ui/themeMode"), QStringLiteral("purple"));
    raw.setValue(QStringLiteral("ui/accentPreset"), QStringLiteral("neon"));
    raw.setValue(QStringLiteral("ui/customAccentHex"), QStringLiteral("not a colour"));
    raw.setValue(QStringLiteral("ui/density"), QStringLiteral("tiny"));
    raw.setValue(QStringLiteral("ui/fontScale"), 3.0);
    raw.setValue(QStringLiteral("ui/viewerCanvasTone"), QStringLiteral("rainbow"));
    raw.sync();
    const AppearancePrefs read = Settings().appearance();
    QCOMPARE(read.themeMode, ThemeMode::System);
    QCOMPARE(read.accent, AccentPreset::Forest);
    QVERIFY(read.customAccentHex.isEmpty());
    QCOMPARE(read.density, Density::Comfortable);
    QCOMPARE(read.fontScale, 1.25);   // the nearest offered
    QCOMPARE(read.viewerCanvas, ViewerCanvasTone::MatchTheme);
    QCOMPARE(appearance::snapFontScale(1.04), 1.0);
    QCOMPARE(appearance::snapFontScale(0.5), 0.9);
    QCOMPARE(appearance::snapFontScale(-1), 1.0);
    QVERIFY(appearance::isValidHex(QStringLiteral("#A1b2C3")));
    QVERIFY(!appearance::isValidHex(QStringLiteral("#A1B2C")));
}

void TestSettings::databasePathDefaultsToAppData()
{
    const QString path = Settings().databasePath();
    QVERIFY(path.endsWith(QStringLiteral("catalogue.db")));
    QVERIFY(path.contains(QString::fromLatin1(kAppName)));
}

void TestSettings::databasePathHonoursOverride()
{
    Settings writer;
    writer.setDatabasePath(QStringLiteral("/srv/library/custom.db"));
    QCOMPARE(Settings().databasePath(), QStringLiteral("/srv/library/custom.db"));

    writer.setDatabasePath(QString());
    QVERIFY(Settings().databasePath().endsWith(QStringLiteral("catalogue.db")));
}

void TestSettings::databasePathExpandsLeadingTilde()
{
    // Qt never expands a shell-style "~" itself -- a path stored (typed by
    // the user, or hand-edited into the config file) with a literal leading
    // "~" must resolve to the real home directory, not a directory literally
    // named "~" wherever the app happens to be launched from.
    Settings writer;
    writer.setDatabasePath(QStringLiteral("~/library/custom.db"));
    QCOMPARE(Settings().databasePath(),
             QDir::homePath() + QStringLiteral("/library/custom.db"));

    writer.setDatabasePath(QStringLiteral("~"));
    QCOMPARE(Settings().databasePath(), QDir::homePath());

    // A path that merely contains a "~" elsewhere (not a leading shortcut)
    // is left alone.
    writer.setDatabasePath(QStringLiteral("/srv/lib~rary/custom.db"));
    QCOMPARE(Settings().databasePath(), QStringLiteral("/srv/lib~rary/custom.db"));
}

void TestSettings::catalogueDescriptorDefaultsToSqlite()
{
    const CatalogueDescriptor d = Settings().catalogueDescriptor();
    QCOMPARE(d.backend, CatalogueDescriptor::Backend::Sqlite);
    QVERIFY(d.sqlitePath.endsWith(QStringLiteral("catalogue.db")));
}

void TestSettings::windowStateRoundTrip()
{
    const QByteArray geometry = QByteArrayLiteral("\x01\x02geometry");
    const QByteArray state = QByteArrayLiteral("\x03\x04state");

    Settings writer;
    writer.setMainWindowGeometry(geometry);
    writer.setMainWindowState(state);

    Settings reader;
    QCOMPARE(reader.mainWindowGeometry(), geometry);
    QCOMPARE(reader.mainWindowState(), state);
}

void TestSettings::captureCaptionFieldsDefaultsToNameOnly()
{
    QCOMPARE(Settings().captureCaptionFields(), 1);   // CaptionName
}

void TestSettings::treePanelShownOnlyWhereTheTreeIsUsed()
{
    Settings settings;
    QVERIFY(settings.treePanelShown(QStringLiteral("tree")));
    QVERIFY(settings.treePanelShown(QStringLiteral("library")));
    QVERIFY(!settings.treePanelShown(QStringLiteral("review")));
    QVERIFY(!settings.treePanelShown(QStringLiteral("inat")));
    QVERIFY(!settings.treePanelShown(QStringLiteral("organise")));

    // Each view keeps what it was given.
    settings.setTreePanelShown(QStringLiteral("review"), true);
    settings.setTreePanelShown(QStringLiteral("library"), false);
    QVERIFY(Settings().treePanelShown(QStringLiteral("review")));
    QVERIFY(!Settings().treePanelShown(QStringLiteral("library")));
    QVERIFY(!Settings().treePanelShown(QStringLiteral("organise")));
}

void TestSettings::captureCaptionFieldsRoundTrip()
{
    Settings writer;
    writer.setCaptureCaptionFields(0b10110);   // taxon + date + filetype, say

    QCOMPARE(Settings().captureCaptionFields(), 0b10110);
}

void TestSettings::inatSettingsDefaultEmptyAndRoundTrip()
{
    QVERIFY(Settings().inatUsername().isEmpty());
    QVERIFY(Settings().inatApiToken().isEmpty());

    Settings writer;
    writer.setInatUsername(QStringLiteral("some_observer"));
    writer.setInatApiToken(QStringLiteral("test-token-value"));

    Settings reader;
    QCOMPARE(reader.inatUsername(), QStringLiteral("some_observer"));
    QCOMPARE(reader.inatApiToken(), QStringLiteral("test-token-value"));
}

void TestSettings::settingsFileIsOwnerOnly()
{
#ifdef Q_OS_WIN
    QSKIP("The settings file is per-user on Windows.");
#else
    QString path;
    {
        Settings s;
        s.setInatApiToken(QStringLiteral("a-secret"));
        s.sync();
        path = QSettings().fileName();
    }
    QVERIFY(QFile::exists(path));
    const QFileDevice::Permissions others = QFileDevice::ReadGroup | QFileDevice::WriteGroup
                                            | QFileDevice::ReadOther | QFileDevice::WriteOther;
    QVERIFY(!(QFile::permissions(path) & others));
    // Opened up by something else (an older version wrote it 664): closed again at start-up...
    QVERIFY(QFile::setPermissions(path, QFile::permissions(path) | others));
    {
        Settings s;
        QVERIFY(!(QFile::permissions(path) & others));
        // ...and it stays closed when rewritten.
        s.setInatApiToken(QStringLiteral("another"));
        s.sync();
    }
    QVERIFY(!(QFile::permissions(path) & others));
    QCOMPARE(Settings().inatApiToken(), QStringLiteral("another"));
#endif
}

void TestSettings::startsWithOnlyTheLocalCatalogue()
{
    Settings s;
    QCOMPARE(s.profiles().size(), 1);
    QVERIFY(s.activeProfile().isLocal());
    QVERIFY(!s.syncEnabled());
    QVERIFY(!s.syncEditing());
    QVERIFY(s.databasePath().endsWith(QStringLiteral("/catalogue.db")));
    QVERIFY(!s.databasePath().contains(QStringLiteral("/servers/")));
}

void TestSettings::serverProfileHasItsOwnFileFoldersAndSources()
{
    Settings s;
    const QString localDb = s.databasePath();
    s.setWatchedRoots({QStringLiteral("/home/me/Photos")});
    s.setSourceSyncedAt(QStringLiteral("ala"), QDateTime(QDate(2026, 1, 1), QTime(0, 0)));

    Settings::CatalogueProfile club;
    club.server = true;
    club.name = QStringLiteral("Nature Photo Club");
    club.pg.pgHost = QStringLiteral("db.example.com");
    club.pg.pgDbName = QStringLiteral("club");
    club.pg.pgUser = QStringLiteral("alice");
    club.userName = QStringLiteral("Alice");
    club.libraryRoot = QStringLiteral("/mnt/gdrive/Club Photos");
    const QString id = s.saveServerProfile(club);
    QCOMPARE(id, QStringLiteral("nature-photo-club"));
    // Saving without an id adds another (with its own id); with one, updates it.
    QCOMPARE(s.saveServerProfile(club), QStringLiteral("nature-photo-club-2"));
    QCOMPARE(s.profiles().size(), 3);
    s.removeServerProfile(QStringLiteral("nature-photo-club-2"));
    club.id = id;
    club.libraryRoot = QStringLiteral("/mnt/gdrive/Club Photos");
    QCOMPARE(s.saveServerProfile(club), id);
    QCOMPARE(s.profiles().size(), 2);

    s.setActiveProfile(id);
    QVERIFY(s.syncEnabled());
    QCOMPARE(s.activeProfile().name, club.name);
    QVERIFY(s.databasePath().endsWith(QStringLiteral("/servers/nature-photo-club/catalogue.db")));
    QCOMPARE(s.catalogueDescriptor().sqlitePath, s.databasePath());   // opened locally
    QCOMPARE(s.syncServerDescriptor().pgHost, club.pg.pgHost);
    QCOMPARE(s.libraryRoot(), club.libraryRoot);
    QCOMPARE(s.syncUserName(), QStringLiteral("Alice"));
    // Its own folders, download times and editing flag.
    QVERIFY(s.watchedRoots().isEmpty());
    QVERIFY(!s.sourceSyncedAt(QStringLiteral("ala")).isValid());
    s.setWatchedRoots({QStringLiteral("/mnt/gdrive/Club Photos/Birds")});
    s.setSyncEditing(true);

    // Back to Local: untouched.
    s.setActiveProfile(QStringLiteral("local"));
    QCOMPARE(s.databasePath(), localDb);
    QCOMPARE(s.watchedRoots(), QStringList{QStringLiteral("/home/me/Photos")});
    QVERIFY(s.sourceSyncedAt(QStringLiteral("ala")).isValid());
    QVERIFY(!s.syncEditing());
    // And the server kept its own.
    s.setActiveProfile(id);
    QCOMPARE(s.watchedRoots(), QStringList{QStringLiteral("/mnt/gdrive/Club Photos/Birds")});
    QVERIFY(s.syncEditing());
    QCOMPARE(Settings().activeProfile().id, id);   // persisted
}

void TestSettings::migratesEachOldSettingsShape_data()
{
    QTest::addColumn<QString>("backend");
    QTest::addColumn<bool>("withServer");
    QTest::addColumn<bool>("serverActive");
    QTest::newRow("local only") << QStringLiteral("sqlite") << false << false;
    QTest::newRow("local, a server set up earlier") << QStringLiteral("sqlite") << true << false;
    QTest::newRow("old direct postgres") << QStringLiteral("postgres") << true << true;
    QTest::newRow("sync mode") << QStringLiteral("sync") << true << true;
}

void TestSettings::migratesEachOldSettingsShape()
{
    QFETCH(QString, backend);
    QFETCH(bool, withServer);
    QFETCH(bool, serverActive);
    {
        QSettings raw;
        raw.setValue(QStringLiteral("library/backend"), backend);
        raw.setValue(QStringLiteral("library/watchedRoots"), QStringList{QStringLiteral("/home/me/Photos")});
        if (withServer) {
            raw.setValue(QStringLiteral("library/pg/host"), QStringLiteral("ep-x.neon.tech"));
            raw.setValue(QStringLiteral("library/pg/dbName"), QStringLiteral("photolifedb"));
            raw.setValue(QStringLiteral("library/pg/user"), QStringLiteral("owner"));
            raw.setValue(QStringLiteral("library/sync/userName"), QStringLiteral("chrisl"));
            raw.setValue(QStringLiteral("library/sync/libraryRoot"), QStringLiteral("/home/me/Photos"));
            raw.setValue(QStringLiteral("library/sync/editing"), true);
        }
    }
    Settings s;
    const QString localDb = s.profileDatabasePath(QStringLiteral("local"));
    QVERIFY(s.migrateProfiles());
    QVERIFY(!s.migrateProfiles());   // once only

    QCOMPARE(s.profiles().size(), withServer ? 2 : 1);
    QCOMPARE(s.syncEnabled(), serverActive);
    QVERIFY(!s.syncEditing());   // a fresh working copy: nothing is being edited yet
    if (withServer) {
        const auto server = s.profile(QStringLiteral("photolifedb"));
        QVERIFY(server);
        QCOMPARE(server->pg.pgHost, QStringLiteral("ep-x.neon.tech"));
        QCOMPARE(server->userName, QStringLiteral("chrisl"));
        QCOMPARE(server->libraryRoot, QStringLiteral("/home/me/Photos"));
    }
    // The existing catalogue file and folders stay the Local catalogue's.
    s.setActiveProfile(QStringLiteral("local"));
    QCOMPARE(s.databasePath(), localDb);
    QCOMPARE(s.watchedRoots(), QStringList{QStringLiteral("/home/me/Photos")});
}

void TestSettings::removingTheActiveServerFallsBackToLocal()
{
    Settings s;
    Settings::CatalogueProfile p;
    p.server = true;
    p.name = QStringLiteral("Club");
    p.pg.pgHost = QStringLiteral("h");
    const QString id = s.saveServerProfile(p);
    s.setActiveProfile(id);
    QVERIFY(s.syncEnabled());
    s.removeServerProfile(id);
    QVERIFY(!s.syncEnabled());
    QCOMPARE(s.profiles().size(), 1);
    s.setActiveProfile(QStringLiteral("no-such-server"));
    QVERIFY(s.activeProfile().isLocal());
}

void TestSettings::photoStorageRoundTrip()
{
    Settings s;
    Settings::CatalogueProfile p;
    p.server = true;
    p.name = QStringLiteral("Club");
    p.libraryRoot = QStringLiteral("/photos");
    const QString plain = s.saveServerProfile(p);
    QCOMPARE(s.profile(plain)->photoStore, QString::fromLatin1(Settings::kPhotoStoreNone));
    QVERIFY(!s.profile(plain)->syncsPhotos());

    p.id.clear();
    p.name = QStringLiteral("Club with R2");
    p.photoStore = QString::fromLatin1(Settings::kPhotoStoreS3);
    p.s3.endpoint = QStringLiteral("https://acct.r2.cloudflarestorage.com");
    p.s3.region = QStringLiteral("auto");
    p.s3.bucket = QStringLiteral("club-photos");
    p.s3.prefix = QStringLiteral("orchids");
    p.s3.accessKey = QStringLiteral("AKID");
    p.s3.secretKey = QStringLiteral("s3cr3t");
    const auto back = s.profile(s.saveServerProfile(p));
    QVERIFY(back && back->syncsPhotos());
    QCOMPARE(back->s3.endpoint, p.s3.endpoint);
    QCOMPARE(back->s3.bucket, p.s3.bucket);
    QCOMPARE(back->s3.prefix, p.s3.prefix);
    QCOMPARE(back->s3.accessKey, p.s3.accessKey);
    QCOMPARE(back->s3.secretKey, p.s3.secretKey);
    QVERIFY(back->s3.isComplete());
    QVERIFY(back->photosAllTrees);

    Settings::CatalogueProfile some = *back;
    some.photosAllTrees = false;
    some.photoTrees = {3, 7};
    const auto again = s.profile(s.saveServerProfile(some));
    QVERIFY(!again->photosAllTrees);
    QCOMPARE(again->photoTrees, (QList<int>{3, 7}));
}

namespace {
Settings::CatalogueProfile clubProfile()
{
    Settings::CatalogueProfile club;
    club.server = true;
    club.name = QStringLiteral("Club");
    club.pg.pgHost = QStringLiteral("db.example.com");
    club.pg.pgDbName = QStringLiteral("club");
    club.pg.pgUser = QStringLiteral("alice");
    club.pg.pgPassword = QStringLiteral("pg-secret");
    club.s3.secretKey = QStringLiteral("s3-secret");
    club.drive.clientSecret = QStringLiteral("drive-secret");
    club.drive.refreshToken = QStringLiteral("drive-refresh");
    return club;
}
} // namespace

void TestSettings::secretsGoToTheKeychainNotTheFile()
{
    MemorySecretStore keychain;
    Settings::setSecretStore(&keychain);
    Settings s;
    s.setInatApiToken(QStringLiteral("eyJ.token"));
    const QString id = s.saveServerProfile(clubProfile());
    QCOMPARE(Settings().inatApiToken(), QStringLiteral("eyJ.token"));
    const Settings::CatalogueProfile back = *Settings().profile(id);
    QCOMPARE(back.pg.pgPassword, QStringLiteral("pg-secret"));
    QCOMPARE(back.s3.secretKey, QStringLiteral("s3-secret"));
    QCOMPARE(back.drive.clientSecret, QStringLiteral("drive-secret"));
    QCOMPARE(back.drive.refreshToken, QStringLiteral("drive-refresh"));
    QVERIFY(!s.secretsInFile());
    QSettings raw;
    QVERIFY(!raw.contains(QStringLiteral("inat/apiToken")));
    QVERIFY(!raw.contains(QStringLiteral("servers/%1/pg/password").arg(id)));
    QCOMPARE(keychain.values().value(QStringLiteral("servers/%1/pg/password").arg(id)), QStringLiteral("pg-secret"));
    // Clearing one removes it from the keychain.
    s.setInatApiToken(QString());
    QVERIFY(!keychain.values().contains(QStringLiteral("inat/apiToken")));
    QVERIFY(Settings().inatApiToken().isEmpty());
}

void TestSettings::secretsMoveFromTheFileWithABackup()
{
    // Written before there was a keychain: in the file.
    QString id;
    {
        Settings s;
        s.setInatApiToken(QStringLiteral("eyJ.token"));
        id = s.saveServerProfile(clubProfile());
        QVERIFY(s.secretsInFile());
    }
    MemorySecretStore keychain;
    Settings::setSecretStore(&keychain);
    Settings s;
    QString backup;
    QCOMPARE(s.moveSecretsToKeychain(&backup), 5);
    QVERIFY(!s.secretsInFile());
    QCOMPARE(s.inatApiToken(), QStringLiteral("eyJ.token"));
    QCOMPARE(s.profile(id)->pg.pgPassword, QStringLiteral("pg-secret"));
    // The file as it was, for an older PhotoLife: owner-only.
    QVERIFY(QFile::exists(backup));
    QSettings old(backup, QSettings::IniFormat);
    QCOMPARE(old.value(QStringLiteral("inat/apiToken")).toString(), QStringLiteral("eyJ.token"));
#ifndef Q_OS_WIN
    QCOMPARE(QFile::permissions(backup) & (QFileDevice::ReadGroup | QFileDevice::ReadOther), QFileDevice::Permissions());
#endif
    QCOMPARE(s.moveSecretsToKeychain(), 0);   // nothing left to move
    QFile::remove(backup);
}

void TestSettings::withoutAKeychainSecretsStayInTheFile()
{
    MemorySecretStore none(false);
    Settings::setSecretStore(&none);
    Settings s;
    s.setInatApiToken(QStringLiteral("eyJ.token"));
    QCOMPARE(Settings().inatApiToken(), QStringLiteral("eyJ.token"));
    QVERIFY(s.secretsInFile());
    QCOMPARE(s.moveSecretsToKeychain(), -1);
    QVERIFY(none.values().isEmpty());
}

void TestSettings::removingAServerRemovesItsSecrets()
{
    MemorySecretStore keychain;
    Settings::setSecretStore(&keychain);
    Settings s;
    const QString id = s.saveServerProfile(clubProfile());
    QCOMPARE(keychain.values().size(), 4);
    s.removeServerProfile(id);
    QVERIFY(keychain.values().isEmpty());
}

QTEST_GUILESS_MAIN(TestSettings)
#include "tst_settings.moc"
