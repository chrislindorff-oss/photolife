# Core library — everything except the entry point, so tests can link it.
qt_add_library(photolife_core STATIC
    app/Application.h        app/Application.cpp
    app/NoticeCenter.h       app/NoticeCenter.cpp
    app/AppHome.h            app/AppHome.cpp
    app/DesktopIntegration.h app/DesktopIntegration.cpp
    app/Logging.h           app/Logging.cpp
    app/StorageStats.h      app/StorageStats.cpp
    catalogue/BestShotStore.h catalogue/BestShotStore.cpp
    catalogue/RejectStore.h catalogue/RejectStore.cpp
    catalogue/SeenStore.h catalogue/SeenStore.cpp
    catalogue/DuplicateFinder.h catalogue/DuplicateFinder.cpp
    catalogue/CameraInfoStore.h catalogue/CameraInfoStore.cpp
    catalogue/PhotoOfTheDay.h catalogue/PhotoOfTheDay.cpp
    catalogue/UntreedMatchStore.h catalogue/UntreedMatchStore.cpp
    checklist/ChecklistImporter.h checklist/ChecklistImporter.cpp
    checklist/ChecklistParser.h checklist/ChecklistParser.cpp
    collection/CollectionManifest.h collection/CollectionManifest.cpp
    collection/ContactSheetWriter.h collection/ContactSheetWriter.cpp
    collection/ExportEngine.h collection/ExportEngine.cpp
    collection/FileNamePattern.h collection/FileNamePattern.cpp
    collection/ExportService.h collection/ExportService.cpp
    collection/ThumbnailWriter.h collection/ThumbnailWriter.cpp
    coverage/CoverageCalculator.h coverage/CoverageCalculator.cpp
    coverage/LibraryStats.h coverage/LibraryStats.cpp
    coverage/LifeList.h coverage/LifeList.cpp
    coverage/SpeciesIndex.h coverage/SpeciesIndex.cpp
    coverage/Photographed.h coverage/Photographed.cpp
    coverage/PhotoFilter.h coverage/PhotoFilter.cpp
    coverage/PhotoStats.h coverage/PhotoStats.cpp
    coverage/SeenTally.h coverage/SeenTally.cpp
    db/Database.h           db/Database.cpp
    db/CatalogueBackup.h    db/CatalogueBackup.cpp
    db/PostgresConnectionMonitor.h db/PostgresConnectionMonitor.cpp
    geo/Distance.h
    geo/GeoBox.h            geo/GeoBox.cpp
    geo/SavedPlaces.h       geo/SavedPlaces.cpp
    plan/TripPlan.h         plan/TripPlan.cpp
    plan/TargetExport.h     plan/TargetExport.cpp
    plan/HotspotFinder.h    plan/HotspotFinder.cpp
    plan/EbirdNames.h       plan/EbirdNames.cpp
    plan/EbirdSightings.h   plan/EbirdSightings.cpp
    plan/PlaceOutlines.h    plan/PlaceOutlines.cpp
    geo/LatLon.h            geo/LatLon.cpp
    geo/GeoShape.h          geo/GeoShape.cpp
    geo/LocalityFetcher.h   geo/LocalityFetcher.cpp
    geo/LocalityStore.h     geo/LocalityStore.cpp
    geo/GeotagWriter.h      geo/GeotagWriter.cpp
    geo/GpxTrack.h          geo/GpxTrack.cpp
    geo/PinClusterer.h      geo/PinClusterer.cpp
    geo/WebMercator.h       geo/WebMercator.cpp
    inat/IdentificationCheck.h inat/IdentificationCheck.cpp
    inat/ExifWriter.h        inat/ExifWriter.cpp
    inat/InatDownloadModel.h inat/InatDownloadModel.cpp
    inat/DownloadPlan.h    inat/DownloadPlan.cpp
    inat/InatImportService.h inat/InatImportService.cpp
    inat/InatObservationFetcher.h inat/InatObservationFetcher.cpp
    inat/LibraryPresence.h inat/LibraryPresence.cpp
    inat/PhotoIdentifier.h  inat/PhotoIdentifier.cpp
    inat/RunSuggester.h     inat/RunSuggester.cpp
    inat/InatPresence.h     inat/InatPresence.cpp
    inat/InatStats.h        inat/InatStats.cpp
    inat/RegionCounter.h    inat/RegionCounter.cpp
    inat/PresenceCheck.h    inat/PresenceCheck.cpp
    inat/DuplicateFinder.h  inat/DuplicateFinder.cpp
    inat/ObservationMatcher.h  inat/ObservationMatcher.cpp
    inat/InatDuplicateCheck.h  inat/InatDuplicateCheck.cpp
    inat/ObservationGrouper.h  inat/ObservationGrouper.cpp
    inat/ObservationUploader.h  inat/ObservationUploader.cpp
    inat/InatPhotoDownloader.h inat/InatPhotoDownloader.cpp
    inat/InatSpeciesListFetcher.h inat/InatSpeciesListFetcher.cpp
    inat/InatToken.h        inat/InatToken.cpp
    inat/SpeciesComparison.h inat/SpeciesComparison.cpp
    libsync/BlockingHttp.h  libsync/BlockingHttp.cpp
    libsync/DriveConfig.h
    libsync/GoogleAuth.h    libsync/GoogleAuth.cpp
    libsync/GoogleDriveStore.h libsync/GoogleDriveStore.cpp
    libsync/LibraryState.h  libsync/LibraryState.cpp
    libsync/LibraryStore.h
    libsync/LibrarySync.h   libsync/LibrarySync.cpp
    libsync/PhotoSelection.h libsync/PhotoSelection.cpp
    libsync/PhotoSyncService.h libsync/PhotoSyncService.cpp
    libsync/ThumbnailSync.h libsync/ThumbnailSync.cpp
    libsync/S3Config.h
    libsync/S3Store.h       libsync/S3Store.cpp
    libsync/SigV4.h         libsync/SigV4.cpp
    lightroom/LightroomCatalogReader.h lightroom/LightroomCatalogReader.cpp
    lightroom/LightroomImportEngine.h lightroom/LightroomImportEngine.cpp
    lightroom/LightroomImporter.h lightroom/LightroomImporter.cpp
    match/CandidateFinder.h match/CandidateFinder.cpp
    organise/CardImporter.h organise/CardImporter.cpp
    organise/Sharpness.h    organise/Sharpness.cpp
    organise/OrganiseMover.h organise/OrganiseMover.cpp
    organise/OrganiseSession.h organise/OrganiseSession.cpp
    organise/OrganiseStages.h organise/OrganiseStages.cpp
    match/MatchEngine.h     match/MatchEngine.cpp
    match/MatchReviewer.h   match/MatchReviewer.cpp
    match/MatchService.h    match/MatchService.cpp
    match/NameIndex.h       match/NameIndex.cpp
    match/NameParser.h      match/NameParser.cpp
    match/PathClassifier.h  match/PathClassifier.cpp
    match/TaxonResolver.h   match/TaxonResolver.cpp
    match/TextSimilarity.h  match/TextSimilarity.cpp
    model/CaptureListModel.h model/CaptureListModel.cpp
    model/LifeListModel.h model/LifeListModel.cpp
    model/ReferencePhotoModel.h model/ReferencePhotoModel.cpp
    model/ReviewQueueFilterProxy.h model/ReviewQueueFilterProxy.cpp
    model/ReviewQueueGroupModel.h model/ReviewQueueGroupModel.cpp
    model/ReviewQueueModel.h model/ReviewQueueModel.cpp
    model/TaxonomyTreeModel.h model/TaxonomyTreeModel.cpp
    net/GeocodeClient.h     net/GeocodeClient.cpp
    net/EbirdClient.h       net/EbirdClient.cpp
    net/GeocodeParse.h      net/GeocodeParse.cpp
    net/HttpCache.h         net/HttpCache.cpp
    net/HttpClient.h        net/HttpClient.cpp
    net/PhotoCache.h        net/PhotoCache.cpp
    net/INatClient.h        net/INatClient.cpp
    net/INatParse.h         net/INatParse.cpp
    net/QtNetworkTransport.h net/QtNetworkTransport.cpp
    net/TileCache.h         net/TileCache.cpp
    net/Transport.h
    net/UpdateChecker.h     net/UpdateChecker.cpp
    raw/RawPreview.h        raw/RawPreview.cpp
    scan/CatalogueMaintenance.h scan/CatalogueMaintenance.cpp
    scan/MissingPhotoFinder.h scan/MissingPhotoFinder.cpp
    scan/CaptureRenamer.h scan/CaptureRenamer.cpp
    scan/LibraryRenamer.h scan/LibraryRenamer.cpp
    scan/CatalogueWriter.h  scan/CatalogueWriter.cpp
    scan/UnsortedFolders.h  scan/UnsortedFolders.cpp
    scan/Exif.h             scan/Exif.cpp
    scan/FileScanner.h      scan/FileScanner.cpp
    scan/FilenameParser.h   scan/FilenameParser.cpp
    scan/LibraryWatcher.h   scan/LibraryWatcher.cpp
    scan/ScanService.h      scan/ScanService.cpp
    scan/ScanTypes.h
    settings/Appearance.h   settings/Appearance.cpp
    settings/Settings.h     settings/Settings.cpp
    settings/SecretStore.h  settings/SecretStore.cpp
    sync/ChangeSummary.h    sync/ChangeSummary.cpp
    sync/CatalogueSync.h    sync/CatalogueSync.cpp
    sync/SyncService.h      sync/SyncService.cpp
    sync/SyncActivityLog.h  sync/SyncActivityLog.cpp
    taxonomy/InfraspecificFiller.h taxonomy/InfraspecificFiller.cpp
    taxonomy/OriginFetcher.h taxonomy/OriginFetcher.cpp
    taxonomy/AlaStatusSync.h taxonomy/AlaStatusSync.cpp
    taxonomy/ApcOriginSync.h taxonomy/ApcOriginSync.cpp
    taxonomy/ProjectBuilder.h taxonomy/ProjectBuilder.cpp
    taxonomy/TreeChangeFinder.h taxonomy/TreeChangeFinder.cpp
    taxonomy/TreeGapFiller.h taxonomy/TreeGapFiller.cpp
    taxonomy/CommonNameFetcher.h taxonomy/CommonNameFetcher.cpp
    taxonomy/ReferencePhotoFetcher.h taxonomy/ReferencePhotoFetcher.cpp
    taxonomy/LifeGroups.h   taxonomy/LifeGroups.cpp
    taxonomy/TaxonomyStore.h taxonomy/TaxonomyStore.cpp
    taxonomy/TaxonomyTypes.h
    thumb/ThumbnailCache.h  thumb/ThumbnailCache.cpp
    treefile/TreeFile.h     treefile/TreeFile.cpp
    treefile/TreeImporter.h treefile/TreeImporter.cpp
    ui/LearnedNamesPage.h   ui/LearnedNamesPage.cpp
    ui/CatalogueConnectDialog.h ui/CatalogueConnectDialog.cpp
    ui/CatalogueSettingsDialog.h ui/CatalogueSettingsDialog.cpp
    ui/AnnotationsDialog.h  ui/AnnotationsDialog.cpp
    ui/AppearancePage.h    ui/AppearancePage.cpp
    ui/SettingsDialog.h    ui/SettingsDialog.cpp
    ui/InatSettingsPage.h  ui/InatSettingsPage.cpp
    ui/EbirdKeyBox.h       ui/EbirdKeyBox.cpp
    ui/CardImportDialog.h   ui/CardImportDialog.cpp
    ui/CardImportJob.h      ui/CardImportJob.cpp
    ui/StatusTaskWidget.h   ui/StatusTaskWidget.cpp
    ui/CompareViewer.h      ui/CompareViewer.cpp
    ui/DuplicatesDialog.h   ui/DuplicatesDialog.cpp
    ui/MissingPhotosDialog.h ui/MissingPhotosDialog.cpp
    ui/DateRangeDialog.h    ui/DateRangeDialog.cpp
    ui/GpxTrackDialog.h     ui/GpxTrackDialog.cpp
    ui/CaptureDelegate.h    ui/CaptureDelegate.cpp
    ui/ContactSheetDialog.h ui/ContactSheetDialog.cpp
    ui/CoveragePanel.h      ui/CoveragePanel.cpp
    ui/ExportDialog.h       ui/ExportDialog.cpp
    ui/FileNamingDialog.h   ui/FileNamingDialog.cpp
    ui/RenameFilesDialog.h  ui/RenameFilesDialog.cpp
    ui/HelpWindow.h         ui/HelpWindow.cpp
    ui/ImageViewer.h        ui/ImageViewer.cpp
    ui/InatObservationMatchDialog.h ui/InatObservationMatchDialog.cpp
    ui/MatchRowDelegate.h ui/MatchRowDelegate.cpp
    ui/MatchPairPanel.h ui/MatchPairPanel.cpp
    ui/MatchCopyPanel.h ui/MatchCopyPanel.cpp
    ui/InatUploadPage.h ui/InatUploadPage.cpp
    ui/PhotoOfTheDayDialog.h ui/PhotoOfTheDayDialog.cpp
    ui/UploadDuplicateDialog.h ui/UploadDuplicateDialog.cpp
    ui/UploadPhotoPicker.h ui/UploadPhotoPicker.cpp
    ui/InatCheckIdsPage.h   ui/InatCheckIdsPage.cpp
    ui/InatComparePage.h    ui/InatComparePage.cpp
    ui/InatDownloadPage.h   ui/InatDownloadPage.cpp
    ui/InatDownloadDialog.h ui/InatDownloadDialog.cpp
   ui/LibraryMatchView.cpp ui/LibraryMatchView.h
    ui/InatScopeWidgets.h   ui/InatScopeWidgets.cpp
    ui/InatToolsView.h      ui/InatToolsView.cpp
    ui/InatTokenGetter.h    ui/InatTokenGetter.cpp
    ui/Icons.h ui/Icons.cpp
    ui/IdentifyPanel.h      ui/IdentifyPanel.cpp
    ui/IdentifyRunsDialog.h ui/IdentifyRunsDialog.cpp
    ui/TreeChangesDialog.h  ui/TreeChangesDialog.cpp
    ui/LibraryFoldersDialog.h ui/LibraryFoldersDialog.cpp
    ui/MainWindow.h         ui/MainWindow.cpp
    ui/OrganiseView.h       ui/OrganiseView.cpp
    ui/GettingStartedPanel.h ui/GettingStartedPanel.cpp
    ui/CataloguesPage.h     ui/CataloguesPage.cpp
    ui/RowDelegate.h        ui/RowDelegate.cpp
    ui/ExportResultDialog.h ui/ExportResultDialog.cpp
    ui/NoticeBar.h          ui/NoticeBar.cpp
    ui/ActionGate.h         ui/ActionGate.cpp
    ui/DialogParts.h        ui/DialogParts.cpp
    ui/ConfirmDialog.h      ui/ConfirmDialog.cpp
    ui/AboutDialog.h        ui/AboutDialog.cpp
    ui/NoticeDetailsDialog.h ui/NoticeDetailsDialog.cpp
    ui/MapView.h            ui/MapView.cpp
    ui/RegionMap.h          ui/RegionMap.cpp
    ui/MapTiles.h           ui/MapTiles.cpp
    ui/LifeListPage.h       ui/LifeListPage.cpp
    ui/LocationPickerMap.h  ui/LocationPickerMap.cpp
    ui/GeotagDialog.h       ui/GeotagDialog.cpp
    ui/GpxGeotagDialog.h    ui/GpxGeotagDialog.cpp
    ui/NewProjectDialog.h   ui/NewProjectDialog.cpp
    ui/ReferencePhotoDelegate.h ui/ReferencePhotoDelegate.cpp
    ui/ReferencePhotoDialog.h ui/ReferencePhotoDialog.cpp
    ui/ReviewDecisionBar.h  ui/ReviewDecisionBar.cpp
    ui/ReviewPane.h         ui/ReviewPane.cpp
    ui/ReviewRunStrip.h     ui/ReviewRunStrip.cpp
    ui/TodoFilterBar.h      ui/TodoFilterBar.cpp
    ui/StackSizing.h        ui/StackSizing.cpp
    ui/FeatureMode.h        ui/FeatureMode.cpp
    ui/InatPresencePage.h   ui/InatPresencePage.cpp
    ui/FlowLayout.h         ui/FlowLayout.cpp
    ui/NavRail.h ui/NavRail.cpp
    ui/OrganiseInspector.h ui/OrganiseInspector.cpp
    ui/OrganiseConfirmDialog.h ui/OrganiseConfirmDialog.cpp
    ui/RejectPhotosDialog.h ui/RejectPhotosDialog.cpp
    ui/PhotoPanel.h ui/PhotoPanel.cpp
    ui/KeysDialog.h ui/KeysDialog.cpp
    ui/CapturePanel.h ui/CapturePanel.cpp
    ui/CaptureGridPage.h ui/CaptureGridPage.cpp
    ui/TabHeader.h ui/TabHeader.cpp
    ui/EmptyCard.h ui/EmptyCard.cpp
    ui/TreePanelHeader.h ui/TreePanelHeader.cpp
    ui/TreeFilterBar.h ui/TreeFilterBar.cpp
    ui/TaxonTreeDelegate.h ui/TaxonTreeDelegate.cpp
    ui/CoverageFooter.h ui/CoverageFooter.cpp
    ui/TaxonPanel.h ui/TaxonPanel.cpp
    ui/TaxonListPage.h ui/TaxonListPage.cpp
    ui/RunStrip.h ui/RunStrip.cpp
    ui/InatObservationPanel.h ui/InatObservationPanel.cpp
    ui/InatTabPage.h ui/InatTabPage.cpp
    ui/RevealFile.h ui/RevealFile.cpp
    ui/ViewerParts.h ui/ViewerParts.cpp
    ui/InatAccountChip.h ui/InatAccountChip.cpp
    ui/OrganiseStepper.h ui/OrganiseStepper.cpp
    ui/ServerBar.h          ui/ServerBar.cpp
    ui/ServerWindow.h       ui/ServerWindow.cpp
    ui/StatisticsPage.h     ui/StatisticsPage.cpp
    ui/StatsCards.h         ui/StatsCards.cpp
    ui/StatsPage.h          ui/StatsPage.cpp
    ui/RegionDialog.h       ui/RegionDialog.cpp
    ui/SpeciesListDialog.h  ui/SpeciesListDialog.cpp
    ui/PlacePicker.h        ui/PlacePicker.cpp
    ui/TripsDialog.h        ui/TripsDialog.cpp
    ui/StoragePanel.h       ui/StoragePanel.cpp
    ui/StaleMatchDialog.h   ui/StaleMatchDialog.cpp
    ui/TargetsPage.h        ui/TargetsPage.cpp
    ui/PlanView.h           ui/PlanView.cpp
    ui/MonthBars.h          ui/MonthBars.cpp
    ui/MapOverlay.h         ui/MapOverlay.cpp
    ui/HotspotSuggestDialog.h ui/HotspotSuggestDialog.cpp
    ui/PlanMapImage.h       ui/PlanMapImage.cpp
    ui/TaxonColumnView.h ui/TaxonColumnView.cpp
    ui/TaxonConfirmDialog.h ui/TaxonConfirmDialog.cpp
    ui/TaxonPickerDialog.h  ui/TaxonPickerDialog.cpp
    ui/Theme.h              ui/Theme.cpp
    ui/ThemeManager.h   ui/ThemeManager.cpp
    ui/ThemeTokens.h    ui/ThemeTokens.cpp
    util/Csv.h              util/Csv.cpp
    util/PathSanitize.h     util/PathSanitize.cpp
    util/TaxonNames.h       util/TaxonNames.cpp
)

configure_file(Version.h.in "${CMAKE_CURRENT_BINARY_DIR}/generated/pl/Version.h" @ONLY)

target_include_directories(photolife_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
)

target_link_libraries(photolife_core PUBLIC
    Qt6::Widgets
    Qt6::Sql
    Qt6::Network
    Qt6::Concurrent
)

# LibRaw is optional: with it, RAW-only captures get an embedded-preview
# thumbnail; without it they show a placeholder.
option(PHOTOLIFE_USE_LIBRAW "Use LibRaw for camera-RAW previews when available" ON)
if(PHOTOLIFE_USE_LIBRAW)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(LibRaw IMPORTED_TARGET libraw)
    endif()
endif()
if(LibRaw_FOUND)
    target_link_libraries(photolife_core PRIVATE PkgConfig::LibRaw)
    target_compile_definitions(photolife_core PRIVATE PHOTOLIFE_HAVE_LIBRAW)
    message(STATUS "LibRaw ${LibRaw_VERSION}: RAW previews enabled")
else()
    message(STATUS "LibRaw not found: RAW-only captures will show a placeholder")
endif()

# exiv2 writes the EXIF metadata (author, GPS, date, taxon) embedded into
# photos downloaded from iNaturalist -- unlike LibRaw, this is a required
# dependency: install libexiv2-dev (Linux), exiv2 (Homebrew), or vcpkg's
# exiv2 port, then reconfigure.
find_package(PkgConfig REQUIRED)
# GLOBAL: tst_exifwriter uses exiv2 itself, from tests/ (on Windows its headers
# are only found through this target).
pkg_check_modules(Exiv2 REQUIRED IMPORTED_TARGET GLOBAL exiv2)
target_link_libraries(photolife_core PRIVATE PkgConfig::Exiv2)

# QXlsx reads and writes the .xlsx reference-tree files (treefile/TreeFile).
# MIT-licensed and Qt-only, so it is fetched and built statically rather than
# being yet another system package to install. It does need Qt's private Gui
# headers (for QZipReader/QZipWriter): qt6-base-private-dev on Debian/Ubuntu;
# the official Qt installers (install-qt-action on CI) already include them.
include(FetchContent)
FetchContent_Declare(QXlsx
    GIT_REPOSITORY https://github.com/QtExcel/QXlsx.git
    GIT_TAG        v1.5.0
    GIT_SHALLOW    TRUE
    SOURCE_SUBDIR  QXlsx)
set(QT_VERSION_MAJOR 6)
set(BUILD_SHARED_LIBS OFF)
FetchContent_MakeAvailable(QXlsx)
target_link_libraries(photolife_core PRIVATE QXlsx::QXlsx)
target_compile_definitions(photolife_core PRIVATE PHOTOLIFE_HAVE_EXIV2)

# QtKeychain keeps the passwords and tokens in the system keychain (GNOME
# Keyring / KWallet, macOS Keychain, Windows Credential Manager) rather than
# in PhotoLife.conf. Fetched and built statically, like QXlsx. On Linux it
# needs libsecret's headers (libsecret-1-dev) for GNOME Keyring; without
# them it's built without, and PhotoLife keeps secrets in the config file.
option(PHOTOLIFE_USE_KEYCHAIN "Keep secrets in the system keychain (QtKeychain)" ON)
if(PHOTOLIFE_USE_KEYCHAIN)
    if(UNIX AND NOT APPLE)
        find_package(Qt6 COMPONENTS DBus REQUIRED)
        pkg_check_modules(LIBSECRET QUIET libsecret-1)
        if(LIBSECRET_FOUND)
            set(LIBSECRET_SUPPORT ON CACHE BOOL "" FORCE)
        else()
            set(LIBSECRET_SUPPORT OFF CACHE BOOL "" FORCE)
            message(WARNING "libsecret-1 not found (install libsecret-1-dev): QtKeychain is built without "
                            "GNOME Keyring support, so on GNOME-based desktops secrets stay in PhotoLife.conf.")
        endif()
    endif()
    set(BUILD_WITH_QT6 ON CACHE BOOL "" FORCE)
    set(BUILD_TRANSLATIONS OFF CACHE BOOL "" FORCE)
    set(BUILD_TEST_APPLICATION OFF CACHE BOOL "" FORCE)
    set(PHOTOLIFE_SAVED_SHARED_LIBS ${BUILD_SHARED_LIBS})
    set(BUILD_SHARED_LIBS OFF)
    FetchContent_Declare(qtkeychain
        GIT_REPOSITORY https://github.com/frankosterfeld/qtkeychain.git
        GIT_TAG        0.17.0
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(qtkeychain)
    set(BUILD_SHARED_LIBS ${PHOTOLIFE_SAVED_SHARED_LIBS})
    target_link_libraries(photolife_core PRIVATE qt6keychain)
    target_compile_definitions(photolife_core PRIVATE PHOTOLIFE_HAVE_KEYCHAIN)
    message(STATUS "QtKeychain 0.17.0: secrets in the system keychain")
endif()

# Warnings on, for this project's own code (PRIVATE: not for what links to it).
# Unused parameters are routine in Qt overrides; a struct initialised with only
# its leading members relies on the defaults for the rest, on purpose.
if(MSVC)
    target_compile_options(photolife_core PRIVATE /W4 /wd4100 /wd4458 /wd4456 /wd4457)
else()
    target_compile_options(photolife_core PRIVATE -Wall -Wextra -Wno-unused-parameter
                                                  -Wno-missing-field-initializers)
endif()
message(STATUS "exiv2 ${Exiv2_VERSION}: EXIF writing enabled")

# Schema migrations and the help pages are compiled in so the binary is
# self-contained. There are two parallel sets of migrations, one per SQL
# dialect (see pl::Database) -- keep them in lockstep when adding a new one.
qt_add_resources(photolife_core "photolife_migrations"
    PREFIX "/"
    BASE "${CMAKE_SOURCE_DIR}/resources"
    FILES
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/001_initial.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/002_taxonomy.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/003_matching.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/004_infraspecific.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/005_geolocation.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/006_geo_backfill.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/007_taxon_photos.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/008_recheck_infraspecific.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/009_best_shots.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/010_locality_cache.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/011_inat_import.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/012_prune_taxa.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/013_build_checkpoint.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/014_lightroom_keywords.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/015_decision_name.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/016_place_ancestry.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/017_taxon_origin.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/018_drop_http_cache.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/019_place_geometry.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/020_catalogue_sync.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/021_sync_pushed_by.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/022_project_taxon_kept.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/023_taxon_seen.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/024_capture_camera.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/025_inat_presence.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/026_inat_time_entered.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/027_unsorted_folders.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/028_match_state.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/029_project_place.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/030_rejected_capture.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/sqlite/031_inat_photo_different.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/001_initial.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/002_taxonomy.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/003_matching.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/004_infraspecific.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/005_geolocation.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/006_geo_backfill.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/007_taxon_photos.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/008_recheck_infraspecific.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/009_best_shots.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/010_locality_cache.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/011_inat_import.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/012_prune_taxa.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/013_build_checkpoint.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/014_lightroom_keywords.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/015_decision_name.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/016_place_ancestry.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/017_taxon_origin.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/018_drop_http_cache.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/019_place_geometry.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/020_catalogue_sync.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/021_sync_pushed_by.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/022_project_taxon_kept.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/023_taxon_seen.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/024_capture_camera.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/025_inat_presence.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/026_inat_time_entered.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/027_unsorted_folders.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/028_match_state.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/029_project_place.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/030_rejected_capture.sql"
        "${CMAKE_SOURCE_DIR}/resources/migrations/postgres/031_inat_photo_different.sql"
)

qt_add_resources(photolife_core "photolife_help"
    PREFIX "/"
    BASE "${CMAKE_SOURCE_DIR}/resources"
    FILES
        "${CMAKE_SOURCE_DIR}/resources/help/help.html"
        "${CMAKE_SOURCE_DIR}/resources/help/catalogues.png"
)

# The Getting Started panel's diagrams (drawn in docs/diagrams/guide).
qt_add_resources(photolife_core "photolife_guide"
    PREFIX "/"
    BASE "${CMAKE_SOURCE_DIR}/resources"
    FILES
        "${CMAKE_SOURCE_DIR}/resources/guide/flow.png"
        "${CMAKE_SOURCE_DIR}/resources/guide/library.png"
        "${CMAKE_SOURCE_DIR}/resources/guide/tree.png"
        "${CMAKE_SOURCE_DIR}/resources/guide/match.png"
        "${CMAKE_SOURCE_DIR}/resources/guide/review.png"
        "${CMAKE_SOURCE_DIR}/resources/guide/explore.png"
        "${CMAKE_SOURCE_DIR}/resources/guide/inat.png"
        "${CMAKE_SOURCE_DIR}/resources/guide/organise.png"
)

# Application-wide QSS theme (see src/ui/ThemeManager.cpp, which loads
# ":/styles/theme.qss", expands its @include lines from the other files here
# and substitutes @token@ placeholders with the active theme's values).
qt_add_resources(photolife_core "photolife_styles"
    PREFIX "/"
    BASE "${CMAKE_SOURCE_DIR}/resources"
    FILES
        "${CMAKE_SOURCE_DIR}/resources/styles/theme.qss"
        "${CMAKE_SOURCE_DIR}/resources/styles/base.qss"
        "${CMAKE_SOURCE_DIR}/resources/styles/views.qss"
        "${CMAKE_SOURCE_DIR}/resources/styles/dialogs.qss"
)

# The app's icon, as PNGs (rendered from packaging/linux/photolife.svg by
# packaging/render-icons.py): the window icon at ":/icons/photolife-<size>.png",
# with no need for Qt's SVG module.
qt_add_resources(photolife_core "photolife_icons"
    PREFIX "/"
    BASE "${CMAKE_SOURCE_DIR}/resources"
    FILES
        "${CMAKE_SOURCE_DIR}/resources/icons/photolife-16.png"
        "${CMAKE_SOURCE_DIR}/resources/icons/photolife-24.png"
        "${CMAKE_SOURCE_DIR}/resources/icons/photolife-32.png"
        "${CMAKE_SOURCE_DIR}/resources/icons/photolife-48.png"
        "${CMAKE_SOURCE_DIR}/resources/icons/photolife-64.png"
        "${CMAKE_SOURCE_DIR}/resources/icons/photolife-128.png"
        "${CMAKE_SOURCE_DIR}/resources/icons/photolife-256.png"
        "${CMAKE_SOURCE_DIR}/resources/icons/photolife-512.png"
)

# GUI executable.
qt_add_executable(photolife main.cpp)
target_link_libraries(photolife PRIVATE photolife_core)
set_target_properties(photolife PROPERTIES
    WIN32_EXECUTABLE ON
    OUTPUT_NAME PhotoLife)

if(WIN32)
    string(REPLACE "." "," _ver_commas "${PROJECT_VERSION}")
    target_sources(photolife PRIVATE "${CMAKE_SOURCE_DIR}/packaging/windows/photolife.rc")
    set_source_files_properties("${CMAKE_SOURCE_DIR}/packaging/windows/photolife.rc" PROPERTIES
        COMPILE_DEFINITIONS
        "PHOTOLIFE_VERSION_RC=${_ver_commas},0;PHOTOLIFE_VERSION_STR=\"${PHOTOLIFE_VERSION_FULL}\"")
    target_include_directories(photolife PRIVATE "${CMAKE_SOURCE_DIR}/packaging/windows")
endif()

install(TARGETS photolife
    RUNTIME DESTINATION bin
    BUNDLE DESTINATION .)

if(UNIX AND NOT APPLE)
    install(FILES "${CMAKE_SOURCE_DIR}/packaging/linux/photolife.desktop"
            DESTINATION share/applications)
    install(FILES "${CMAKE_SOURCE_DIR}/packaging/linux/photolife.svg"
            DESTINATION share/icons/hicolor/scalable/apps)
    foreach(_size 16 24 32 48 64 128 256 512)
        install(FILES "${CMAKE_SOURCE_DIR}/resources/icons/photolife-${_size}.png"
                DESTINATION share/icons/hicolor/${_size}x${_size}/apps
                RENAME photolife.png)
    endforeach()
    install(FILES "${CMAKE_SOURCE_DIR}/packaging/linux/photolife.metainfo.xml"
            DESTINATION share/metainfo)
endif()
