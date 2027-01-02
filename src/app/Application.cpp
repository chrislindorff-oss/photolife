#include "app/Application.h"

#include "app/AppHome.h"

#include "settings/SecretStore.h"
#include "db/CatalogueBackup.h"

#include <QFileDialog>
#include <QMessageBox>
#include <QPushButton>
#include "app/StorageStats.h"
#include <QtConcurrent>

#include "app/Logging.h"
#include "collection/ExportService.h"
#include "db/CatalogueDescriptor.h"
#include "db/Database.h"
#include "pl/Version.h"
#include "inat/InatPhotoDownloader.h"
#include "inat/PhotoIdentifier.h"
#include "lightroom/LightroomImporter.h"
#include "net/EbirdClient.h"
#include "net/GeocodeClient.h"
#include "net/HttpCache.h"
#include "net/HttpClient.h"
#include "net/INatClient.h"
#include "net/PhotoCache.h"
#include "net/TileCache.h"
#include "match/MatchService.h"
#include "net/QtNetworkTransport.h"
#include "net/UpdateChecker.h"
#include "raw/RawPreview.h"
#include "scan/LibraryWatcher.h"
#include "scan/ScanService.h"
#include "settings/Settings.h"
#include "sync/SyncService.h"
#include "libsync/PhotoSyncService.h"
#include "taxonomy/TaxonomyStore.h"
#include "thumb/ThumbnailCache.h"
#include "ui/MainWindow.h"
#include "ui/MapTiles.h"

#include <QCoreApplication>
#include <QDir>
#include <QLoggingCategory>
#include <QFileInfo>
#include <QStandardPaths>
#include <QSysInfo>

namespace pl {

Application::Application() = default;

bool Application::backupBeforeUpgrade(const QString &connectionName, int fromVersion, int toVersion)
{
    const QString fallback =
        QDir(QFileInfo(m_settings->databasePath()).absolutePath()).filePath(QStringLiteral("backups"));
    QString folder = m_settings->catalogueBackupFolder();
    if (folder.isEmpty() && m_interactive) {
        // The first time: where to keep them. Cancel: beside the catalogue,
        // and asked again next time.
        QMessageBox::information(nullptr, QObject::tr("Back Up the Catalogue"),
                                 QObject::tr("This version of PhotoLife upgrades your catalogue, after which older "
                                             "versions can't open it. A backup of it is made first.\n\nChoose a "
                                             "folder for catalogue backups (another drive is safest). The last 10 "
                                             "are kept."));
        folder = QFileDialog::getExistingDirectory(nullptr, QObject::tr("Folder for Catalogue Backups"), fallback);
        if (!folder.isEmpty())
            m_settings->setCatalogueBackupFolder(folder);
    }
    if (folder.isEmpty())
        folder = fallback;
    for (;;) {
        const CatalogueBackupResult r = backupCatalogue(connectionName, folder, fromVersion, toVersion);
        if (r.ok) {
            qInfo() << "Catalogue backed up before upgrading from v" << fromVersion << "to v" << toVersion << ":"
                    << r.path << (r.removed.isEmpty() ? QString() : QStringLiteral("(%1 older removed)").arg(r.removed.size()));
            return true;
        }
        qWarning() << "Catalogue backup to" << folder << "failed:" << r.error;
        if (!m_interactive)
            return false;
        // Stop and say so: not upgraded, so the older PhotoLife still opens it.
        QMessageBox box(QMessageBox::Warning, QObject::tr("Back Up the Catalogue"),
                        QObject::tr("The catalogue couldn't be backed up to \u201c%1\u201d (%2), so it hasn't been "
                                    "upgraded. Choose another folder, or quit: the previous version of PhotoLife can "
                                    "still open it.")
                            .arg(QDir::toNativeSeparators(folder), r.error),
                        QMessageBox::NoButton);
        QPushButton *other = box.addButton(QObject::tr("Choose Another Folder…"), QMessageBox::AcceptRole);
        box.addButton(QObject::tr("Quit"), QMessageBox::RejectRole);
        box.exec();
        if (box.clickedButton() != other)
            return false;
        const QString chosen =
            QFileDialog::getExistingDirectory(nullptr, QObject::tr("Folder for Catalogue Backups"), folder);
        if (!chosen.isEmpty()) {
            folder = chosen;
            m_settings->setCatalogueBackupFolder(folder);
        }
    }
}

Application::~Application()
{
    Settings::setSecretStore(nullptr);
}

bool Application::initialize(const Database::ProgressCallback &onProgress,
                              std::optional<CatalogueDescriptor> descriptorOverride)
{
    QCoreApplication::setApplicationName(QString::fromLatin1(kAppName));
    QCoreApplication::setApplicationVersion(QString::fromLatin1(kAppVersion));
    QCoreApplication::setOrganizationName(QString::fromLatin1(kOrgName));
    QCoreApplication::setOrganizationDomain(QString::fromLatin1(kOrgDomain));

    AppHome::apply();   // PHOTOLIFE_HOME: everything under one folder (tests)
    const QString dataDir = AppHome::dataDir();
    QDir().mkpath(dataDir);

    logging::install(QDir(dataDir).filePath(QStringLiteral("logs")));
    qInfo("%s %s starting", kAppName, kAppVersion);
    qInfo() << "Data directory:" << dataDir;

    // Passwords and tokens in the system keychain (not for test runs, which
    // set PHOTOLIFE_NO_KEYCHAIN: they mustn't touch the real one).
    if (!qEnvironmentVariableIsSet("PHOTOLIFE_NO_KEYCHAIN"))
        m_secrets = makeSystemSecretStore();
    Settings::setSecretStore(m_secrets.get());
    m_settings = std::make_unique<Settings>();
    if (m_secrets) {
        if (const int moved = m_settings->moveSecretsToKeychain(&m_secretsBackup); moved > 0) {
            m_secretsMoved = moved;
            qInfo() << "Moved" << moved << "password(s) and token(s) into the system keychain; the settings file "
                                           "as it was is kept as" << m_secretsBackup;
        }
    }
    if (m_settings->migrateProfiles())
        qInfo() << "Settings moved to catalogue profiles; active:" << m_settings->activeProfile().name;
    // A server's working copy lives in its own folder (data/servers/<id>/).
    QDir().mkpath(QFileInfo(m_settings->databasePath()).absolutePath());
    qInfo() << "Catalogue:" << m_settings->activeProfile().name;

    m_syncService = std::make_unique<sync::SyncService>();
    m_photoSync = std::make_unique<libsync::PhotoSyncService>();
    configureSync();
    // A catalogue staged last session -- downloaded from the shared server,
    // a discard, or a restored backup -- replaces this one now, before
    // anything opens it. The one it replaces is kept as a backup.
    if (sync::SyncService::applyPendingPull(m_settings->databasePath()))
        qInfo() << "Switched to the catalogue staged last session (previous one kept as a backup)";

    m_database = std::make_unique<Database>();
    const CatalogueDescriptor descriptor =
        descriptorOverride ? *descriptorOverride : m_settings->catalogueDescriptor();
    // The Local catalogue is backed up before an upgrade changes it (a
    // server's working copy can be fetched again).
    if (descriptor.backend == CatalogueDescriptor::Backend::Sqlite && !m_settings->activeProfile().server)
        m_database->setBeforeUpgrade([this](const QString &connection, int from, int to) {
            return backupBeforeUpgrade(connection, from, to);
        });
    if (!m_database->open(descriptor, onProgress)) {
        qCritical() << "Could not open catalogue database:" << m_database->error();
        return false;
    }
    qInfo() << "Catalogue open:"
            << (descriptor.backend == CatalogueDescriptor::Backend::Postgres
                    ? QStringLiteral("postgres://%1@%2:%3/%4")
                          .arg(descriptor.pgUser, descriptor.pgHost)
                          .arg(descriptor.pgPort)
                          .arg(descriptor.pgDbName)
                    : descriptor.sqlitePath)
            << "(schema v" << m_database->schemaVersion() << ")";

    const QString thumbDir = QDir(dataDir).filePath(QStringLiteral("thumbnails"));
    m_thumbnails = std::make_unique<thumb::ThumbnailCache>(thumbDir);
    raw::installRawLoader(*m_thumbnails);
    qInfo() << "RAW previews:" << (raw::isAvailable() ? "enabled (LibRaw)" : "unavailable");

    m_scanService = std::make_unique<scan::ScanService>(descriptor);

    m_libraryWatcher = std::make_unique<scan::LibraryWatcher>(*m_database);
    m_libraryWatcher->setRoots(m_settings->watchedRoots());

    m_matchService = std::make_unique<match::MatchService>(descriptor);

    m_exportService = std::make_unique<collection::ExportService>(descriptor);

    m_lightroomImporter = std::make_unique<lightroom::LightroomImporter>(descriptor);

    m_taxonomyStore = std::make_unique<taxonomy::TaxonomyStore>(m_database->connectionName());
    // Kept out of the catalogue: it's disposable, and inside the catalogue it
    // grew to gigabytes of API responses that were never revalidated.
    m_httpCache = std::make_unique<net::HttpCache>();
    m_httpCache->open(
        QDir(AppHome::cacheDir()).filePath(QStringLiteral("http-cache.db")));
    m_http = std::make_unique<net::HttpClient>(std::make_unique<net::QtNetworkTransport>(),
                                               m_httpCache.get());
    const QByteArray userAgent = QStringLiteral("%1/%2 (+%3)")
                                     .arg(QString::fromLatin1(kAppName),
                                          QString::fromLatin1(kAppVersion),
                                          QString::fromLatin1(kOrgDomain))
                                     .toUtf8();
    m_http->setUserAgent(userAgent);
    m_inat = std::make_unique<net::INatClient>(*m_http);
    m_inatBackground = std::make_unique<net::INatClient>(*m_http);
    m_inatBackground->setPriority(net::HttpClient::Priority::Background);

    // A second, independently-throttled HttpClient for Nominatim: its usage
    // policy (max 1 request/second) is stricter than -- and unrelated to --
    // iNaturalist's, so it gets its own queue rather than sharing m_http's.
    // No conditional-GET cache needed here: geocode_cache already dedupes by
    // rounded coordinate before a request is ever made.
    m_geocodeHttp =
        std::make_unique<net::HttpClient>(std::make_unique<net::QtNetworkTransport>(), nullptr);
    m_geocodeHttp->setUserAgent(userAgent);
    m_geocodeHttp->setMinRequestIntervalMs(1000);
    m_geocoder = std::make_unique<net::GeocodeClient>(*m_geocodeHttp);

    m_ebirdHttp = std::make_unique<net::HttpClient>(std::make_unique<net::QtNetworkTransport>(), nullptr);
    m_ebirdHttp->setUserAgent(userAgent);
    m_ebird = std::make_unique<net::EbirdClient>(*m_ebirdHttp);

    m_photoCache = std::make_unique<net::PhotoCache>(
        QDir(dataDir).filePath(QStringLiteral("reference-photos")), userAgent);

    m_tileCache = std::make_unique<net::TileCache>(
        QDir(dataDir).filePath(QStringLiteral("tiles")), userAgent);
    m_satelliteTileCache = std::make_unique<net::TileCache>(
        QDir(dataDir).filePath(QStringLiteral("tiles-satellite")), userAgent);
    m_satelliteTileCache->setUrlTemplate(QString::fromLatin1(kSatelliteTileUrl));
    // Map tiles pile up for good otherwise: each set is brought back under
    // its limit at start-up, oldest first, off the GUI thread.
    if (const int limitMb = m_settings->tileCacheLimitMb(); limitMb > 0) {
        const QStringList tileDirs{m_tileCache->cacheDir(), m_satelliteTileCache->cacheDir()};
        (void)QtConcurrent::run([tileDirs, limitMb] {
            for (const QString &dir : tileDirs) {
                const app::Removed r = app::pruneToSize(dir, qint64(limitMb) * 1024 * 1024);
                if (r.files > 0)
                    qInfo().noquote() << "Map tiles: removed" << r.files << "old tiles from" << dir;
            }
        });
    }

    m_inatPhotoDownloader = std::make_unique<inat::InatPhotoDownloader>(userAgent);

    m_updateChecker = std::make_unique<net::UpdateChecker>(*m_http);
    m_updateChecker->setRepo(QString::fromLatin1(kReleasesRepo));
    m_updateChecker->setCurrentVersion(QString::fromLatin1(kAppVersionFull));

    return true;
}

void Application::showMainWindow()
{
    if (!m_mainWindow)
        m_mainWindow = std::make_unique<MainWindow>(*this);
    m_mainWindow->show();
}

Database &Application::database()
{
    return *m_database;
}

Settings &Application::settings()
{
    return *m_settings;
}

scan::ScanService &Application::scanService()
{
    return *m_scanService;
}

scan::LibraryWatcher &Application::libraryWatcher()
{
    return *m_libraryWatcher;
}

match::MatchService &Application::matchService()
{
    return *m_matchService;
}

collection::ExportService &Application::exportService()
{
    return *m_exportService;
}

lightroom::LightroomImporter &Application::lightroomImporter()
{
    return *m_lightroomImporter;
}

thumb::ThumbnailCache &Application::thumbnails()
{
    return *m_thumbnails;
}

taxonomy::TaxonomyStore &Application::taxonomyStore()
{
    return *m_taxonomyStore;
}

net::INatClient &Application::inat()
{
    return *m_inat;
}

net::INatClient &Application::inatBackground()
{
    return *m_inatBackground;
}

net::HttpClient &Application::http()
{
    return *m_http;
}

net::GeocodeClient &Application::geocoder()
{
    return *m_geocoder;
}

net::HttpClient &Application::geocodeHttp()
{
    return *m_geocodeHttp;
}

net::EbirdClient &Application::ebird()
{
    if (!m_ebirdKeyRead) {
        m_ebirdKeyRead = true;
        m_ebird->setApiKey(m_settings->ebirdApiKey());
    }
    return *m_ebird;
}

net::HttpClient &Application::ebirdHttp()
{
    return *m_ebirdHttp;
}

void Application::setEbirdApiKey(const QString &key)
{
    m_settings->setEbirdApiKey(key.trimmed());
    m_ebirdKeyRead = true;
    m_ebird->setApiKey(key);
    emit ebirdApiKeyChanged();
}

net::PhotoCache &Application::photoCache()
{
    return *m_photoCache;
}

inat::PhotoIdentifier &Application::photoIdentifier()
{
    if (!m_photoIdentifier)
        m_photoIdentifier = std::make_unique<inat::PhotoIdentifier>(*m_inat, m_database->connectionName());
    return *m_photoIdentifier;
}

void Application::setInatApiToken(const QString &token)
{
    if (token == m_settings->inatApiToken() && token == m_inat->accessToken())
        return;
    m_settings->setInatApiToken(token);
    m_inat->setAccessToken(token);
    emit inatApiTokenChanged(token);
}

net::TileCache &Application::tileCache()
{
    return *m_tileCache;
}

net::TileCache &Application::satelliteTileCache()
{
    return *m_satelliteTileCache;
}

net::UpdateChecker &Application::updateChecker()
{
    return *m_updateChecker;
}

inat::InatPhotoDownloader &Application::inatPhotoDownloader()
{
    return *m_inatPhotoDownloader;
}

sync::SyncService &Application::syncService()
{
    return *m_syncService;
}

bool Application::catalogueEditable() const
{
    return !m_settings->syncEnabled() || m_settings->syncEditing();
}

void Application::configureSync()
{
    sync::SyncService::Config config;
    config.databasePath = m_settings->databasePath();
    config.server = m_settings->syncServerDescriptor();
    config.identity = {m_settings->syncUserName(), QSysInfo::machineHostName()};
    config.libraryRoot = m_settings->libraryRoot();
    m_syncService->setConfig(config);

    const Settings::CatalogueProfile profile = m_settings->activeProfile();
    libsync::PhotoSyncService::Config photos;
    if (profile.syncsPhotos()) {
        photos.store = profile.photoStore;
        photos.s3 = profile.s3;
        photos.drive = profile.drive;
        photos.libraryRoot = profile.libraryRoot;
        photos.statePath = libsync::PhotoSyncService::statePathFor(m_settings->databasePath());
        photos.who = m_settings->syncUserName();
        photos.databasePath = m_settings->databasePath();
        // The thumbnail cache's folder (configureSync() first runs before the
        // cache itself is made).
        photos.thumbnailDir =
            QDir(AppHome::dataDir()).filePath(QStringLiteral("thumbnails"));
        photos.allTrees = profile.photosAllTrees;
        photos.trees = profile.photoTrees;
        photos.whenDeletedHere = profile.photosWhenDeletedHere;
    }
    m_photoSync->setConfig(photos);
}

libsync::PhotoSyncService &Application::photoSync()
{
    return *m_photoSync;
}

} // namespace pl
