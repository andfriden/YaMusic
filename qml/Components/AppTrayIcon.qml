import QtQuick
import Qt.labs.platform as Platform

pragma ComponentBehavior: Bound

// Значок приложения в системном трее и его меню. Вынесен отдельным
// компонентом, чтобы Main.qml не держал платформенные детали, а тест
// мог проверить видимость и иконку без запуска всего приложения.
Item {
    id: root

    property string tooltip: ""
    property bool windowVisible: false
    property bool playing: false
    property bool hasTrack: false
    property bool canSkip: false

    readonly property bool trayAvailable: tray.available
    readonly property bool trayVisible: tray.visible
    readonly property url trayIconSource: tray.icon.source
    readonly property bool trayIconMask: tray.icon.mask
    readonly property string trayTooltip: tray.tooltip

    signal toggleWindowRequested()
    signal playPauseRequested()
    signal nextRequested()
    signal previousRequested()
    signal quitRequested()
    signal notificationClicked()

    Platform.SystemTrayIcon {
        id: tray

        visible: true

        // На macOS монохромная иконка объявляется mask: система рисует
        // её как template и перекрашивает под светлую или тёмную панель.
        // На Windows template нет, поэтому берём цветной вариант.
        icon.source: Qt.platform.os === "osx"
            ? "qrc:/qt/qml/YaMusic/assets/tray-icon.svg"
            : "qrc:/qt/qml/YaMusic/assets/tray-icon-color.svg"
        icon.mask: Qt.platform.os === "osx"

        tooltip: root.tooltip

        menu: Platform.Menu {
            Platform.MenuItem {
                text: root.windowVisible ? qsTr("Скрыть окно") : qsTr("Показать окно")
                onTriggered: root.toggleWindowRequested()
            }

            Platform.MenuItem {
                separator: true
            }

            Platform.MenuItem {
                text: root.playing ? qsTr("Пауза") : qsTr("Воспроизвести")
                enabled: root.hasTrack
                onTriggered: root.playPauseRequested()
            }

            Platform.MenuItem {
                text: qsTr("Следующий трек")
                enabled: root.canSkip
                onTriggered: root.nextRequested()
            }

            Platform.MenuItem {
                text: qsTr("Предыдущий трек")
                enabled: root.canSkip
                onTriggered: root.previousRequested()
            }

            Platform.MenuItem {
                separator: true
            }

            Platform.MenuItem {
                text: qsTr("Выход")
                onTriggered: root.quitRequested()
            }
        }

        // На Windows клик по иконке переключает окно,
        // на macOS клик открывает меню.
        onActivated: function(reason) {
            if (reason === Platform.SystemTrayIcon.Trigger)
                root.toggleWindowRequested()
        }

        onMessageClicked: root.notificationClicked()
    }
}
