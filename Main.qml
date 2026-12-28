import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Window
import YaMusic 1.0
import "Layout"
import "Home"
import "Components"
import "Pages"

pragma ComponentBehavior: Bound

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

    // Отдельное имя: в MainLayout есть своё свойство authController, и
    // выражение «authController: authController» ссылается само на себя.
    readonly property var appAuth: authController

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
    readonly property var trayIcon: trayIconLoader.item as AppTrayIcon

    readonly property bool trayAvailable:
        Qt.platform.os === "linux"
            ? trayController.available
            : (window.trayIcon !== null ? window.trayIcon.trayAvailable : false)

    function raiseMainWindow() {
        miniPlayer.hidePlayer()
        playerWindow.hidePlayer()

        if (window.visibility === Window.Minimized) {
            window.showNormal()
        } else {
            window.show()
        }

        window.raise()
        window.requestActivate()

        Qt.callLater(function() {
            window.raise()
            window.requestActivate()
        })
    }

    function toggleWindow() {
        if (window.visible && window.visibility !== Window.Minimized) {
            window.hide()
            return
        }

        raiseMainWindow()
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

        onLoaded: {
            if (item) {
                item.authController = authController
            }
        }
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
            authController: window.appAuth

            onCrashReportsRequested: crashReportsDialog.open()
        }

        NowPlayingBar {
            id: nowPlayingBar

            width: parent.width
            height: 124

            controller: appController

            onExpandedRequested: {
                window.hide()
                playerWindow.showPlayer()
            }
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

        onCloseRequested: {
            window.show()
            window.raise()
            window.requestActivate()
        }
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
    // В режиме Bound содержимое Component не видит ни window, ни appController,
    // поэтому значок грузится по source, значения приходят через Binding,
    // а сигналы — через Connections.
    Loader {
        id: trayIconLoader

        active: Qt.platform.os !== "linux"
        source: active ? "Components/AppTrayIcon.qml" : ""
    }

    Binding {
        target: trayIconLoader.item
        property: "tooltip"
        value: window.trayTooltip
        when: trayIconLoader.item !== null
    }

    Binding {
        target: trayIconLoader.item
        property: "windowVisible"
        value: window.visible
        when: trayIconLoader.item !== null
    }

    Binding {
        target: trayIconLoader.item
        property: "playing"
        value: appController.playing
        when: trayIconLoader.item !== null
    }

    Binding {
        target: trayIconLoader.item
        property: "hasTrack"
        value: appController.currentTrackId !== ""
        when: trayIconLoader.item !== null
    }

    Binding {
        target: trayIconLoader.item
        property: "canSkip"
        value: appController.queueCount > 0
        when: trayIconLoader.item !== null
    }

    Connections {
        target: trayIconLoader.item
        ignoreUnknownSignals: true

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

        function onNotificationClicked() {
            window.raiseMainWindow()
        }
    }
}
