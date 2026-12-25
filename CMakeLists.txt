cmake_minimum_required(VERSION 3.21)

project(
        YaMusic
        VERSION 0.20.0
        LANGUAGES CXX
)

# Пути в file(GET_RUNTIME_DEPENDENCIES) нормализуются до подстановки в
# POST_EXCLUDE_REGEXES — иначе на Windows исключения по System32 не
# срабатывают из-за обратных слешей.
if(POLICY CMP0207)
    cmake_policy(SET CMP0207 NEW)
endif()

if(APPLE)
    enable_language(OBJCXX)
endif()

# =============================================================
# Project settings
# =============================================================

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# =============================================================
# Qt
# =============================================================

# Qt из online-installer или Homebrew CMake сам не находит: без подсказки
# конфигурация падает с «Could not find a package configuration file
# provided by Qt6». Если путь не задан явно, ищем QT_ROOT, а на macOS —
# последнюю установку в ~/Qt/6.*/macos и Homebrew.
if(NOT DEFINED Qt6_DIR AND NOT DEFINED CMAKE_PREFIX_PATH
        AND NOT DEFINED ENV{CMAKE_PREFIX_PATH})

    set(_yam_qt_candidates "")

    if(DEFINED ENV{QT_ROOT})
        list(APPEND _yam_qt_candidates "$ENV{QT_ROOT}")
    endif()

    if(APPLE)
        file(GLOB _yam_qt_install_dirs LIST_DIRECTORIES true "$ENV{HOME}/Qt/6.*")

        set(_yam_qt_best "")
        set(_yam_qt_best_version "")

        foreach(_yam_dir IN LISTS _yam_qt_install_dirs)
            get_filename_component(_yam_version "${_yam_dir}" NAME)

            if(EXISTS "${_yam_dir}/macos/lib/cmake/Qt6/Qt6Config.cmake")
                if(_yam_qt_best_version STREQUAL ""
                        OR _yam_version VERSION_GREATER _yam_qt_best_version)
                    set(_yam_qt_best "${_yam_dir}/macos")
                    set(_yam_qt_best_version "${_yam_version}")
                endif()
            endif()
        endforeach()

        if(NOT _yam_qt_best STREQUAL "")
            list(APPEND _yam_qt_candidates "${_yam_qt_best}")
        endif()

        list(APPEND _yam_qt_candidates "/opt/homebrew/opt/qt" "/usr/local/opt/qt")
    endif()

    foreach(_yam_candidate IN LISTS _yam_qt_candidates)
        if(EXISTS "${_yam_candidate}/lib/cmake/Qt6/Qt6Config.cmake")
            list(PREPEND CMAKE_PREFIX_PATH "${_yam_candidate}")
            message(STATUS "Qt6 найден автоматически: ${_yam_candidate}")
            break()
        endif()
    endforeach()
endif()

find_package(
        Qt6 6.9
        REQUIRED COMPONENTS
        Quick
        Gui
        Network
        Multimedia
        Svg
        LinguistTools
)

if(UNIX AND NOT APPLE)

    find_package(
            Qt6 6.9
            REQUIRED COMPONENTS
            DBus
    )

    # Глобальные горячие клавиши в X11-сессии (XGrabKey). Без X11-заголовков
    # собирается заглушка, которая честно сообщает об отсутствии поддержки.
    find_package(X11 QUIET)

endif()

# Каталог модулей CMake (включая FindTagLib.cmake) — объявляем до
# find_package(TagLib), чтобы модуль был найден по имени.
list(PREPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

# TagLib — запись тегов и вложенного артворка в скачанные файлы.
find_package(TagLib REQUIRED)

# Системное хранилище секретов на Linux: libsecret (GNOME Keyring, KWallet
# через Secret Service). Необязательно: без неё SecretStore работает через
# настройки, как раньше. Определение YAMUSIC_HAVE_LIBSECRET должно доходить
# до каждого таргета, который компилирует SecretStore.cpp, — поэтому
# интерфейсная библиотека, а не отдельные флаги.
add_library(yamusic_secret_backend INTERFACE)

if(UNIX AND NOT APPLE)

    find_package(PkgConfig QUIET)

    if(PkgConfig_FOUND)
        pkg_check_modules(LIBSECRET QUIET IMPORTED_TARGET libsecret-1)
    endif()

    if(LIBSECRET_FOUND)
        target_link_libraries(yamusic_secret_backend INTERFACE PkgConfig::LIBSECRET)
        target_compile_definitions(yamusic_secret_backend INTERFACE YAMUSIC_HAVE_LIBSECRET=1)
    endif()

endif()

qt_standard_project_setup(REQUIRES 6.9)

# =============================================================
# Paths
# =============================================================

set(YAMUSIC_ROOT
        "${CMAKE_CURRENT_SOURCE_DIR}"
)

set(YAMUSIC_QML_ROOT
        "${YAMUSIC_ROOT}/qml"
)

set(YAMUSIC_DATA_ROOT
        "${YAMUSIC_ROOT}/data"
)

set(YAMUSIC_RESOURCES_ROOT
        "${YAMUSIC_ROOT}/resources"
)

# =============================================================
# Icons
# =============================================================

set(YAMUSIC_ICON_ICNS
        "${YAMUSIC_RESOURCES_ROOT}/YaMusic.icns"
)

set(YAMUSIC_ICON_ICO
        "${YAMUSIC_RESOURCES_ROOT}/YaMusic.ico"
)

set(YAMUSIC_ICON_SVG
        "${YAMUSIC_RESOURCES_ROOT}/YaMusic.svg"
)

# Иконка приложения встраивается в QML-модуль: Qt Labs Platform принимает
# URL, а не файл на диске. В трее показывается та же иконка, что в Dock
# и на панели задач, — qrc:/qt/qml/YaMusic/assets/app-icon.svg.
set_source_files_properties(
        "${YAMUSIC_ICON_SVG}"
        PROPERTIES
        QT_RESOURCE_ALIAS
        "assets/app-icon.svg"
)

# Иконки для трея: прозрачный фон вместо чёрного квадрата. Монохромная
# используется на macOS как template (система сама перекрашивает её под
# светлую или тёмную панель), цветная — на Windows.
set(
        YAMUSIC_TRAY_ICON_SVG
        "${YAMUSIC_RESOURCES_ROOT}/tray-icon.svg"
)

set(
        YAMUSIC_TRAY_ICON_COLOR_SVG
        "${YAMUSIC_RESOURCES_ROOT}/tray-icon-color.svg"
)

set_source_files_properties(
        "${YAMUSIC_TRAY_ICON_SVG}"
        PROPERTIES
        QT_RESOURCE_ALIAS
        "assets/tray-icon.svg"
)

set_source_files_properties(
        "${YAMUSIC_TRAY_ICON_COLOR_SVG}"
        PROPERTIES
        QT_RESOURCE_ALIAS
        "assets/tray-icon-color.svg"
)

# =============================================================
# Windows icon resource
# =============================================================

if(WIN32 AND EXISTS "${YAMUSIC_ICON_ICO}")

    set(
            YAMUSIC_RC
            "${CMAKE_CURRENT_BINARY_DIR}/YaMusic.rc"
    )

    file(
            WRITE
            "${YAMUSIC_RC}"
            "IDI_ICON1 ICON DISCARDABLE \"${YAMUSIC_ICON_ICO}\"\n"
    )

endif()

# =============================================================
# macOS icon
# =============================================================

if(APPLE AND EXISTS "${YAMUSIC_ICON_ICNS}")

    set_source_files_properties(
            "${YAMUSIC_ICON_ICNS}"
            PROPERTIES
            MACOSX_PACKAGE_LOCATION
            "Resources"
    )

endif()

# =============================================================
# C++ sources
# =============================================================

set(
        YAMUSIC_SOURCES

        main.cpp

        # Core
        src/Core/AppController.cpp
        src/Core/AppController+Connections.cpp
        src/Core/AppController+Catalog.cpp
        src/Core/AppController+Library.cpp
        src/Core/AppController+Personal.cpp
        src/Core/AppController+Playback.cpp
        src/Core/AppController+Search.cpp
        src/Core/AppController+Selection.cpp
        src/Core/AudioQualityController.cpp
        src/Core/NetworkProxyController.cpp

        src/Core/AlbumController.cpp
        src/Core/ArtistController.cpp
        src/Core/AccentController.cpp
        src/Core/CrashReporter.cpp
        src/Core/AppSettingsController.cpp
        src/Core/ContentFilterController.cpp
        src/Core/HomeFeedController.cpp
        src/Core/GenreController.cpp
        src/Core/StationsController.cpp
        src/Core/LibraryController.cpp
        src/Core/LyricsController.cpp
        src/Core/PersonalController.cpp
        src/Core/PersonalController+MyWave.cpp
        src/Core/PersonalController+Playback.cpp
        src/Core/PersonalController+RecentlyPlayed.cpp
        src/Core/PersonalController+Recommendations.cpp
        src/Core/PlayerAccentService.cpp
        src/Core/SearchController.cpp
        src/Core/AuthController.cpp
        src/Core/ThemeController.cpp
        src/Core/DesktopColorScheme.cpp
        src/Core/SingleInstanceGuard.cpp
        src/Core/PlaybackSettingsController.cpp
        src/Core/SleepTimerController.cpp
        src/Core/WaveSettingsController.cpp
        src/Core/PreloadController.cpp
        src/Core/UpdateController.cpp
        src/Core/StatsController.cpp
        src/Core/PodcastsController.cpp
        src/Yandex/Personal/PodcastLibraryParser.cpp

        # Tray (StatusNotifierItem на Linux)
        src/Tray/TrayController.cpp
        src/Tray/LinuxTray.cpp

        # Integration (ОС: уведомления, Dock, автозапуск)
        src/Integration/SystemIntegrationController.cpp
        src/Integration/DockController.cpp
        src/Integration/HotkeysController.cpp
        src/Integration/GlobalHotkeyBackend.cpp
        src/Notifications/NotificationBackend.cpp
        src/Notifications/TrackNotificationService.cpp

        # Models
        src/Models/Account.cpp
        src/Models/PersonalPlaylist.cpp
        src/Models/Playlist.cpp
        src/Models/Track.cpp

        # Import (плейлисты Spotify/Apple Music/YouTube)
        src/Import/ImportPlaylistLink.cpp
        src/Import/ImportPageParser.cpp
        src/Import/PlaylistImportController.cpp
        src/Import/PlaylistSource.cpp
        src/Import/TrackMatcher.cpp
        src/Import/TrackSimilarity.cpp

        # Download
        src/Download/DownloadPaths.cpp
        src/Download/DownloadService.cpp
        src/Download/TagWriter.cpp

        # Offline (сеть и очередь отложенных операций)
        src/Offline/ConnectivityMonitor.cpp
        src/Offline/OutboxService.cpp

        # Local (локальная музыка)
        src/Local/LocalScanner.cpp
        src/Local/LocalTracksModel.cpp
        src/Local/LocalMusicController.cpp

        # Crash (отчёты о падениях)
        src/Crash/CrashHandler.cpp

        # Player / playback
        src/Player/PlayerService.cpp
        src/Player/StreamProxy.cpp
        src/Player/TrackCache.cpp
        src/Playback/CoverCache.cpp
        src/Playback/MediaControlsController.cpp
        src/Playback/StreamProxyPool.cpp
        src/Playback/PlaybackController.cpp
        src/Playback/PlaybackReporter.cpp
        src/Playback/PlaybackState.cpp
        src/Playback/Preloader.cpp

        # Queue
        src/Queue/QueueService.cpp

        # Web remote (пульт в браузере)
        src/WebRemote/Key.cpp
        src/WebRemote/Addresses.cpp
        src/WebRemote/Handles.cpp
        src/WebRemote/HttpServer.cpp
        src/WebRemote/QrCode.cpp
        src/WebRemote/RateLimit.cpp
        src/WebRemote/WebRemoteController.cpp
        src/WebRemote/qrcodegen/qrcodegen.cpp

        # Media Controls (base + factory)
        src/MediaControls/SystemMediaControls.cpp
        src/MediaControls/MediaControlsFactory.cpp

        # Yandex
        src/Yandex/AccountParser.cpp
        src/Yandex/Parsers.cpp
        src/Yandex/YandexClient.cpp
        src/Yandex/YandexClient+Account.cpp
        src/Yandex/YandexClient+Search.cpp
        src/Yandex/YandexClient+Tracks.cpp
        src/Yandex/YandexServiceBase.cpp

        # Yandex Account
        src/Yandex/Account/AccountService.cpp

        # Network helpers
        src/Network/ApiError.cpp
        src/Network/RetryingReply.cpp

        # Security
        src/Security/SecretStore.cpp

        # Yandex Auth
        src/Yandex/Auth/YandexAuth.cpp
        src/Yandex/Auth/YandexTokenStorage.cpp

        # Yandex Catalog
        src/Yandex/Catalog/AlbumModel.cpp
        src/Yandex/Catalog/AlbumService.cpp
        src/Yandex/Catalog/AiService.cpp
        src/Yandex/Catalog/ArtistAlbumsModel.cpp
        src/Yandex/Catalog/ArtistModel.cpp
        src/Yandex/Catalog/ArtistService.cpp
        src/Yandex/Catalog/CoverImageProvider.cpp
        src/Yandex/Catalog/CensorService.cpp
        src/Yandex/Catalog/GeniusLyrics.cpp
        src/Yandex/Catalog/GenreModel.cpp
        src/Yandex/Catalog/GenreService.cpp
        src/Yandex/Catalog/SearchModel.cpp
        src/Yandex/Catalog/SearchParser.cpp
        src/Yandex/Catalog/SearchResult.cpp
        src/Yandex/Catalog/SearchService.cpp
        src/Yandex/Catalog/SearchAlbumsModel.cpp
        src/Yandex/Catalog/SearchArtistsModel.cpp
        src/Yandex/Catalog/SearchPlaylistsModel.cpp
        src/Yandex/Catalog/SimilarArtistsModel.cpp
        src/Yandex/Catalog/SimilarTracksModel.cpp
        src/Yandex/Catalog/StationService.cpp
        src/Yandex/Catalog/GenreStationModel.cpp
        src/Yandex/Catalog/TrackListModelBase.cpp
        src/Yandex/Catalog/LyricsParser.cpp
        src/Yandex/Catalog/LyricsService.cpp
        src/Yandex/Catalog/StreamService.cpp
        src/Yandex/Catalog/TrackService.cpp

        # Yandex Personal (сервисы и парсеры)
        src/Yandex/Personal/LikesService.cpp
        src/Yandex/Personal/NewPlaylistsService.cpp
        src/Yandex/Personal/PersonalLanding.cpp
        src/Yandex/Personal/PersonalLandingParsers.cpp
        src/Yandex/Personal/LandingBlocks.cpp
        src/Yandex/Personal/PinsService.cpp
        src/Yandex/Personal/PinsParser.cpp
        src/Yandex/Personal/PlaylistLink.cpp
        src/Yandex/Personal/PlaylistService.cpp
        src/Yandex/Personal/RecentListeningService.cpp
        src/Yandex/Personal/YandexPersonal.cpp

        # Модели личной музыки
        src/Models/Personal/LibraryPlaylistsModel.cpp
        src/Models/Personal/LikedAlbumsModel.cpp
        src/Models/Personal/LikedArtistsModel.cpp
        src/Models/Personal/LikedTracksModel.cpp
        src/Models/Personal/MyWaveModel.cpp
        src/Models/Personal/PersonalPlaylistsModel.cpp
        src/Models/Personal/PlaylistModel.cpp
        src/Models/Personal/RecentListeningModel.cpp

        # Ynison (история прослушивания)
        src/Ynison/WebSocketClient.cpp
        src/Ynison/YnisonClient.cpp
        src/Ynison/YnisonReporter.cpp

        # Update (обновление приложения)
        src/Update/UpdateAssets.cpp
        src/Update/UpdateChecker.cpp
        src/Update/UpdateInstaller.cpp
)

# =============================================================
# Platform-specific sources
# =============================================================

if(APPLE)

    list(
            APPEND YAMUSIC_SOURCES
            src/MediaControls/MediaControlsMacOS.mm
            src/Integration/AutostartMac.mm
            src/Integration/DockControllerMacOS.mm
            src/Integration/GlobalHotkeyBackendMacOS.cpp
            src/Notifications/NotificationBackendMacOS.mm
    )

    # MediaControlsMacOS.mm написан под ручное управление памятью и
    # проверяет, что ARC выключен; новые файлы используют ARC.
    set_source_files_properties(
            src/MediaControls/MediaControlsMacOS.mm
            PROPERTIES
            LANGUAGE
            OBJCXX
    )

    set_source_files_properties(
            src/Integration/AutostartMac.mm
            src/Integration/DockControllerMacOS.mm
            src/Notifications/NotificationBackendMacOS.mm
            PROPERTIES
            LANGUAGE
            OBJCXX
            COMPILE_OPTIONS
            "-fobjc-arc"
            SKIP_PRECOMPILE_HEADERS
            ON
    )

endif()

if(UNIX AND NOT APPLE)

    list(
            APPEND YAMUSIC_SOURCES
            src/MediaControls/MediaControlsMPRIS.cpp
            src/Integration/Autostart.cpp
            src/Integration/GlobalHotkeyBackendLinux.cpp
            src/Notifications/NotificationBackendLinux.cpp
    )

endif()

if(WIN32)

    list(
            APPEND YAMUSIC_SOURCES
            src/MediaControls/MediaControlsSMTC.cpp
            src/Integration/AutostartWin.cpp
            src/Integration/GlobalHotkeyBackendWindows.cpp
            src/Notifications/NotificationBackendWindows.cpp
    )

    # C++/WinRT (winrt/*.h) is required for full SMTC and only
    # available when targeting the Windows SDK (MSVC, not MinGW).
    # The projection headers live in the SDK's cppwinrt subfolder,
    # which is NOT in the default INCLUDE path.
    find_path(CPPWINRT_INCLUDE_DIR
        NAMES "winrt/Windows.Media.SystemMediaTransportControls.h"
        HINTS
            "$ENV{WindowsSdkDir}Include/$ENV{WindowsSDKVersion}cppwinrt"
    )

    # Fallback: заголовки лежат в Include/<версия>/cppwinrt. Берём самую
    # новую версию SDK, чтобы не зависеть от WindowsSdkDir/WindowsSDKVersion
    # (в обычной VS/Qt Creator-сборке они не всегда выставлены).
    if(NOT CPPWINRT_INCLUDE_DIR)
        set(_yamusic_cppwinrt_patterns)
        if(DEFINED ENV{WindowsSdkDir} AND NOT "$ENV{WindowsSdkDir}" STREQUAL "")
            list(APPEND _yamusic_cppwinrt_patterns
                "$ENV{WindowsSdkDir}Include/*/cppwinrt")
        endif()
        list(APPEND _yamusic_cppwinrt_patterns
            "C:/Program Files (x86)/Windows Kits/10/Include/*/cppwinrt"
            "C:/Program Files/Windows Kits/10/Include/*/cppwinrt")
        file(GLOB _yamusic_cppwinrt_dirs ${_yamusic_cppwinrt_patterns})
        list(SORT _yamusic_cppwinrt_dirs)
        list(REVERSE _yamusic_cppwinrt_dirs)
        foreach(_candidate IN LISTS _yamusic_cppwinrt_dirs)
            if(EXISTS "${_candidate}/winrt/Windows.Media.SystemMediaTransportControls.h")
                set(CPPWINRT_INCLUDE_DIR "${_candidate}")
                break()
            endif()
        endforeach()
    endif()

    if(NOT CPPWINRT_INCLUDE_DIR)
        message(STATUS "C++/WinRT headers not found — SMTC support will be stubbed out")
    endif()

endif()

# =============================================================
# Executable
# =============================================================

qt_add_executable(
        appYaMusic
        ${YAMUSIC_SOURCES}
)

# Версия приложения из project(): её читает апдейтер, чтобы сравнивать
# с версиями релизов на GitHub.
target_compile_definitions(
        appYaMusic
        PRIVATE
        YAMUSIC_VERSION="${PROJECT_VERSION}"
)

# Переводы интерфейса: исходные строки в коде русские, английский каталог
# собирается из i18n/yamusic_en.ts и встраивается как :/i18n/yamusic_en.qm.
qt_add_translations(
        appYaMusic
        TS_FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/i18n/yamusic_en.ts"
)

# =============================================================
# Platform resources
# =============================================================

if(WIN32 AND EXISTS "${YAMUSIC_RC}")

    target_sources(
            appYaMusic
            PRIVATE
            "${YAMUSIC_RC}"
    )

endif()

if(WIN32 AND CPPWINRT_INCLUDE_DIR)

    target_compile_definitions(
            appYaMusic
            PRIVATE
            YAMUSIC_HAS_CPPWINRT=1
    )

    target_include_directories(
            appYaMusic
            PRIVATE
            "${CPPWINRT_INCLUDE_DIR}"
    )

    target_link_libraries(
            appYaMusic
            PRIVATE
            windowsapp
    )

endif()

if(APPLE AND EXISTS "${YAMUSIC_ICON_ICNS}")

    target_sources(
            appYaMusic
            PRIVATE
            "${YAMUSIC_ICON_ICNS}"
    )

endif()

# =============================================================
# QML files
#
# Main.qml is located in the project root and is part of
# YAMUSIC_QML_FILES; its QT_RESOURCE_ALIAS ("Main.qml") is
# assigned by the alias loop below.
# =============================================================

set(
        YAMUSIC_QML_FILES

        # Main
        "${YAMUSIC_ROOT}/Main.qml"

        # Components
        "${YAMUSIC_QML_ROOT}/Components/SearchBar.qml"
        "${YAMUSIC_QML_ROOT}/Components/Sidebar.qml"
        "${YAMUSIC_QML_ROOT}/Components/StatusBar.qml"
        "${YAMUSIC_QML_ROOT}/Components/NowPlayingBar.qml"
        "${YAMUSIC_QML_ROOT}/Components/NowPlayingUtilities.qml"
        "${YAMUSIC_QML_ROOT}/Components/EntityLink.qml"
        "${YAMUSIC_QML_ROOT}/Components/ArtistLinks.qml"
        "${YAMUSIC_QML_ROOT}/Components/ExpandedNowPlaying.qml"
        "${YAMUSIC_QML_ROOT}/Components/ExpandedQueuePanel.qml"
        "${YAMUSIC_QML_ROOT}/Components/ControlButton.qml"
        "${YAMUSIC_QML_ROOT}/Components/TrackListItem.qml"
        "${YAMUSIC_QML_ROOT}/Components/LyricsView.qml"
        "${YAMUSIC_QML_ROOT}/Components/TrackRow.qml"
        "${YAMUSIC_QML_ROOT}/Components/TrackContextMenu.qml"
        "${YAMUSIC_QML_ROOT}/Components/Badge.qml"
        "${YAMUSIC_QML_ROOT}/Components/Icon.qml"
        "${YAMUSIC_QML_ROOT}/Components/PlayerTip.qml"
        "${YAMUSIC_QML_ROOT}/Components/PlaylistCard.qml"
        "${YAMUSIC_QML_ROOT}/Components/AppTrayIcon.qml"
        "${YAMUSIC_QML_ROOT}/Components/GenrePlaylistsGrid.qml"
        "${YAMUSIC_QML_ROOT}/Components/PlaylistPicker.qml"
        "${YAMUSIC_QML_ROOT}/Components/ImportPlaylistDialog.qml"
        "${YAMUSIC_QML_ROOT}/Components/OpenPlaylistDialog.qml"
        "${YAMUSIC_QML_ROOT}/Components/UpdateDialog.qml"
        "${YAMUSIC_QML_ROOT}/Components/CrashReportsDialog.qml"
        "${YAMUSIC_QML_ROOT}/Components/MiniPlayer.qml"
        "${YAMUSIC_QML_ROOT}/Components/PlayerWindow.qml"

        # Pages
        "${YAMUSIC_QML_ROOT}/Pages/ReleasesPage.qml"
        "${YAMUSIC_QML_ROOT}/Pages/StationPage.qml"
        "${YAMUSIC_QML_ROOT}/Pages/HomePage.qml"
        "${YAMUSIC_QML_ROOT}/Pages/SettingsPage.qml"
        "${YAMUSIC_QML_ROOT}/Pages/SettingsRemoteSection.qml"
        "${YAMUSIC_QML_ROOT}/Pages/SettingsSystemSection.qml"
        "${YAMUSIC_QML_ROOT}/Pages/SettingsHotkeysSection.qml"
        "${YAMUSIC_QML_ROOT}/Pages/SettingsUpdatesSection.qml"
        "${YAMUSIC_QML_ROOT}/Pages/SettingsProxySection.qml"
        "${YAMUSIC_QML_ROOT}/Pages/SettingsWaveSection.qml"
        "${YAMUSIC_QML_ROOT}/Pages/SettingsQualitySection.qml"
        "${YAMUSIC_QML_ROOT}/Pages/SettingsAudioOutputSection.qml"
        "${YAMUSIC_QML_ROOT}/Pages/SettingsDownloadsSection.qml"
        "${YAMUSIC_QML_ROOT}/Pages/DownloadsPage.qml"
        "${YAMUSIC_QML_ROOT}/Pages/SearchPage.qml"
        "${YAMUSIC_QML_ROOT}/Pages/MyWavePage.qml"
        "${YAMUSIC_QML_ROOT}/Pages/LibraryPage.qml"
        "${YAMUSIC_QML_ROOT}/Pages/LocalMusicPage.qml"
        "${YAMUSIC_QML_ROOT}/Pages/AlbumPage.qml"
        "${YAMUSIC_QML_ROOT}/Pages/ArtistPage.qml"
        "${YAMUSIC_QML_ROOT}/Pages/PlaylistPage.qml"
        "${YAMUSIC_QML_ROOT}/Pages/PlaylistsPage.qml"
        "${YAMUSIC_QML_ROOT}/Pages/GenresPage.qml"
        "${YAMUSIC_QML_ROOT}/Pages/GenrePage.qml"
        "${YAMUSIC_QML_ROOT}/Pages/SportPage.qml"
        "${YAMUSIC_QML_ROOT}/Pages/StationsPage.qml"
        "${YAMUSIC_QML_ROOT}/Pages/PodcastsPage.qml"
        "${YAMUSIC_QML_ROOT}/Pages/LoginPage.qml"
        "${YAMUSIC_QML_ROOT}/Pages/StatisticsPage.qml"
        "${YAMUSIC_QML_ROOT}/Pages/EntitiesPage.qml"
        "${YAMUSIC_QML_ROOT}/Pages/HistoryPage.qml"

        # Home
        "${YAMUSIC_QML_ROOT}/Home/PersonalPlaylistsSection.qml"
        "${YAMUSIC_QML_ROOT}/Home/PlaylistView.qml"

        # My Wave
        "${YAMUSIC_QML_ROOT}/MyWave/MyWaveSection.qml"

        # Context
        "${YAMUSIC_QML_ROOT}/Context/ContextPanelArtist.qml"
        "${YAMUSIC_QML_ROOT}/Context/ContextPanelAlbum.qml"
        "${YAMUSIC_QML_ROOT}/Context/ContextPanelLibrary.qml"
        "${YAMUSIC_QML_ROOT}/Context/ContextPanelPlaylist.qml"

        # Layout
        "${YAMUSIC_QML_ROOT}/Layout/ContextPanel.qml"
        "${YAMUSIC_QML_ROOT}/Layout/MainLayout.qml"
        "${YAMUSIC_QML_ROOT}/Layout/TopBar.qml"
        "${YAMUSIC_QML_ROOT}/Layout/NavigationController.qml"

        # Theme
        "${YAMUSIC_QML_ROOT}/Theme/AppTheme.qml"
)

# =============================================================
# QML resource aliases
#
# Алиас каждого QML-файла равен его пути относительно каталога
# qml/ (например "Components/SearchBar.qml"). Main.qml лежит в
# корне проекта, поэтому его алиас — просто "Main.qml".
# Раньше это задавалось 43 ручными блоками
# set_source_files_properties — теперь один цикл, и новый
# QML-файл достаточно добавить в YAMUSIC_QML_FILES.
# =============================================================

foreach(qml_file IN LISTS YAMUSIC_QML_FILES)
    if(qml_file STREQUAL "${YAMUSIC_ROOT}/Main.qml")
        set(qml_alias "Main.qml")
    else()
        file(RELATIVE_PATH qml_alias "${YAMUSIC_QML_ROOT}" "${qml_file}")
    endif()
    set_source_files_properties(
            "${qml_file}"
            PROPERTIES
            QT_RESOURCE_ALIAS
            "${qml_alias}"
    )
endforeach()

# Singleton-метка — единственное свойство, которое цикл не задаёт.
set_source_files_properties(
        "${YAMUSIC_QML_ROOT}/Theme/AppTheme.qml"
        PROPERTIES
        QT_QML_SINGLETON_TYPE TRUE
)

# =============================================================
# CSV resource
# =============================================================

set(
        YAMUSIC_GENRE_PLAYLISTS_CSV
        "${YAMUSIC_DATA_ROOT}/genre_playlists.csv"
)

set_source_files_properties(
        "${YAMUSIC_GENRE_PLAYLISTS_CSV}"
        PROPERTIES
        QT_RESOURCE_ALIAS
        "genre_playlists.csv"
)

# =============================================================
# QML module
# =============================================================

qt_add_qml_module(
        appYaMusic

        URI
        YaMusic

        VERSION
        1.0

        RESOURCE_PREFIX
        "/qt/qml"

        RESOURCES
        "${YAMUSIC_GENRE_PLAYLISTS_CSV}"
        "${YAMUSIC_ICON_SVG}"
        "${YAMUSIC_TRAY_ICON_SVG}"
        "${YAMUSIC_TRAY_ICON_COLOR_SVG}"

        QML_FILES
        ${YAMUSIC_QML_FILES}
)

# Встроенная страница Web remote: отдаётся сервером из :/web-remote/.
qt_add_resources(
        appYaMusic
        "web_remote_resources"
        PREFIX
        "/web-remote"
        BASE
        "${YAMUSIC_ROOT}/resources/web-remote"
        FILES
        "${YAMUSIC_ROOT}/resources/web-remote/index.html"
        "${YAMUSIC_ROOT}/resources/web-remote/app.js"
        "${YAMUSIC_ROOT}/resources/web-remote/style.css"
)

# =============================================================
# Output name
# =============================================================

if(UNIX AND NOT APPLE)

    set(
            YAMUSIC_OUTPUT_NAME
            "yamusic"
    )

else()

    set(
            YAMUSIC_OUTPUT_NAME
            "YaMusic"
    )

endif()

# =============================================================
# Target properties
# =============================================================

set_target_properties(
        appYaMusic
        PROPERTIES

        OUTPUT_NAME
        "${YAMUSIC_OUTPUT_NAME}"

        MACOSX_BUNDLE
        TRUE

        MACOSX_BUNDLE_BUNDLE_NAME
        "YaMusic"

        MACOSX_BUNDLE_BUNDLE_VERSION
        "${PROJECT_VERSION}"

        MACOSX_BUNDLE_SHORT_VERSION_STRING
        "${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}"

        MACOSX_BUNDLE_GUI_IDENTIFIER
        "ru.yandex.yamusic"

        WIN32_EXECUTABLE
        TRUE
)

# =============================================================
# macOS bundle icon
# =============================================================

if(APPLE AND EXISTS "${YAMUSIC_ICON_ICNS}")

    set_target_properties(
            appYaMusic
            PROPERTIES

            MACOSX_BUNDLE_ICON_FILE
            "YaMusic.icns"
    )

endif()

# =============================================================
# Libraries
# =============================================================

target_link_libraries(
        appYaMusic
        PRIVATE

        Qt6::Quick
        Qt6::Gui
        Qt6::Network
        Qt6::Multimedia
        # Иконка трея — SVG из ресурсов, её рисует плагин imageformats/qsvg.
        # Явная зависимость нужна, чтобы windeployqt/macdeployqt/linuxdeploy
        # положили QtSvg и этот плагин в поставку, иначе в трее пусто.
        Qt6::Svg

        TagLib::TagLib

        # Системное хранилище секретов (libsecret на Linux), если найдено.
        yamusic_secret_backend
)

# =============================================================
# Platform-specific libraries
# =============================================================

if(APPLE)

    target_link_libraries(
            appYaMusic
            PRIVATE
            "-framework MediaPlayer"
            "-framework Cocoa"
            # Глобальные горячие клавиши: Carbon RegisterEventHotKey.
            "-framework Carbon"
            # Уведомления о смене трека: UNUserNotificationCenter.
            "-framework UserNotifications"
            # Keychain: SecretStore хранит токен и пароль прокси.
            "-framework Security"
    )


endif()

if(UNIX AND NOT APPLE)

    target_sources(
            appYaMusic
            PRIVATE
            src/Core/DesktopColorSchemeLinux.cpp
    )

    target_link_libraries(
            appYaMusic
            PRIVATE
            Qt6::DBus
    )

    if(X11_FOUND)
        target_compile_definitions(
                appYaMusic
                PRIVATE
                YAMUSIC_HAS_X11=1
        )

        target_include_directories(
                appYaMusic
                PRIVATE
                ${X11_INCLUDE_DIR}
        )

        target_link_libraries(
                appYaMusic
                PRIVATE
                ${X11_LIBRARIES}
        )
    endif()

    # Включает реализацию трея через StatusNotifierItem и DBusMenu.
    target_compile_definitions(
            appYaMusic
            PRIVATE
            YAMUSIC_TRAY_DBUS=1
    )

endif()

if(WIN32)

    # DPAPI: SecretStore шифрует токен и пароль прокси ключом пользователя.
    target_link_libraries(
            appYaMusic
            PRIVATE
            crypt32
            shell32
    )

endif()

# =============================================================
# Install target
# =============================================================

set(
        YAMUSIC_RUNTIME_DESTINATION
        bin
)

if(WIN32)

    # windeployqt копирует только Qt: сторонние DLL (tag.dll из TagLib и его
    # zlib — z.dll) в portable-сборку не попадают, и приложение на чистой
    # машине не стартует. Ставим их вместе с exe, разрешая зависимости по
    # каталогу сборки (там CMake уже разложил DLL) и по bin из vcpkg.
    set(
            YAMUSIC_RUNTIME_DEPENDENCY_DIRS
            "$<TARGET_FILE_DIR:appYaMusic>"
    )

    if(TagLib_RUNTIME_DIR)
        list(APPEND YAMUSIC_RUNTIME_DEPENDENCY_DIRS "${TagLib_RUNTIME_DIR}")
    endif()

    install(
            TARGETS
            appYaMusic

            RUNTIME_DEPENDENCIES
            DIRECTORIES
            ${YAMUSIC_RUNTIME_DEPENDENCY_DIRS}
            PRE_EXCLUDE_REGEXES
            "api-ms-"
            "ext-ms-"
            ".*[Qq][Tt]6.*\\.dll"
            POST_EXCLUDE_REGEXES
            ".*[Ss]ystem32[/\\\\].*"
            ".*[Ww][Ii][Nn][Dd][Oo][Ww][Ss][/\\\\][Ss][Yy][Ss][Ww][Oo][Ww]64[/\\\\].*"

            RUNTIME
            DESTINATION
            "${YAMUSIC_RUNTIME_DESTINATION}"
    )

else()

    install(
            TARGETS
            appYaMusic

            BUNDLE
            DESTINATION
            .

            RUNTIME
            DESTINATION
            "${YAMUSIC_RUNTIME_DESTINATION}"
    )

endif()

# =============================================================
# Linux desktop entry and icon
# =============================================================

if(UNIX AND NOT APPLE)

    set(
            YAMUSIC_DESKTOP_FILE
            "${CMAKE_CURRENT_BINARY_DIR}/YaMusic.desktop"
    )

    file(
            WRITE
            "${YAMUSIC_DESKTOP_FILE}"

            "[Desktop Entry]\n"
            "Type=Application\n"
            "Name=YaMusic\n"
            "Comment=Yandex Music desktop client\n"
            "Exec=yamusic\n"
            "Icon=yamusic\n"
            "Terminal=false\n"
            "Categories=AudioVideo;Audio;Music;\n"
    )

    install(
            FILES
            "${YAMUSIC_DESKTOP_FILE}"

            DESTINATION
            share/applications
    )

    # =========================================================
    # Linux icon
    # =========================================================

    if(EXISTS "${YAMUSIC_ICON_SVG}")

        install(
                FILES
                "${YAMUSIC_ICON_SVG}"

                DESTINATION
                share/icons/hicolor/scalable/apps

                RENAME
                yamusic.svg
        )

    endif()

endif()

# =============================================================
# Qt deployment
#
# Qt libraries, plugins and QML modules are copied into
# the installation tree so the user does not need Qt installed.
# =============================================================

# OFF — для пакетов, где Qt даёт окружение сборки (NixOS: префикс установки
# в read-only /nix/store, плагины и QML-импорты приходят из wrapQtAppsHook).
option(
        BUILD_WITH_QT_DEPLOYMENT
        "Копировать Qt в каталог установки (библиотеки, плагины, QML)"
        ON
)

if(UNIX AND NOT APPLE AND BUILD_WITH_QT_DEPLOYMENT)
  # Linux: свой deploy-скрипт вместо qt_generate_deploy_qml_app_script.
  # Пропускаем установку переводов. В CI (Qt 6.9.0) опций
  # EXCLUDE_PLUGIN_TYPES/EXCLUDE_PLUGINS нет, а qt6ct-плагин туда не входит,
  # поэтому генерируем опцию исключения только если qt6ct реально установлен
  # в этом окружении (иначе локальный плагин бандлится и падает на RPATH).
  # Тип "styles" исключаем только тогда, когда в системе реально установлен
  # breeze6.so: у него нет ни RPATH, ни RUNPATH, поэтому deployqt падает на
  # file(RPATH_SET) при копировании. Если breeze в системе нет — исключение
  # не применяется и styles бандлится как обычно. Аналогично для platformthemes
  # с qt6ct. Так правки применяются только там, где есть проблема.
  set(YAMUSIC_EXCLUDE_PLUGIN_TYPES "")

  find_file(YAMUSIC_BREEZE_PLUGIN
          breeze6.so
          HINTS
          "${CMAKE_PREFIX_PATH}/lib/qt6/plugins/styles"
          "/usr/lib/qt6/plugins/styles"
          "/usr/lib/x86_64-linux-gnu/qt6/plugins/styles"
          "/usr/local/qt6/plugins/styles"
  )

  if(YAMUSIC_BREEZE_PLUGIN)
      list(APPEND YAMUSIC_EXCLUDE_PLUGIN_TYPES "styles")
      message(STATUS "YaMusic: найден ${YAMUSIC_BREEZE_PLUGIN}, исключаю тип 'styles'")
  endif()

  find_file(YAMUSIC_QT6CT_PLUGIN
          libqt6ct.so
          HINTS
          "${CMAKE_PREFIX_PATH}/lib/qt6/plugins/platformthemes"
          "/usr/lib/qt6/plugins/platformthemes"
          "/usr/lib/x86_64-linux-gnu/qt6/plugins/platformthemes"
          "/usr/local/qt6/plugins/platformthemes"
  )

  if(YAMUSIC_QT6CT_PLUGIN)
      list(APPEND YAMUSIC_EXCLUDE_PLUGIN_TYPES "platformthemes")
      message(STATUS "YaMusic: найден ${YAMUSIC_QT6CT_PLUGIN}, исключаю тип 'platformthemes'")
  endif()

  list(REMOVE_DUPLICATES YAMUSIC_EXCLUDE_PLUGIN_TYPES)

  if(YAMUSIC_EXCLUDE_PLUGIN_TYPES)
      set(YAMUSIC_EXCLUDE_TYPES_ARG "EXCLUDE_PLUGIN_TYPES \"${YAMUSIC_EXCLUDE_PLUGIN_TYPES}\"")
  endif()

  set(YAMUSIC_DEPLOY_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/deploy_qml_app_manual.cmake")

  file(
          WRITE
          "${YAMUSIC_DEPLOY_SCRIPT}"

      "include(\"${CMAKE_CURRENT_BINARY_DIR}/.qt/QtDeploySupport.cmake\")\n"
      "include(\"\${CMAKE_CURRENT_LIST_DIR}/appYaMusic-plugins.cmake\" OPTIONAL)\n"
      "set(__QT_DEPLOY_I18N_CATALOGS \"qtbase;qtdeclarative;qtmultimedia\")\n"
      "qt6_deploy_qml_imports(TARGET appYaMusic PLUGINS_FOUND plugins_found)\n"
      "qt6_deploy_runtime_dependencies(\n"
      "    EXECUTABLE \"${CMAKE_CURRENT_BINARY_DIR}/yamusic\"\n"
      "    ADDITIONAL_MODULES \${plugins_found}\n"
      "    GENERATE_QT_CONF\n"
      "    NO_TRANSLATIONS\n"
      "    ${YAMUSIC_EXCLUDE_TYPES_ARG}\n"
      ")\n"
  )

  install(
          SCRIPT
          "${YAMUSIC_DEPLOY_SCRIPT}"
  )
elseif(BUILD_WITH_QT_DEPLOYMENT)
  # Windows / macOS: штатный скрипт (сам выбирает windeployqt/macdeployqt
  # с правильными путями и расширением исполняемого файла).
  qt_generate_deploy_qml_app_script(
          TARGET
          appYaMusic

          OUTPUT_SCRIPT
          deploy_script

          NO_UNSUPPORTED_PLATFORM_ERROR
  )
  install(
          SCRIPT
          "${deploy_script}"
  )
endif()

# =============================================================
# Tests
#
# Запуск: ctest --test-dir build
# =============================================================

enable_testing()

find_package(
        Qt6 6.9
        REQUIRED COMPONENTS
        Test
)

qt_add_executable(
        tst_track_cache
        tests/tst_track_cache.cpp
        src/Player/TrackCache.cpp
)

set_target_properties(
        tst_track_cache
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_track_cache
        PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(
        NAME track_cache
        COMMAND tst_track_cache
)

qt_add_executable(
        tst_crossfade
        tests/tst_crossfade.cpp
)

set_target_properties(
        tst_crossfade
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_crossfade
        PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(
        NAME crossfade
        COMMAND tst_crossfade
)

qt_add_executable(
        tst_memory_cache
        tests/tst_memory_cache.cpp
)

set_target_properties(
        tst_memory_cache
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_memory_cache
        PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(
        NAME memory_cache
        COMMAND tst_memory_cache
)

qt_add_executable(
        tst_wave_settings
        tests/tst_wave_settings.cpp
        src/Core/WaveSettingsController.cpp
)

set_target_properties(
        tst_wave_settings
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_wave_settings
        PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(
        NAME wave_settings
        COMMAND tst_wave_settings
)

qt_add_executable(
        tst_playlist_link
        tests/tst_playlist_link.cpp
        src/Yandex/Personal/PlaylistLink.cpp
)

set_target_properties(
        tst_playlist_link
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_playlist_link
        PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(
        NAME playlist_link
        COMMAND tst_playlist_link
)

qt_add_executable(
        tst_gapless_policy
        tests/tst_gapless_policy.cpp
)

set_target_properties(
        tst_gapless_policy
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_gapless_policy
        PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(
        NAME gapless_policy
        COMMAND tst_gapless_policy
)

qt_add_executable(
        tst_crash_report
        tests/tst_crash_report.cpp
        src/Crash/CrashHandler.cpp
        src/Core/CrashReporter.cpp
)

set_target_properties(
        tst_crash_report
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_crash_report
        PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Test
)

add_test(
        NAME crash_report
        COMMAND tst_crash_report
)

qt_add_executable(
        tst_genius_lyrics
        tests/tst_genius_lyrics.cpp
        src/Yandex/Catalog/GeniusLyrics.cpp
)

set_target_properties(
        tst_genius_lyrics
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_genius_lyrics
        PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(
        NAME genius_lyrics
        COMMAND tst_genius_lyrics
)

qt_add_executable(
        tst_import_link
        tests/tst_import_link.cpp
        src/Import/ImportPlaylistLink.cpp
)

set_target_properties(
        tst_import_link
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_import_link
        PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(
        NAME import_link
        COMMAND tst_import_link
)

qt_add_executable(
        tst_import_parsers
        tests/tst_import_parsers.cpp
        src/Import/ImportPageParser.cpp
)

set_target_properties(
        tst_import_parsers
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_compile_definitions(
        tst_import_parsers
        PRIVATE
        YAMUSIC_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures"
)

target_link_libraries(
        tst_import_parsers
        PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(
        NAME import_parsers
        COMMAND tst_import_parsers
)

qt_add_executable(
        tst_track_matcher
        tests/tst_track_matcher.cpp
        src/Import/TrackSimilarity.cpp
        src/Models/Track.cpp
)

set_target_properties(
        tst_track_matcher
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_track_matcher
        PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(
        NAME track_matcher
        COMMAND tst_track_matcher
)

qt_add_executable(
        tst_network_proxy
        tests/tst_network_proxy.cpp
        src/Core/NetworkProxyController.cpp
        src/Security/SecretStore.cpp
)

set_target_properties(
        tst_network_proxy
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_network_proxy
        PRIVATE
        Qt6::Core
        Qt6::Network
        Qt6::Test
)

add_test(
        NAME network_proxy
        COMMAND tst_network_proxy
)

qt_add_executable(
        tst_podcast_library
        tests/tst_podcast_library.cpp
        src/Core/PodcastsController.cpp
        src/Yandex/Personal/PodcastLibraryParser.cpp
        src/Yandex/Parsers.cpp
        src/Yandex/YandexServiceBase.cpp
        src/Yandex/YandexClient.cpp
        src/Yandex/YandexClient+Account.cpp
        src/Yandex/YandexClient+Search.cpp
        src/Yandex/YandexClient+Tracks.cpp
        src/Network/ApiError.cpp
        src/Network/RetryingReply.cpp
        src/Yandex/AccountParser.cpp
        src/Yandex/Catalog/SearchParser.cpp
        src/Yandex/Auth/YandexAuth.cpp
        src/Yandex/Auth/YandexTokenStorage.cpp
        src/Security/SecretStore.cpp
)

set_target_properties(
        tst_podcast_library
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_podcast_library
        PRIVATE
        Qt6::Core
        Qt6::Network
        Qt6::Test
)

add_test(
        NAME podcast_library
        COMMAND tst_podcast_library
)

qt_add_executable(
        tst_queue_restore
        tests/tst_queue_restore.cpp
        src/Queue/QueueService.cpp
)

set_target_properties(
        tst_queue_restore
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_queue_restore
        PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(
        NAME queue_restore
        COMMAND tst_queue_restore
)

qt_add_executable(
        tst_landing_blocks
        tests/tst_landing_blocks.cpp
        src/Yandex/Personal/LandingBlocks.cpp
        src/Yandex/Parsers.cpp
)

set_target_properties(
        tst_landing_blocks
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_landing_blocks
        PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(
        NAME landing_blocks
        COMMAND tst_landing_blocks
)

qt_add_executable(
        tst_parsers
        tests/tst_parsers.cpp
        src/Yandex/Parsers.cpp
)

set_target_properties(
        tst_parsers
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_parsers
        PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(
        NAME parsers
        COMMAND tst_parsers
)

qt_add_executable(
        tst_personal_playlists_model
        tests/tst_personal_playlists_model.cpp
        src/Models/Personal/PersonalPlaylistsModel.cpp
)

set_target_properties(
        tst_personal_playlists_model
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_personal_playlists_model
        PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(
        NAME personal_playlists_model
        COMMAND tst_personal_playlists_model
)

qt_add_executable(
        tst_tray_icon
        tests/tst_tray_icon.cpp
)

set_target_properties(
        tst_tray_icon
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_compile_definitions(
        tst_tray_icon
        PRIVATE
        YAMUSIC_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
)

target_link_libraries(
        tst_tray_icon
        PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Qml
        Qt6::Quick
        Qt6::Test
)

add_test(
        NAME tray_icon
        COMMAND tst_tray_icon
)

find_program(
        QMLLINT_EXECUTABLE
        NAMES qmllint
        HINTS
        "${QT6_INSTALL_PREFIX}/bin"
        "${QT_HOST_PATH}/bin"
)

if(QMLLINT_EXECUTABLE)

    add_test(
            NAME qml_lint
            COMMAND
            "${CMAKE_COMMAND}"
            "-DQMLLINT=${QMLLINT_EXECUTABLE}"
            "-DQT_QML_DIR=${QT6_INSTALL_PREFIX}/qml"
            "-DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
            "-DBUILD_DIR=${CMAKE_CURRENT_BINARY_DIR}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/QmlLint.cmake"
    )

endif()

qt_add_executable(
        tst_pins_parser
        tests/tst_pins_parser.cpp
        src/Yandex/Personal/PinsParser.cpp
)

set_target_properties(
        tst_pins_parser
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_pins_parser
        PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(
        NAME pins_parser
        COMMAND tst_pins_parser
)

qt_add_executable(
        tst_crossfade_policy
        tests/tst_crossfade_policy.cpp
)

set_target_properties(
        tst_crossfade_policy
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_crossfade_policy
        PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(
        NAME crossfade_policy
        COMMAND tst_crossfade_policy
)

qt_add_executable(
        tst_audio_output_policy
        tests/tst_audio_output_policy.cpp
)

set_target_properties(
        tst_audio_output_policy
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_audio_output_policy
        PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(
        NAME audio_output_policy
        COMMAND tst_audio_output_policy
)

qt_add_executable(
        tst_lyrics_parser
        tests/tst_lyrics_parser.cpp
        src/Yandex/Catalog/LyricsParser.cpp
)

set_target_properties(
        tst_lyrics_parser
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_lyrics_parser
        PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(
        NAME lyrics_parser
        COMMAND tst_lyrics_parser
)

qt_add_executable(
        tst_playback_reporter
        tests/tst_playback_reporter.cpp
        src/Playback/PlaybackReporter.cpp
)

set_target_properties(
        tst_playback_reporter
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_playback_reporter
        PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(
        NAME playback_reporter
        COMMAND tst_playback_reporter
)

qt_add_executable(
        tst_retrying_reply
        tests/tst_retrying_reply.cpp
        src/Network/RetryingReply.cpp
)

set_target_properties(
        tst_retrying_reply
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_retrying_reply
        PRIVATE
        Qt6::Core
        Qt6::Network
        Qt6::Test
)

add_test(
        NAME retrying_reply
        COMMAND tst_retrying_reply
)

qt_add_executable(
        tst_api_errors
        tests/tst_api_errors.cpp
        src/Network/ApiError.cpp
)

set_target_properties(
        tst_api_errors
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_api_errors
        PRIVATE
        Qt6::Core
        Qt6::Network
        Qt6::Test
)

add_test(
        NAME api_errors
        COMMAND tst_api_errors
)

qt_add_executable(
        tst_secret_store
        tests/tst_secret_store.cpp
        src/Security/SecretStore.cpp
)

set_target_properties(
        tst_secret_store
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_secret_store
        PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(
        NAME secret_store
        COMMAND tst_secret_store
)

qt_add_executable(
        tst_update_assets
        tests/tst_update_assets.cpp
        src/Update/UpdateAssets.cpp
)

set_target_properties(
        tst_update_assets
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_update_assets
        PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(
        NAME update_assets
        COMMAND tst_update_assets
)

qt_add_executable(
        tst_url_security
        tests/tst_url_security.cpp
        src/Yandex/YandexClient.cpp
        src/Network/RetryingReply.cpp
        src/Ynison/YnisonClient.cpp
        src/Ynison/WebSocketClient.cpp
)

set_target_properties(
        tst_url_security
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_url_security
        PRIVATE
        Qt6::Core
        Qt6::Network
        Qt6::Test
)

add_test(
        NAME url_security
        COMMAND tst_url_security
)

qt_add_executable(
        tst_sleep_timer
        tests/tst_sleep_timer.cpp
        src/Core/SleepTimerController.cpp
)

set_target_properties(
        tst_sleep_timer
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_sleep_timer
        PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(
        NAME sleep_timer
        COMMAND tst_sleep_timer
)

qt_add_executable(
        tst_theme
        tests/tst_theme.cpp
        src/Core/ThemeController.cpp
        src/Core/DesktopColorScheme.cpp
)

set_target_properties(
        tst_theme
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_theme
        PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Test
)

if(UNIX AND NOT APPLE)
    target_sources(
            tst_theme
            PRIVATE
            src/Core/DesktopColorSchemeLinux.cpp
    )

    target_link_libraries(
            tst_theme
            PRIVATE
            Qt6::DBus
    )
endif()

add_test(
        NAME theme
        COMMAND tst_theme
)

qt_add_executable(
        tst_single_instance
        tests/tst_single_instance.cpp
        src/Core/SingleInstanceGuard.cpp
)

set_target_properties(
        tst_single_instance
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_single_instance
        PRIVATE
        Qt6::Core
        Qt6::Network
        Qt6::Test
)

add_test(
        NAME single_instance
        COMMAND tst_single_instance
)

qt_add_executable(
        tst_os_integration
        tests/tst_os_integration.cpp
        src/Core/AppSettingsController.cpp
)

if(APPLE)
    target_sources(
            tst_os_integration
            PRIVATE
            src/Integration/AutostartMac.mm
    )
elseif(UNIX)
    target_sources(
            tst_os_integration
            PRIVATE
            src/Integration/Autostart.cpp
    )
endif()

set_target_properties(
        tst_os_integration
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_os_integration
        PRIVATE
        Qt6::Core
        Qt6::Test
)

if(APPLE)
    target_link_libraries(
            tst_os_integration
            PRIVATE
            "-framework Foundation"
    )
endif()

add_test(
        NAME os_integration
        COMMAND tst_os_integration
)

qt_add_executable(
        tst_hotkeys
        tests/tst_hotkeys.cpp
        src/Integration/HotkeysController.cpp
        src/Integration/GlobalHotkeyBackend.cpp
)

if(APPLE)
    target_sources(
            tst_hotkeys
            PRIVATE
            src/Integration/GlobalHotkeyBackendMacOS.cpp
    )
    target_link_libraries(
            tst_hotkeys
            PRIVATE
            "-framework Carbon"
    )
elseif(WIN32)
    target_sources(
            tst_hotkeys
            PRIVATE
            src/Integration/GlobalHotkeyBackendWindows.cpp
    )
elseif(UNIX)
    target_sources(
            tst_hotkeys
            PRIVATE
            src/Integration/GlobalHotkeyBackendLinux.cpp
    )
    if(X11_FOUND)
        target_compile_definitions(
                tst_hotkeys
                PRIVATE
                YAMUSIC_HAS_X11=1
        )
        target_include_directories(
                tst_hotkeys
                PRIVATE
                ${X11_INCLUDE_DIR}
        )
        target_link_libraries(
                tst_hotkeys
                PRIVATE
                ${X11_LIBRARIES}
        )
    endif()
endif()

set_target_properties(
        tst_hotkeys
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_hotkeys
        PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Test
)

add_test(
        NAME hotkeys
        COMMAND tst_hotkeys
)

qt_add_executable(
        tst_track_filter
        tests/tst_track_filter.cpp
        src/Yandex/Catalog/TrackListModelBase.cpp
)

set_target_properties(
        tst_track_filter
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_track_filter
        PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(
        NAME track_filter
        COMMAND tst_track_filter
)

qt_add_executable(
        tst_quiet_mode
        tests/tst_quiet_mode.cpp
        src/Player/PlayerService.cpp
)

set_target_properties(
        tst_quiet_mode
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_quiet_mode
        PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Multimedia
        Qt6::Test
)

add_test(
        NAME quiet_mode
        COMMAND tst_quiet_mode
)

qt_add_executable(
        tst_playback_state
        tests/tst_playback_state.cpp
        src/Playback/PlaybackState.cpp
)

set_target_properties(
        tst_playback_state
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_playback_state
        PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(
        NAME playback_state
        COMMAND tst_playback_state
)

qt_add_executable(
        tst_web_remote
        tests/tst_web_remote.cpp
        src/WebRemote/Key.cpp
        src/WebRemote/Addresses.cpp
        src/WebRemote/Handles.cpp
        src/WebRemote/HttpServer.cpp
        src/WebRemote/QrCode.cpp
        src/WebRemote/RateLimit.cpp
        src/WebRemote/WebRemoteController.cpp
        src/WebRemote/qrcodegen/qrcodegen.cpp
        src/Queue/QueueService.cpp
)

set_target_properties(
        tst_web_remote
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_web_remote
        PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Network
        Qt6::Test
)

qt_add_resources(
        tst_web_remote
        "web_remote_test_resources"
        PREFIX
        "/web-remote"
        BASE
        "${YAMUSIC_ROOT}/resources/web-remote"
        FILES
        "${YAMUSIC_ROOT}/resources/web-remote/index.html"
        "${YAMUSIC_ROOT}/resources/web-remote/app.js"
        "${YAMUSIC_ROOT}/resources/web-remote/style.css"
)

add_test(
        NAME web_remote
        COMMAND tst_web_remote
)

qt_add_executable(
        tst_local_music
        tests/tst_local_music.cpp
        src/Local/LocalScanner.cpp
        src/Local/LocalTracksModel.cpp
        src/Local/LocalMusicController.cpp
        src/Yandex/Catalog/TrackListModelBase.cpp
        src/Playback/PlaybackState.cpp
        src/Playback/PlaybackReporter.cpp
)

set_target_properties(
        tst_local_music
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_local_music
        PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Test
        TagLib::TagLib
)

add_test(
        NAME local_music
        COMMAND tst_local_music
)

qt_add_executable(
        tst_offline
        tests/tst_offline.cpp
        src/Download/DownloadPaths.cpp
        src/Offline/ConnectivityMonitor.cpp
        src/Offline/OutboxService.cpp
)

set_target_properties(
        tst_offline
        PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE
)

target_link_libraries(
        tst_offline
        PRIVATE
        Qt6::Core
        Qt6::Network
        Qt6::Test
)

add_test(
        NAME offline
        COMMAND tst_offline
)

# Тесты, которые линкуют SecretStore.cpp, тоже нуждаются в системном хранилище.
if(APPLE)
    target_link_libraries(
            tst_network_proxy
            PRIVATE
            "-framework Security"
    )
    target_link_libraries(
            tst_podcast_library
            PRIVATE
            "-framework Security"
    )
    target_link_libraries(
            tst_secret_store
            PRIVATE
            "-framework Security"
    )
endif()

# ...в DPAPI на Windows...
if(WIN32)
    target_link_libraries(
            tst_network_proxy
            PRIVATE
            crypt32
    )
    target_link_libraries(
            tst_podcast_library
            PRIVATE
            crypt32
    )
    target_link_libraries(
            tst_secret_store
            PRIVATE
            crypt32
    )
endif()

# ...и в libsecret на Linux.
if(UNIX AND NOT APPLE)
    target_link_libraries(
            tst_network_proxy
            PRIVATE
            yamusic_secret_backend
    )
    target_link_libraries(
            tst_podcast_library
            PRIVATE
            yamusic_secret_backend
    )
    target_link_libraries(
            tst_secret_store
            PRIVATE
            yamusic_secret_backend
    )
endif()
