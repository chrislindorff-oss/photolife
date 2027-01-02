#include "settings/Settings.h"

#include "app/AppHome.h"

#include "settings/SecretStore.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QObject>
#include <QStandardPaths>

#include <algorithm>

namespace pl {
namespace {
constexpr auto kWatchedRoots = "library/watchedRoots";
constexpr auto kDatabasePath = "library/databasePath";
constexpr auto kCatalogueBackend = "library/backend";   // "sqlite" | "postgres"
constexpr auto kPgHost = "library/pg/host";
constexpr auto kPgPort = "library/pg/port";
constexpr auto kPgDbName = "library/pg/dbName";
constexpr auto kPgUser = "library/pg/user";
constexpr auto kPgPassword = "library/pg/password";   // stored in plain text, like inatApiToken()
constexpr auto kPgSslMode = "library/pg/sslMode";
constexpr auto kSyncUserName = "library/sync/userName";
constexpr auto kLibraryRoot = "library/sync/libraryRoot";
constexpr auto kSyncEditing = "library/sync/editing";
constexpr auto kSyncConfirmSend = "library/sync/confirmSend";
constexpr auto kWindowGeometry = "ui/mainWindow/geometry";
constexpr auto kWindowState = "ui/mainWindow/state";
constexpr auto kCaptionFields = "ui/captureGrid/captionFields";
constexpr auto kDarkMode = "ui/darkMode";
constexpr auto kAppearanceVersion = "ui/appearanceVersion";
constexpr auto kThemeMode = "ui/themeMode";
constexpr auto kAccentPreset = "ui/accentPreset";
constexpr auto kCustomAccentHex = "ui/customAccentHex";
constexpr auto kDensity = "ui/density";
constexpr auto kFontScale = "ui/fontScale";
constexpr auto kViewerCanvasTone = "ui/viewerCanvasTone";
constexpr auto kShowMapLocality = "ui/showMapLocality";
constexpr auto kInatUsername = "inat/username";
constexpr auto kInatApiToken = "inat/apiToken";
constexpr auto kEbirdApiKey = "ebird/apiKey";
constexpr auto kExportDestFolder = "export/destFolder";
constexpr auto kExportCollectionFolder = "export/collectionFolder";
constexpr auto kExportIncludeRaw = "export/includeRaw";
constexpr auto kExportThumbnailsOnly = "export/thumbnailsOnly";
constexpr auto kExportRenameFiles = "export/renameFiles";
constexpr auto kExportFileNamePattern = "export/fileNamePattern";   // JSON
constexpr auto kExportAuthorName = "export/authorName";
constexpr auto kLibraryRenamePattern = "library/renamePattern";   // JSON
constexpr auto kContactSheetOptions = "export/contactSheet/options";   // JSON
constexpr auto kContactSheetFolder = "export/contactSheet/folder";

// Qt's QFile/QDir never expand a shell-style leading "~" -- a path typed or
// hand-edited that way would otherwise be taken completely literally (as a
// real subdirectory named "~"), silently opening/creating a catalogue in
// the wrong place instead of failing loudly.
QString expandHome(const QString &path)
{
    if (path == QStringLiteral("~"))
        return QDir::homePath();
    if (path.startsWith(QStringLiteral("~/")))
        return QDir::homePath() + path.mid(1);
    return path;
}
} // namespace

// The settings file: the system's own place, or PHOTOLIFE_HOME's (AppHome).
Settings::Settings()
    : m_settings(AppHome::settingsFormat(), QSettings::UserScope, QCoreApplication::organizationName(),
                 QCoreApplication::applicationName())
{
    protectFile();
}

Settings::~Settings()
{
    m_settings.sync();
    protectFile();
}

void Settings::protectFile()
{
#ifndef Q_OS_WIN
    const QString path = m_settings.fileName();
    const QFileDevice::Permissions others = QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ExeGroup
                                            | QFileDevice::ReadOther | QFileDevice::WriteOther | QFileDevice::ExeOther;
    if (QFile::exists(path) && (QFile::permissions(path) & others))
        QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#endif
}

// --- catalogue profiles -------------------------------------------------------

namespace {

constexpr auto kActiveProfile = "catalogues/active";
constexpr auto kProfilesMigrated = "catalogues/migrated";
constexpr auto kServersGroup = "servers";

QString dataDir()
{
    return AppHome::dataDir();
}

// "Photo Club (Neon)" -> "photo-club-neon"
QString slug(const QString &name)
{
    QString out;
    for (const QChar c : name.toLower()) {
        if (c.isLetterOrNumber() && c.unicode() < 128)
            out += c;
        else if (!out.endsWith(QLatin1Char('-')))
            out += QLatin1Char('-');
    }
    while (out.endsWith(QLatin1Char('-')))
        out.chop(1);
    while (out.startsWith(QLatin1Char('-')))
        out.remove(0, 1);
    return out.isEmpty() ? QStringLiteral("server") : out;
}

QString serverKey(const QString &id, const QString &key)
{
    return QStringLiteral("%1/%2/%3").arg(QLatin1String(kServersGroup), id, key);
}

} // namespace

namespace {
SecretStore *g_secrets = nullptr;
const char *const kServerSecretKeys[] = {"pg/password", "photos/s3/secretKey", "photos/drive/clientSecret",
                                         "photos/drive/refreshToken"};
} // namespace

void Settings::setSecretStore(SecretStore *store)
{
    g_secrets = store;
}

SecretStore *Settings::secretStore()
{
    return g_secrets;
}

QString Settings::secretValue(const QString &key) const
{
    if (g_secrets) {
        if (const std::optional<QString> v = g_secrets->read(key))
            return *v;
    }
    return m_settings.value(key).toString();
}

void Settings::setSecretValue(const QString &key, const QString &value)
{
    if (g_secrets && g_secrets->available() && g_secrets->write(key, value)) {
        m_settings.remove(key);
        return;
    }
    if (value.isEmpty())
        m_settings.remove(key);
    else
        m_settings.setValue(key, value);
}

QStringList Settings::secretKeys() const
{
    QStringList keys{QLatin1String(kInatApiToken), QLatin1String(kEbirdApiKey), QLatin1String(kPgPassword)};
    m_settings.beginGroup(QLatin1String(kServersGroup));
    const QStringList ids = m_settings.childGroups();
    m_settings.endGroup();
    for (const QString &id : ids) {
        for (const char *key : kServerSecretKeys)
            keys << serverKey(id, QLatin1String(key));
    }
    return keys;
}

bool Settings::secretsInFile() const
{
    const QStringList keys = secretKeys();
    return std::any_of(keys.cbegin(), keys.cend(),
                       [this](const QString &k) { return !m_settings.value(k).toString().isEmpty(); });
}

int Settings::moveSecretsToKeychain(QString *backupPath)
{
    if (!g_secrets || !g_secrets->available())
        return -1;
    QStringList inFile;
    for (const QString &k : secretKeys()) {
        if (!m_settings.value(k).toString().isEmpty())
            inFile << k;
    }
    if (inFile.isEmpty())
        return 0;
    // A copy of the file as it was, in case of a step back to an older PhotoLife.
    m_settings.sync();
    QString backup;
    if (QFileInfo::exists(m_settings.fileName())) {
        // A settings file (Linux): copied as it is.
        backup = m_settings.fileName() + QStringLiteral(".bak");
        QFile::remove(backup);
        if (!QFile::copy(m_settings.fileName(), backup))
            return 0;   // no backup, no move
    } else {
        // In the registry (Windows), so there's no file to copy: every
        // setting is written to one, beside the catalogue.
        const QString dir = dataDir();
        QDir().mkpath(dir);
        backup = QDir(dir).filePath(QStringLiteral("PhotoLife-settings.bak.ini"));
        QFile::remove(backup);
        {
            QSettings copy(backup, QSettings::IniFormat);
            const QStringList keys = m_settings.allKeys();
            for (const QString &k : keys)
                copy.setValue(k, m_settings.value(k));
            copy.sync();
            if (copy.status() != QSettings::NoError)
                return 0;
        }
        if (!QFileInfo::exists(backup))
            return 0;
    }
    QFile::setPermissions(backup, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    if (backupPath)
        *backupPath = backup;
    int moved = 0;
    for (const QString &k : std::as_const(inFile)) {
        const QString value = m_settings.value(k).toString();
        if (g_secrets->write(k, value) && g_secrets->read(k) == value) {
            m_settings.remove(k);
            ++moved;
        }
    }
    m_settings.sync();
    return moved;
}

bool Settings::keychainNoteShown() const
{
    return m_settings.value(QStringLiteral("secrets/keychainNoteShown"), false).toBool();
}

void Settings::setKeychainNoteShown(bool shown)
{
    m_settings.setValue(QStringLiteral("secrets/keychainNoteShown"), shown);
}


QString Settings::activeServerId() const
{
    const QString id = m_settings.value(QLatin1String(kActiveProfile)).toString();
    if (id.isEmpty() || id == QLatin1String(kLocalProfileId))
        return {};
    return m_settings.contains(serverKey(id, QStringLiteral("name"))) ? id : QString();
}

QString Settings::profileKey(const QString &serverKeyName, const QString &localKey) const
{
    const QString id = activeServerId();
    return id.isEmpty() ? localKey : serverKey(id, serverKeyName);
}

std::optional<Settings::CatalogueProfile> Settings::profile(const QString &id) const
{
    if (id.isEmpty() || id == QLatin1String(kLocalProfileId)) {
        CatalogueProfile local;
        local.id = QString::fromLatin1(kLocalProfileId);
        local.name = QObject::tr("Local catalogue");
        return local;
    }
    if (!m_settings.contains(serverKey(id, QStringLiteral("name"))))
        return std::nullopt;
    CatalogueProfile p;
    p.id = id;
    p.server = true;
    auto v = [&](const char *key, const QVariant &fallback = {}) {
        return m_settings.value(serverKey(id, QLatin1String(key)), fallback);
    };
    p.name = v("name").toString();
    p.pg.backend = CatalogueDescriptor::Backend::Postgres;
    p.pg.pgHost = v("pg/host").toString();
    p.pg.pgPort = v("pg/port", 5432).toInt();
    p.pg.pgDbName = v("pg/dbName").toString();
    p.pg.pgUser = v("pg/user").toString();
    p.pg.pgPassword = secretValue(serverKey(id, QStringLiteral("pg/password")));
    p.pg.pgSslMode = v("pg/sslMode", QStringLiteral("require")).toString();
    p.userName = v("userName").toString();
    p.libraryRoot = v("libraryRoot").toString();
    p.photoStore = v("photos/store", QString::fromLatin1(kPhotoStoreNone)).toString();
    p.s3.endpoint = v("photos/s3/endpoint").toString();
    p.s3.region = v("photos/s3/region", QStringLiteral("auto")).toString();
    p.s3.bucket = v("photos/s3/bucket").toString();
    p.s3.prefix = v("photos/s3/prefix").toString();
    p.s3.accessKey = v("photos/s3/accessKey").toString();
    p.s3.secretKey = secretValue(serverKey(id, QStringLiteral("photos/s3/secretKey")));
    p.drive.clientId = v("photos/drive/clientId").toString();
    p.drive.clientSecret = secretValue(serverKey(id, QStringLiteral("photos/drive/clientSecret")));
    p.drive.folderId = v("photos/drive/folder").toString();
    p.drive.refreshToken = secretValue(serverKey(id, QStringLiteral("photos/drive/refreshToken")));
    p.drive.account = v("photos/drive/account").toString();
    p.photosAllTrees = v("photos/allTrees", true).toBool();
    p.photosWhenDeletedHere = v("photos/whenDeletedHere", QStringLiteral("ask")).toString();
    for (const QString &id : v("photos/trees").toStringList())
        p.photoTrees << id.toInt();
    return p;
}

QList<Settings::CatalogueProfile> Settings::profiles() const
{
    QList<CatalogueProfile> out{*profile(QString::fromLatin1(kLocalProfileId))};
    m_settings.beginGroup(QLatin1String(kServersGroup));
    const QStringList ids = m_settings.childGroups();
    m_settings.endGroup();
    QList<CatalogueProfile> servers;
    for (const QString &id : ids) {
        if (const auto p = profile(id))
            servers << *p;
    }
    std::sort(servers.begin(), servers.end(), [](const CatalogueProfile &a, const CatalogueProfile &b) {
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    return out + servers;
}

Settings::CatalogueProfile Settings::activeProfile() const
{
    return *profile(activeServerId());
}

void Settings::setActiveProfile(const QString &id)
{
    m_settings.setValue(QLatin1String(kActiveProfile),
                        profile(id) ? id : QString::fromLatin1(kLocalProfileId));
}

QString Settings::saveServerProfile(const CatalogueProfile &p)
{
    QString id = p.id;
    if (id.isEmpty() || id == QLatin1String(kLocalProfileId)) {
        const QString base = slug(p.name);
        id = base;
        for (int n = 2; profile(id) || id == QLatin1String(kLocalProfileId); ++n)
            id = QStringLiteral("%1-%2").arg(base).arg(n);
    }
    auto set = [&](const char *key, const QVariant &value) {
        m_settings.setValue(serverKey(id, QLatin1String(key)), value);
    };
    set("name", p.name.trimmed().isEmpty() ? p.pg.pgDbName : p.name.trimmed());
    set("pg/host", p.pg.pgHost);
    set("pg/port", p.pg.pgPort);
    set("pg/dbName", p.pg.pgDbName);
    set("pg/user", p.pg.pgUser);
    setSecretValue(serverKey(id, QStringLiteral("pg/password")), p.pg.pgPassword);
    set("pg/sslMode", p.pg.pgSslMode);
    set("userName", p.userName.trimmed());
    set("libraryRoot", p.libraryRoot.trimmed());
    set("photos/store", p.photoStore);
    set("photos/s3/endpoint", p.s3.endpoint.trimmed());
    set("photos/s3/region", p.s3.region.trimmed());
    set("photos/s3/bucket", p.s3.bucket.trimmed());
    set("photos/s3/prefix", p.s3.prefix.trimmed());
    set("photos/s3/accessKey", p.s3.accessKey.trimmed());
    setSecretValue(serverKey(id, QStringLiteral("photos/s3/secretKey")), p.s3.secretKey);
    set("photos/drive/clientId", p.drive.clientId.trimmed());
    setSecretValue(serverKey(id, QStringLiteral("photos/drive/clientSecret")), p.drive.clientSecret.trimmed());
    set("photos/drive/folder", libsync::DriveConfig::folderIdFrom(p.drive.folderId));
    setSecretValue(serverKey(id, QStringLiteral("photos/drive/refreshToken")), p.drive.refreshToken);
    set("photos/drive/account", p.drive.account);
    set("photos/allTrees", p.photosAllTrees);
    set("photos/whenDeletedHere", p.photosWhenDeletedHere);
    QStringList trees;
    for (const int id : p.photoTrees)
        trees << QString::number(id);
    set("photos/trees", trees);
    return id;
}

void Settings::removeServerProfile(const QString &id)
{
    if (id.isEmpty() || id == QLatin1String(kLocalProfileId) || !profile(id))
        return;
    if (m_settings.value(QLatin1String(kActiveProfile)).toString() == id)
        setActiveProfile(QString::fromLatin1(kLocalProfileId));
    if (g_secrets && g_secrets->available()) {
        for (const char *key : kServerSecretKeys)
            g_secrets->write(serverKey(id, QLatin1String(key)), QString());
    }
    m_settings.remove(QStringLiteral("%1/%2").arg(QLatin1String(kServersGroup), id));
}

QString Settings::profileDatabasePath(const QString &id) const
{
    if (id.isEmpty() || id == QLatin1String(kLocalProfileId)) {
        const QString configured = m_settings.value(QLatin1String(kDatabasePath)).toString();
        return configured.isEmpty() ? QDir(dataDir()).filePath(QStringLiteral("catalogue.db"))
                                    : expandHome(configured);
    }
    return QDir(dataDir()).filePath(QStringLiteral("servers/%1/catalogue.db").arg(id));
}

bool Settings::migrateProfiles()
{
    if (m_settings.value(QLatin1String(kProfilesMigrated)).toBool())
        return false;
    m_settings.setValue(QLatin1String(kProfilesMigrated), true);

    // Before profiles: one catalogue, and maybe one server (the old direct
    // Postgres mode, or sync mode). The catalogue file stays the Local one,
    // exactly as it is; the server becomes a profile whose working copy
    // starts empty (it's downloaded on first use).
    const QString backend = m_settings.value(QLatin1String(kCatalogueBackend)).toString();
    const QString host = m_settings.value(QLatin1String(kPgHost)).toString();
    QString serverId;
    if (!host.isEmpty()) {
        CatalogueProfile p;
        p.server = true;
        p.pg.backend = CatalogueDescriptor::Backend::Postgres;
        p.pg.pgHost = host;
        p.pg.pgPort = m_settings.value(QLatin1String(kPgPort), 5432).toInt();
        p.pg.pgDbName = m_settings.value(QLatin1String(kPgDbName)).toString();
        p.pg.pgUser = m_settings.value(QLatin1String(kPgUser)).toString();
        p.pg.pgPassword = secretValue(QLatin1String(kPgPassword));
        p.pg.pgSslMode = m_settings.value(QLatin1String(kPgSslMode), QStringLiteral("require")).toString();
        p.name = p.pg.pgDbName.isEmpty() ? host : p.pg.pgDbName;
        p.userName = m_settings.value(QLatin1String(kSyncUserName)).toString();
        p.libraryRoot = m_settings.value(QLatin1String(kLibraryRoot)).toString();
        serverId = saveServerProfile(p);
    }
    const bool serverWasActive = backend == QLatin1String("sync") || backend == QLatin1String("postgres");
    setActiveProfile(serverWasActive && !serverId.isEmpty() ? serverId
                                                            : QString::fromLatin1(kLocalProfileId));
    m_settings.setValue(QLatin1String(kCatalogueBackend), QStringLiteral("sqlite"));
    m_settings.remove(QLatin1String(kSyncEditing));
    return true;
}

// --- the active profile's catalogue settings ----------------------------------

QStringList Settings::watchedRoots() const
{
    return m_settings.value(profileKey(QStringLiteral("watchedRoots"), QLatin1String(kWatchedRoots)))
        .toStringList();
}

void Settings::setWatchedRoots(const QStringList &roots)
{
    m_settings.setValue(profileKey(QStringLiteral("watchedRoots"), QLatin1String(kWatchedRoots)), roots);
}

bool Settings::rejectAsk() const
{
    return m_settings.value(profileKey(QStringLiteral("rejectAsk"), QStringLiteral("library/rejectAsk")), true).toBool();
}

void Settings::setRejectAsk(bool on)
{
    m_settings.setValue(profileKey(QStringLiteral("rejectAsk"), QStringLiteral("library/rejectAsk")), on);
}

bool Settings::rejectRename() const
{
    return m_settings.value(profileKey(QStringLiteral("rejectRename"), QStringLiteral("library/rejectRename")), false)
        .toBool();
}

void Settings::setRejectRename(bool on)
{
    m_settings.setValue(profileKey(QStringLiteral("rejectRename"), QStringLiteral("library/rejectRename")), on);
}

int Settings::startupTree() const
{
    return m_settings.value(profileKey(QStringLiteral("startupTree"), QStringLiteral("library/startupTree")), 0)
        .toInt();
}

void Settings::setStartupTree(int projectId)
{
    m_settings.setValue(profileKey(QStringLiteral("startupTree"), QStringLiteral("library/startupTree")),
                        qMax(0, projectId));
}

int Settings::lastTree() const
{
    return m_settings.value(profileKey(QStringLiteral("lastTree"), QStringLiteral("library/lastTree")), 0).toInt();
}

void Settings::setLastTree(int projectId)
{
    m_settings.setValue(profileKey(QStringLiteral("lastTree"), QStringLiteral("library/lastTree")),
                        qMax(0, projectId));
}

QString Settings::databasePath() const
{
    return profileDatabasePath(activeServerId());
}

void Settings::setDatabasePath(const QString &path)
{
    m_settings.setValue(QLatin1String(kDatabasePath), path);   // the Local catalogue's
}

CatalogueDescriptor Settings::catalogueDescriptor() const
{
    return CatalogueDescriptor::sqlite(databasePath());
}

void Settings::setCatalogueDescriptor(const CatalogueDescriptor &descriptor)
{
    if (descriptor.backend == CatalogueDescriptor::Backend::Postgres) {
        // Pre-profile form, kept for migrateProfiles() (and old settings).
        m_settings.setValue(QLatin1String(kCatalogueBackend), QStringLiteral("postgres"));
        m_settings.setValue(QLatin1String(kPgHost), descriptor.pgHost);
        m_settings.setValue(QLatin1String(kPgPort), descriptor.pgPort);
        m_settings.setValue(QLatin1String(kPgDbName), descriptor.pgDbName);
        m_settings.setValue(QLatin1String(kPgUser), descriptor.pgUser);
        setSecretValue(QLatin1String(kPgPassword), descriptor.pgPassword);
        m_settings.setValue(QLatin1String(kPgSslMode), descriptor.pgSslMode);
    } else {
        setDatabasePath(descriptor.sqlitePath);
    }
}

bool Settings::syncEnabled() const
{
    return !activeServerId().isEmpty();
}

CatalogueDescriptor Settings::syncServerDescriptor() const
{
    return activeProfile().pg;
}

QString Settings::syncUserName() const
{
    QString fallback = qEnvironmentVariable("USER");
    if (fallback.isEmpty())
        fallback = qEnvironmentVariable("USERNAME");
    const QString name = activeProfile().userName;
    return name.isEmpty() ? fallback : name;
}

void Settings::setSyncUserName(const QString &name)
{
    if (const QString id = activeServerId(); !id.isEmpty())
        m_settings.setValue(serverKey(id, QStringLiteral("userName")), name.trimmed());
}

QString Settings::libraryRoot() const
{
    return activeProfile().libraryRoot;
}

void Settings::setLibraryRoot(const QString &root)
{
    if (const QString id = activeServerId(); !id.isEmpty())
        m_settings.setValue(serverKey(id, QStringLiteral("libraryRoot")), root.trimmed());
}

bool Settings::syncEditing() const
{
    const QString id = activeServerId();
    return !id.isEmpty() && m_settings.value(serverKey(id, QStringLiteral("editing")), false).toBool();
}

void Settings::setSyncEditing(bool editing)
{
    if (const QString id = activeServerId(); !id.isEmpty())
        m_settings.setValue(serverKey(id, QStringLiteral("editing")), editing);
}

bool Settings::syncConfirmSend() const
{
    return m_settings.value(QLatin1String(kSyncConfirmSend), true).toBool();
}

void Settings::setSyncConfirmSend(bool confirm)
{
    m_settings.setValue(QLatin1String(kSyncConfirmSend), confirm);
}

void Settings::sync()
{
    m_settings.sync();
    protectFile();
}

QByteArray Settings::mainWindowGeometry() const
{
    return m_settings.value(QLatin1String(kWindowGeometry)).toByteArray();
}

void Settings::setMainWindowGeometry(const QByteArray &geometry)
{
    m_settings.setValue(QLatin1String(kWindowGeometry), geometry);
}

QByteArray Settings::mainWindowState() const
{
    return m_settings.value(QLatin1String(kWindowState)).toByteArray();
}

void Settings::setMainWindowState(const QByteArray &state)
{
    m_settings.setValue(QLatin1String(kWindowState), state);
}

bool Settings::commonNameFirst() const
{
    return m_settings.value(QStringLiteral("ui/commonNameFirst"), false).toBool();
}

void Settings::setCommonNameFirst(bool on)
{
    m_settings.setValue(QStringLiteral("ui/commonNameFirst"), on);
}

int Settings::captureCaptionFields() const
{
    return m_settings.value(QLatin1String(kCaptionFields), 1).toInt();   // 1 = CaptionName
}

void Settings::setCaptureCaptionFields(int fields)
{
    m_settings.setValue(QLatin1String(kCaptionFields), fields);
}

bool Settings::darkModeEnabled() const
{
    return m_settings.value(QLatin1String(kDarkMode), false).toBool();
}

void Settings::setDarkModeEnabled(bool enabled)
{
    m_settings.setValue(QLatin1String(kDarkMode), enabled);
}

AppearancePrefs Settings::appearance() const
{
    AppearancePrefs p;
    if (m_settings.contains(QLatin1String(kThemeMode)))
        p.themeMode = appearance::themeModeFrom(m_settings.value(QLatin1String(kThemeMode)).toString());
    else if (m_settings.contains(QLatin1String(kDarkMode)))
        p.themeMode = darkModeEnabled() ? ThemeMode::Dark : ThemeMode::Light;
    p.accent = appearance::accentFrom(m_settings.value(QLatin1String(kAccentPreset)).toString());
    const QString hex = m_settings.value(QLatin1String(kCustomAccentHex)).toString().trimmed();
    p.customAccentHex = appearance::isValidHex(hex) ? hex.toUpper() : QString();
    p.density = appearance::densityFrom(m_settings.value(QLatin1String(kDensity)).toString());
    bool ok = false;
    const double scale = m_settings.value(QLatin1String(kFontScale), 1.0).toDouble(&ok);
    p.fontScale = appearance::snapFontScale(ok ? scale : 1.0);
    p.viewerCanvas = appearance::viewerCanvasFrom(m_settings.value(QLatin1String(kViewerCanvasTone)).toString());
    return p;
}

void Settings::setAppearance(const AppearancePrefs &p)
{
    m_settings.setValue(QLatin1String(kAppearanceVersion), appearance::kVersion);
    m_settings.setValue(QLatin1String(kThemeMode), appearance::toString(p.themeMode));
    m_settings.setValue(QLatin1String(kAccentPreset), appearance::toString(p.accent));
    if (appearance::isValidHex(p.customAccentHex))
        m_settings.setValue(QLatin1String(kCustomAccentHex), p.customAccentHex.trimmed().toUpper());
    else
        m_settings.remove(QLatin1String(kCustomAccentHex));
    m_settings.setValue(QLatin1String(kDensity), appearance::toString(p.density));
    m_settings.setValue(QLatin1String(kFontScale), appearance::snapFontScale(p.fontScale));
    m_settings.setValue(QLatin1String(kViewerCanvasTone), appearance::toString(p.viewerCanvas));
}

void Settings::resetAppearance()
{
    for (const char *key : {kAppearanceVersion, kThemeMode, kAccentPreset, kCustomAccentHex, kDensity, kFontScale,
                            kViewerCanvasTone})
        m_settings.remove(QLatin1String(key));
}

bool Settings::missingShowsInfraspecific() const
{
    return m_settings.value(QStringLiteral("ui/missingShowsInfraspecific"), true).toBool();
}

void Settings::setMissingShowsInfraspecific(bool shown)
{
    m_settings.setValue(QStringLiteral("ui/missingShowsInfraspecific"), shown);
}

bool Settings::missingAsGrid() const
{
    return m_settings.value(QStringLiteral("ui/missingAsGrid"), false).toBool();
}

void Settings::setMissingAsGrid(bool grid)
{
    m_settings.setValue(QStringLiteral("ui/missingAsGrid"), grid);
}

bool Settings::lifeListShowsInfraspecific() const
{
    return m_settings.value(QStringLiteral("ui/lifeListShowsInfraspecific"), false).toBool();
}

void Settings::setLifeListShowsInfraspecific(bool show)
{
    m_settings.setValue(QStringLiteral("ui/lifeListShowsInfraspecific"), show);
}

bool Settings::treeShowsSeen() const
{
    return m_settings.value(QStringLiteral("ui/treeShowsSeen"), false).toBool();
}

void Settings::setTreeShowsSeen(bool show)
{
    m_settings.setValue(QStringLiteral("ui/treeShowsSeen"), show);
}

bool Settings::treeCoverageOpen() const
{
    return m_settings.value(QStringLiteral("ui/treeCoverageOpen"), false).toBool();
}

void Settings::setTreeCoverageOpen(bool open)
{
    m_settings.setValue(QStringLiteral("ui/treeCoverageOpen"), open);
}

QString Settings::treeViewMode() const
{
    return m_settings.value(QStringLiteral("ui/treeViewMode"), QStringLiteral("tree")).toString();
}

void Settings::setTreeViewMode(const QString &mode)
{
    m_settings.setValue(QStringLiteral("ui/treeViewMode"), mode);
}

QStringList Settings::lifeListHiddenColumns() const
{
    return m_settings
        .value(QStringLiteral("ui/lifeListHiddenColumns"), QStringList{QStringLiteral("camera"), QStringLiteral("focal")})
        .toStringList();
}

void Settings::setLifeListHiddenColumns(const QStringList &keys)
{
    m_settings.setValue(QStringLiteral("ui/lifeListHiddenColumns"), keys);
}

QStringList Settings::treeHiddenRanks() const
{
    QStringList ranks = m_settings.value(QStringLiteral("ui/treeHiddenRanks")).toStringList();
    ranks.removeAll(QString());
    ranks.removeDuplicates();
    ranks.sort();
    return ranks;
}

void Settings::setTreeHiddenRanks(const QStringList &ranks)
{
    QStringList sorted = ranks;
    sorted.removeAll(QString());
    sorted.removeDuplicates();
    sorted.sort();
    if (sorted.isEmpty())
        m_settings.remove(QStringLiteral("ui/treeHiddenRanks"));
    else
        m_settings.setValue(QStringLiteral("ui/treeHiddenRanks"), sorted);
}

bool Settings::lifeListThumbnails() const
{
    return m_settings.value(QStringLiteral("ui/lifeListThumbnails"), false).toBool();
}

void Settings::setLifeListThumbnails(bool show)
{
    m_settings.setValue(QStringLiteral("ui/lifeListThumbnails"), show);
}

bool Settings::treePanelShown(const QString &view) const
{
    const bool byDefault = view == QLatin1String("tree") || view == QLatin1String("library");
    return m_settings.value(QStringLiteral("ui/treePanel/") + view, byDefault).toBool();
}

void Settings::setTreePanelShown(const QString &view, bool shown)
{
    m_settings.setValue(QStringLiteral("ui/treePanel/") + view, shown);
}

int Settings::gridThumbSize(const QString &view) const
{
    return std::clamp(m_settings.value(QStringLiteral("ui/gridThumb/") + view, 192).toInt(), 96, 256);
}

void Settings::setGridThumbSize(const QString &view, int px)
{
    m_settings.setValue(QStringLiteral("ui/gridThumb/") + view, std::clamp(px, 96, 256));
}

namespace {
const QStringList kGridSorts{QStringLiteral("newest"), QStringLiteral("oldest"), QStringLiteral("scientific"),
                             QStringLiteral("common")};
} // namespace

int Settings::gridSort(const QString &view) const
{
    return std::max(0, int(kGridSorts.indexOf(m_settings.value(QStringLiteral("ui/gridSort/") + view).toString())));
}

void Settings::setGridSort(const QString &view, int sort)
{
    m_settings.setValue(QStringLiteral("ui/gridSort/") + view, kGridSorts.value(sort, kGridSorts.first()));
}

bool Settings::gridPanelShown() const
{
    return m_settings.value(QStringLiteral("ui/gridPanel"), true).toBool();
}

void Settings::setGridPanelShown(bool shown)
{
    m_settings.setValue(QStringLiteral("ui/gridPanel"), shown);
}

QByteArray Settings::helpGeometry() const
{
    return m_settings.value(QStringLiteral("ui/helpGeometry")).toByteArray();
}

void Settings::setHelpGeometry(const QByteArray &geometry)
{
    m_settings.setValue(QStringLiteral("ui/helpGeometry"), geometry);
}

QByteArray Settings::viewerGeometry() const
{
    return m_settings.value(QStringLiteral("ui/viewerGeometry")).toByteArray();
}

void Settings::setViewerGeometry(const QByteArray &geometry)
{
    m_settings.setValue(QStringLiteral("ui/viewerGeometry"), geometry);
}

bool Settings::viewerFullScreen() const
{
    return m_settings.value(QStringLiteral("ui/viewerFullScreen"), false).toBool();
}

void Settings::setViewerFullScreen(bool on)
{
    m_settings.setValue(QStringLiteral("ui/viewerFullScreen"), on);
}

bool Settings::viewerFilmstripShown() const
{
    return m_settings.value(QStringLiteral("ui/viewerFilmstrip"), true).toBool();
}

void Settings::setViewerFilmstripShown(bool shown)
{
    m_settings.setValue(QStringLiteral("ui/viewerFilmstrip"), shown);
}

QByteArray Settings::compareGeometry() const
{
    return m_settings.value(QStringLiteral("ui/compareGeometry")).toByteArray();
}

void Settings::setCompareGeometry(const QByteArray &geometry)
{
    m_settings.setValue(QStringLiteral("ui/compareGeometry"), geometry);
}

QByteArray Settings::inatMatchGeometry() const
{
    return m_settings.value(QStringLiteral("ui/inatMatchGeometry")).toByteArray();
}

void Settings::setInatMatchGeometry(const QByteArray &geometry)
{
    m_settings.setValue(QStringLiteral("ui/inatMatchGeometry"), geometry);
}

QString Settings::lastView() const
{
    static const QStringList known = {QStringLiteral("tree"), QStringLiteral("library"), QStringLiteral("review"),
                                      QStringLiteral("inat"), QStringLiteral("organise"),
                                      QStringLiteral("plan"), QStringLiteral("stats")};
    const QString view = m_settings.value(QStringLiteral("ui/lastView")).toString();
    return known.contains(view) ? view : QStringLiteral("library");
}

void Settings::setLastView(const QString &view)
{
    m_settings.setValue(QStringLiteral("ui/lastView"), view);
}

std::pair<qint64, QString> Settings::statsRegion() const
{
    return {m_settings.value(QStringLiteral("stats/regionId")).toLongLong(),
            m_settings.value(QStringLiteral("stats/regionName")).toString()};
}

void Settings::setStatsRegion(qint64 placeId, const QString &name)
{
    m_settings.setValue(QStringLiteral("stats/regionId"), placeId);
    m_settings.setValue(QStringLiteral("stats/regionName"), name);
}

bool Settings::showMapLocality() const
{
    return m_settings.value(QLatin1String(kShowMapLocality), true).toBool();
}

void Settings::setShowMapLocality(bool show)
{
    m_settings.setValue(QLatin1String(kShowMapLocality), show);
}

QString Settings::inatUsername() const
{
    return m_settings.value(QLatin1String(kInatUsername)).toString();
}

void Settings::setInatUsername(const QString &username)
{
    m_settings.setValue(QLatin1String(kInatUsername), username);
}

QString Settings::inatApiToken() const
{
    return secretValue(QLatin1String(kInatApiToken));
}

QDateTime Settings::sourceSyncedAt(const QString &source) const
{
    const QString key = QStringLiteral("sources/%1/syncedAt").arg(source);
    return m_settings.value(profileKey(key, key)).toDateTime();
}

void Settings::setSourceSyncedAt(const QString &source, const QDateTime &when)
{
    const QString key = QStringLiteral("sources/%1/syncedAt").arg(source);
    m_settings.setValue(profileKey(key, key), when);
}

void Settings::setInatApiToken(const QString &token)
{
    setSecretValue(QLatin1String(kInatApiToken), token);
}

QString Settings::ebirdApiKey() const
{
    return secretValue(QLatin1String(kEbirdApiKey));
}

void Settings::setEbirdApiKey(const QString &key)
{
    setSecretValue(QLatin1String(kEbirdApiKey), key);
}

QString Settings::exportDestFolder() const
{
    return m_settings.value(QLatin1String(kExportDestFolder)).toString();
}

void Settings::setExportDestFolder(const QString &path)
{
    m_settings.setValue(QLatin1String(kExportDestFolder), path);
}

QString Settings::exportCollectionFolder() const
{
    return m_settings.value(QLatin1String(kExportCollectionFolder)).toString();
}

void Settings::setExportCollectionFolder(const QString &path)
{
    m_settings.setValue(QLatin1String(kExportCollectionFolder), path);
}

bool Settings::exportIncludeRaw() const
{
    return m_settings.value(QLatin1String(kExportIncludeRaw), true).toBool();
}

void Settings::setExportIncludeRaw(bool include)
{
    m_settings.setValue(QLatin1String(kExportIncludeRaw), include);
}

bool Settings::exportThumbnailsOnly() const
{
    return m_settings.value(QLatin1String(kExportThumbnailsOnly), false).toBool();
}

void Settings::setExportThumbnailsOnly(bool thumbnailsOnly)
{
    m_settings.setValue(QLatin1String(kExportThumbnailsOnly), thumbnailsOnly);
}

bool Settings::exportRenameFiles() const
{
    return m_settings.value(QLatin1String(kExportRenameFiles), false).toBool();
}

void Settings::setExportRenameFiles(bool rename)
{
    m_settings.setValue(QLatin1String(kExportRenameFiles), rename);
}

collection::FileNamePattern Settings::exportFileNamePattern() const
{
    const QByteArray json = m_settings.value(QLatin1String(kExportFileNamePattern)).toByteArray();
    return collection::FileNamePattern::fromJson(QJsonDocument::fromJson(json).object());
}

void Settings::setExportFileNamePattern(const collection::FileNamePattern &pattern)
{
    m_settings.setValue(QLatin1String(kExportFileNamePattern),
                        QJsonDocument(pattern.toJson()).toJson(QJsonDocument::Compact));
}

collection::FileNamePattern Settings::libraryRenamePattern() const
{
    const QByteArray json = m_settings.value(QLatin1String(kLibraryRenamePattern)).toByteArray();
    return collection::FileNamePattern::fromJson(QJsonDocument::fromJson(json).object());
}

void Settings::setLibraryRenamePattern(const collection::FileNamePattern &pattern)
{
    m_settings.setValue(QLatin1String(kLibraryRenamePattern),
                        QJsonDocument(pattern.toJson()).toJson(QJsonDocument::Compact));
}

inat::DownloadChoices Settings::inatDownloadChoices() const
{
    const QByteArray json = m_settings.value(QStringLiteral("inat/downloadChoices")).toByteArray();
    return inat::DownloadChoices::fromJson(QJsonDocument::fromJson(json).object());
}

void Settings::setInatDownloadChoices(const inat::DownloadChoices &choices)
{
    m_settings.setValue(QStringLiteral("inat/downloadChoices"),
                        QJsonDocument(choices.toJson()).toJson(QJsonDocument::Compact));
}

QString Settings::exportAuthorName() const
{
    return m_settings.value(QLatin1String(kExportAuthorName)).toString();
}

void Settings::setExportAuthorName(const QString &name)
{
    m_settings.setValue(QLatin1String(kExportAuthorName), name);
}

collection::ContactSheetOptions Settings::contactSheetOptions() const
{
    const QByteArray json = m_settings.value(QLatin1String(kContactSheetOptions)).toByteArray();
    return collection::ContactSheetOptions::fromJson(QJsonDocument::fromJson(json).object());
}

void Settings::setContactSheetOptions(const collection::ContactSheetOptions &options)
{
    m_settings.setValue(QLatin1String(kContactSheetOptions),
                        QJsonDocument(options.toJson()).toJson(QJsonDocument::Compact));
}

bool Settings::advancedFeatures() const
{
    return m_settings.value(QStringLiteral("features/advanced"), true).toBool();
}

void Settings::setAdvancedFeatures(bool on)
{
    m_settings.setValue(QStringLiteral("features/advanced"), on);
}

bool Settings::hasAdvancedFeaturesChoice() const
{
    return m_settings.contains(QStringLiteral("features/advanced"));
}

bool Settings::photoOfDayAtStartup() const
{
    return m_settings.value(QStringLiteral("photoOfDay/atStartup"), true).toBool();
}

void Settings::setPhotoOfDayAtStartup(bool on)
{
    m_settings.setValue(QStringLiteral("photoOfDay/atStartup"), on);
}

QString Settings::photoOfDayKey(const char *name) const
{
    const QString key = QStringLiteral("photoOfDay/") + QLatin1String(name);
    return profileKey(key, key);
}

QDate Settings::photoOfDayDate() const
{
    return QDate::fromString(m_settings.value(photoOfDayKey("date")).toString(), Qt::ISODate);
}

int Settings::photoOfDayCaptureId() const
{
    return m_settings.value(photoOfDayKey("captureId"), 0).toInt();
}

QList<int> Settings::photoOfDayShown() const
{
    QList<int> ids;
    const QString value = m_settings.value(photoOfDayKey("shown")).toString();
    for (const QString &id : value.split(QLatin1Char(','), Qt::SkipEmptyParts))
        ids << id.toInt();
    return ids;
}

void Settings::setPhotoOfDay(const QDate &day, int captureId, const QList<int> &shown)
{
    QStringList ids;
    for (int id : shown)
        ids << QString::number(id);
    m_settings.setValue(photoOfDayKey("date"), day.toString(Qt::ISODate));
    m_settings.setValue(photoOfDayKey("captureId"), captureId);
    m_settings.setValue(photoOfDayKey("shown"), ids.join(QLatin1Char(',')));
}

bool Settings::guideShowAtStartup() const
{
    return m_settings.value(QStringLiteral("guide/showAtStartup"), true).toBool();
}

void Settings::setGuideShowAtStartup(bool on)
{
    m_settings.setValue(QStringLiteral("guide/showAtStartup"), on);
}

bool Settings::guideExploredCoverage() const
{
    return m_settings.value(QStringLiteral("guide/exploredCoverage"), false).toBool();
}

void Settings::setGuideExploredCoverage(bool on)
{
    m_settings.setValue(QStringLiteral("guide/exploredCoverage"), on);
}

bool Settings::guideOrganised() const
{
    return m_settings.value(QStringLiteral("guide/organised"), false).toBool();
}

void Settings::setGuideOrganised(bool on)
{
    m_settings.setValue(QStringLiteral("guide/organised"), on);
}

QString Settings::organiseFolder() const
{
    return m_settings.value(QStringLiteral("organise/folder")).toString();
}

void Settings::setOrganiseFolder(const QString &path)
{
    m_settings.setValue(QStringLiteral("organise/folder"), path);
}

QStringList Settings::organiseRecentFolders() const
{
    const QString key = QStringLiteral("organise/recentFolders");
    const QStringList stored = m_settings.contains(key) ? m_settings.value(key).toStringList()
                                                        : QStringList{organiseFolder()};
    QStringList out;
    for (const QString &path : stored) {
        if (!path.isEmpty() && QFileInfo(path).isDir() && !out.contains(path))
            out << path;
        if (out.size() == kRecentOrganiseFolders)
            break;
    }
    return out;
}

void Settings::addOrganiseRecentFolder(const QString &path)
{
    const QString key = QStringLiteral("organise/recentFolders");
    const QString clean = QDir::cleanPath(path);
    QStringList list = m_settings.value(key).toStringList();
    list.removeAll(clean);
    list.prepend(clean);
    // Kept a little past the cap, so a folder unplugged for a while comes back.
    m_settings.setValue(key, list.mid(0, 2 * kRecentOrganiseFolders));
}

bool Settings::organiseShowPlaces() const
{
    return m_settings.value(QStringLiteral("organise/showPlaces"), false).toBool();
}

void Settings::setOrganiseShowPlaces(bool on)
{
    m_settings.setValue(QStringLiteral("organise/showPlaces"), on);
}

int Settings::inatMatchWindow() const
{
    return m_settings.value(QStringLiteral("inat/matchWindow"), 0).toInt();
}

void Settings::setInatMatchWindow(int window)
{
    m_settings.setValue(QStringLiteral("inat/matchWindow"), window);
}

QPointF Settings::geotagLastLocation() const
{
    if (!m_settings.contains(QStringLiteral("geotag/lastLat")))
        return {};
    return QPointF(m_settings.value(QStringLiteral("geotag/lastLon")).toDouble(),
                   m_settings.value(QStringLiteral("geotag/lastLat")).toDouble());
}

QStringList Settings::lifeListTrips() const
{
    return m_settings.value(QStringLiteral("ui/lifeListTrips")).toStringList();
}

void Settings::setLifeListTrips(const QStringList &trips)
{
    m_settings.setValue(QStringLiteral("ui/lifeListTrips"), trips);
}

QString Settings::catalogueBackupFolder() const
{
    return m_settings.value(QStringLiteral("catalogue/backupFolder")).toString();
}

void Settings::setCatalogueBackupFolder(const QString &folder)
{
    m_settings.setValue(QStringLiteral("catalogue/backupFolder"), folder);
}

QStringList Settings::savedPlaces() const
{
    return m_settings.value(QStringLiteral("places/saved")).toStringList();
}

void Settings::setSavedPlaces(const QStringList &places)
{
    m_settings.setValue(QStringLiteral("places/saved"), places);
}

QStringList Settings::inatKeptIdentifications() const
{
    return m_settings.value(QStringLiteral("inat/keptIdentifications")).toStringList();
}

void Settings::setInatKeptIdentifications(const QStringList &kept)
{
    m_settings.setValue(QStringLiteral("inat/keptIdentifications"), kept);
}

QString Settings::cardImportFolder() const
{
    return m_settings.value(QStringLiteral("organise/cardImportFolder")).toString();
}

void Settings::setCardImportFolder(const QString &path)
{
    m_settings.setValue(QStringLiteral("organise/cardImportFolder"), path);
}

QString Settings::gpxTracksFolder() const
{
    return m_settings.value(QStringLiteral("organise/gpxTracksFolder")).toString();
}

void Settings::setGpxTracksFolder(const QString &path)
{
    m_settings.setValue(QStringLiteral("organise/gpxTracksFolder"), path);
}

int Settings::tileCacheLimitMb() const
{
    return std::max(0, m_settings.value(QStringLiteral("storage/tileCacheLimitMb"), 500).toInt());
}

void Settings::setTileCacheLimitMb(int megabytes)
{
    m_settings.setValue(QStringLiteral("storage/tileCacheLimitMb"), std::max(0, megabytes));
}

int Settings::geotagLastZoom() const
{
    return m_settings.value(QStringLiteral("geotag/lastZoom"), 13).toInt();
}

void Settings::setGeotagLastView(double latitude, double longitude, int zoom)
{
    m_settings.setValue(QStringLiteral("geotag/lastLat"), latitude);
    m_settings.setValue(QStringLiteral("geotag/lastLon"), longitude);
    m_settings.setValue(QStringLiteral("geotag/lastZoom"), zoom);
}

bool Settings::geotagWriteIntoRaw() const
{
    return m_settings.value(QStringLiteral("geotag/writeIntoRaw"), false).toBool();
}

void Settings::setGeotagWriteIntoRaw(bool on)
{
    m_settings.setValue(QStringLiteral("geotag/writeIntoRaw"), on);
}

bool Settings::geotagRawSidecar() const
{
    return m_settings.value(QStringLiteral("geotag/rawSidecar"), true).toBool();
}

void Settings::setGeotagRawSidecar(bool on)
{
    m_settings.setValue(QStringLiteral("geotag/rawSidecar"), on);
}

bool Settings::mapSatellite() const
{
    return m_settings.value(QStringLiteral("map/satellite"), false).toBool();
}

void Settings::setMapSatellite(bool on)
{
    m_settings.setValue(QStringLiteral("map/satellite"), on);
}

bool Settings::inatIdentifyTreesOnly() const
{
    return m_settings.value(QStringLiteral("inat/identifyTreesOnly"), false).toBool();
}

void Settings::setInatIdentifyTreesOnly(bool on)
{
    m_settings.setValue(QStringLiteral("inat/identifyTreesOnly"), on);
}

bool Settings::inatIdentifyCommonName() const
{
    return m_settings.value(QStringLiteral("inat/identifyCommonName"), true).toBool();
}

void Settings::setInatIdentifyCommonName(bool on)
{
    m_settings.setValue(QStringLiteral("inat/identifyCommonName"), on);
}

int Settings::inatUploadGapMinutes() const
{
    return std::clamp(m_settings.value(QStringLiteral("inat/uploadGapMinutes"), 30).toInt(), 1, 24 * 60);
}

void Settings::setInatUploadGapMinutes(int minutes)
{
    m_settings.setValue(QStringLiteral("inat/uploadGapMinutes"), minutes);
}

bool Settings::inatUploadSplitByDistance() const
{
    return m_settings.value(QStringLiteral("inat/uploadSplitByDistance"), false).toBool();
}

void Settings::setInatUploadSplitByDistance(bool on)
{
    m_settings.setValue(QStringLiteral("inat/uploadSplitByDistance"), on);
}

int Settings::inatUploadDistanceMetres() const
{
    return std::clamp(m_settings.value(QStringLiteral("inat/uploadDistanceMetres"), 500).toInt(), 50, 50000);
}

void Settings::setInatUploadDistanceMetres(int metres)
{
    m_settings.setValue(QStringLiteral("inat/uploadDistanceMetres"), metres);
}

int Settings::inatUploadThumbPx() const
{
    return std::clamp(m_settings.value(QStringLiteral("inat/uploadThumbPx"), 128).toInt(), 64, 256);
}

void Settings::setInatUploadThumbPx(int px)
{
    m_settings.setValue(QStringLiteral("inat/uploadThumbPx"), px);
}

QString Settings::inatUploadGeoprivacy() const
{
    const QString value = m_settings.value(QStringLiteral("inat/uploadGeoprivacy")).toString();
    if (value == QLatin1String("obscured") || value == QLatin1String("private"))
        return value;
    return QStringLiteral("open");
}

void Settings::setInatUploadGeoprivacy(const QString &geoprivacy)
{
    m_settings.setValue(QStringLiteral("inat/uploadGeoprivacy"), geoprivacy);
}

bool Settings::inatRenameWithCommonName() const
{
    return m_settings.value(QStringLiteral("inat/renameWithCommonName"), true).toBool();
}

void Settings::setInatRenameWithCommonName(bool on)
{
    m_settings.setValue(QStringLiteral("inat/renameWithCommonName"), on);
}

bool Settings::organiseRenameInPlace() const
{
    return m_settings.value(QStringLiteral("organise/renameInPlace"), false).toBool();
}

void Settings::setOrganiseRenameInPlace(bool on)
{
    m_settings.setValue(QStringLiteral("organise/renameInPlace"), on);
}

bool Settings::organiseRenameRejects(bool inPlace) const
{
    return m_settings
        .value(inPlace ? QStringLiteral("organise/renameRejects/inPlace") : QStringLiteral("organise/renameRejects/moving"),
               inPlace)
        .toBool();
}

void Settings::setOrganiseRenameRejects(bool inPlace, bool on)
{
    m_settings.setValue(
        inPlace ? QStringLiteral("organise/renameRejects/inPlace") : QStringLiteral("organise/renameRejects/moving"), on);
}

bool Settings::organiseRenameOnOrganise() const
{
    return m_settings.value(QStringLiteral("organise/renameOnOrganise"), false).toBool();
}

void Settings::setOrganiseRenameOnOrganise(bool on)
{
    m_settings.setValue(QStringLiteral("organise/renameOnOrganise"), on);
}

QString Settings::contactSheetFolder() const
{
    return m_settings.value(QLatin1String(kContactSheetFolder)).toString();
}

void Settings::setContactSheetFolder(const QString &path)
{
    m_settings.setValue(QLatin1String(kContactSheetFolder), path);
}

} // namespace pl
