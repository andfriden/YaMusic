import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Window
import Qt.labs.platform as Platform
import YaMusic 1.0

import "Layout"
import "Home"
import "Components"
import "Pages"

ApplicationWindow {
    id: window

    width: 1440
    height: 900
    minimumWidth: 1100
    minimumHeight: 720
    visible: true
    title: qsTr("YaMusic")
    color: AppTheme.background

    // int вместо двух bool, чтобы исключить противоречивые
    // комбинации (открыты оба оверлея сразу)
    readonly property int overlayNone: 0
    readonly property int overlayNowPlaying: 1
    readonly property int overlayLyrics: 2

    property int activeOverlay: overlayNone

    // При включённой настройке крестик прячет окно, а не завершает
    // приложение: выход остаётся пунктом меню иконки в трее. quitting
    // нужен, чтобы этот же крестик не мешал реальному выходу.
    property bool quitting: false

    readonly property string trayTooltip: {
        const title = appController.currentTrackTitle

        if (!title)
            return qsTr("YaMusic")

        const artist = appController.currentTrackArtist
        const text = artist ? artist + " — " + title : title

        return text.length > 64 ? text.substring(0, 63) + "…" : text
    }

    // На Linux трей рисует StatusNotifierItem из TrayController: GNOME без
    // расширения AppIndicator не показывает XEmbed-иконки. SystemTrayIcon
    // на Linux не создаётся вовсе, на остальных платформах — он.
    readonly property bool trayAvailable:
        Qt.platform.os === "linux"
            ? trayController.available
            : (trayIconLoader.item ? trayIconLoader.item.available : false)

    function toggleWindow() {
        if (window.visible && window.visibility !== Window.Minimized) {
            window.hide()
            return
        }

        miniPlayer.hidePlayer()
        playerWindow.hidePlayer()
        window.show()
        window.raise()
        window.requestActivate()
    }

    onClosing: function(close) {
        if (window.quitting || !appController.closeToTray || !window.trayAvailable)
            return

        close.accepted = false
        window.hide()
    }

    // Состояние, из которого TrayController собирает меню SNI.
    Binding { target: trayController; property: "windowVisible"; value: window.visible }
    Binding { target: trayController; property: "playing"; value: appController.playing }
    Binding {
        target: trayController
        property: "hasTrack"
        value: appController.currentTrackId !== ""
    }
    Binding { target: trayController; property: "canSkip"; value: appController.queueCount > 0 }
    Binding { target: trayController; property: "tooltip"; value: window.trayTooltip }

    Connections {
        target: trayController

        function onToggleWindowRequested() {
            window.toggleWindow()
        }

        function onPlayPauseRequested() {
            if (appController.playing)
                appController.pause()
            else
                appController.play()
        }

        function onNextRequested() {
            appController.next()
        }

        function onPreviousRequested() {
            appController.previous()
        }

        function onQuitRequested() {
            window.quitting = true
            Qt.quit()
        }
    }

    Connections {
        target: appController.themeController

        function onDarkThemeChanged() {
            AppTheme.dark = appController.themeController.darkTheme
        }
    }

    Component.onCompleted: {
        AppTheme.dark = appController.themeController.darkTheme
    }

    // Только когда не авторизован
    Loader {
        anchors.fill: parent

        active: !authController.authenticated
        source: active ? "Pages/LoginPage.qml" : ""
    }

    Column {
        anchors.fill: parent
        spacing: 0

        visible: authController.authenticated &&
            window.activeOverlay === window.overlayNone

        MainLayout {
            width: parent.width
            height: parent.height - nowPlayingBar.height

            controller: appController
            authController: authController

            onCrashReportsRequested: crashReportsDialog.open()
        }

        NowPlayingBar {
            id: nowPlayingBar

            width: parent.width
            height: 124

            controller: appController

            onExpandedRequested: playerWindow.showPlayer()
            onLyricsRequested: {
                appController.lyricsController.loadLyrics()
                window.activeOverlay = window.overlayLyrics
            }
            onMiniPlayerRequested: {
                window.hide()
                miniPlayer.showPlayer()
            }
        }
    }

    // Тексты песен остаются оверлеем в основном окне
    LyricsView {
        anchors.fill: parent

        visible: authController.authenticated &&
            window.activeOverlay === window.overlayLyrics

        controller: appController

        onClosed: window.activeOverlay = window.overlayNone
    }

    // Мини-плеер как отдельное окно поверх других окон.
    MiniPlayer {
        id: miniPlayer

        controller: appController

        onExpandedRequested: {
            miniPlayer.hidePlayer()
            window.show()
        }
        onExpandRequested: {
            miniPlayer.hidePlayer()
            window.show()
        }
        onCloseRequested: {
            miniPlayer.hidePlayer()
            window.show()
            playerWindow.hidePlayer()
        }
    }

    PlayerWindow {
        id: playerWindow

        controller: appController
    }

    // Отчёты о падениях: диалог живёт в окне, а не в топбаре, — тогда он
    // открывается после падения и до входа в аккаунт тоже.
    CrashReportsDialog {
        id: crashReportsDialog

        controller: appController
    }

    // Иконка в системном трее: окно можно скрыть, а управление плеером
    // остаётся доступным из меню. На Linux SystemTrayIcon не создаём вовсе:
    // там иконку рисует StatusNotifierItem из TrayController (LinuxTray).
    // Плагин темы KDE обслуживает SystemTrayIcon через KStatusNotifierItem,
    // а тот внутри создаёт QMenu — QWidget, и в QGuiApplication это фатально:
    // «QWidget: Cannot create a QWidget without QApplication».
    Loader {
        id: trayIconLoader

        active: Qt.platform.os !== "linux"
        sourceComponent: systemTrayComponent
    }

    Component {
        id: systemTrayComponent

        Platform.SystemTrayIcon {
            visible: true

            // На macOS монохромная иконка объявляется mask: система рисует
            // её как template и перекрашивает под светлую или тёмную панель.
            // На Windows template нет, поэтому берём цветной вариант.
            icon.source: Qt.platform.os === "osx"
                ? "qrc:/qt/qml/YaMusic/assets/tray-icon.svg"
                : "qrc:/qt/qml/YaMusic/assets/tray-icon-color.svg"
            icon.mask: Qt.platform.os === "osx"

            tooltip: window.trayTooltip

            menu: Platform.Menu {
                Platform.MenuItem {
                    text: window.visible ? qsTr("Скрыть окно") : qsTr("Показать окно")
                    onTriggered: window.toggleWindow()
                }

                Platform.MenuItem {
                    separator: true
                }

                Platform.MenuItem {
                    text: appController.playing ? qsTr("Пауза") : qsTr("Воспроизвести")
                    enabled: appController.currentTrackId !== ""
                    onTriggered: {
                        if (appController.playing)
                            appController.pause()
                        else
                            appController.play()
                    }
                }

                Platform.MenuItem {
                    text: qsTr("Следующий трек")
                    enabled: appController.queueCount > 0
                    onTriggered: appController.next()
                }

                Platform.MenuItem {
                    text: qsTr("Предыдущий трек")
                    enabled: appController.queueCount > 0
                    onTriggered: appController.previous()
                }

                Platform.MenuItem {
                    separator: true
                }

                Platform.MenuItem {
                    text: qsTr("Выход")
                    onTriggered: {
                        window.quitting = true
                        Qt.quit()
                    }
                }
            }

            // На Windows клик по иконке переключает окно,
            // на macOS клик открывает меню.
            onActivated: function(reason) {
                if (reason === Platform.SystemTrayIcon.Trigger)
                    window.toggleWindow()
            }
        }
    }
}