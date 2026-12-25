import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import YaMusic 1.0

pragma ComponentBehavior: Bound

Item {
    id: root

    property var controller
    property var authController
    property string currentSection: "home"
    property bool canGoBack: false

    signal backRequested()
    signal crashReportsRequested()

    readonly property int barHeight: 68

    // Состояние апдейтера для пункта настроек: контроллер может быть не
    // создан, поэтому все обращения к нему идут через эту проверку.
    readonly property var updateController:
        root.controller !== null && root.controller !== undefined &&
        root.controller.updateController !== undefined
            ? root.controller.updateController
            : null

    readonly property bool autoUpdateCheck:
        root.updateController !== null && root.updateController.autoCheckEnabled

    readonly property string updateBadge:
        root.updateController !== null && root.updateController.updateAvailable
            ? "Доступна версия " + root.updateController.latestVersion
            : ""

    // Состояние предзагрузки: сколько треков уже готово и сколько места
    // занял кэш.
    readonly property var preloadController:
        root.controller !== null && root.controller !== undefined &&
        root.controller.preloadController !== undefined
            ? root.controller.preloadController
            : null

    readonly property bool preloadEnabled:
        root.preloadController !== null && root.preloadController.enabled

    readonly property string cacheUsage:
        root.preloadController !== null
            ? root.preloadController.usedMb.toFixed(0) + " МБ из " +
              root.preloadController.limitMb + " МБ"
            : ""

    readonly property string preloadReady:
        root.preloadController !== null && root.preloadController.windowCount > 0
            ? "Готово " + root.preloadController.readyCount + " из " +
              root.preloadController.windowCount
            : ""

    // Отчёты о падениях: сколько их накопилось, видно сразу.
    readonly property var crashReporter:
        root.controller !== null && root.controller !== undefined &&
        root.controller.crashReporter !== undefined
            ? root.controller.crashReporter
            : null

    readonly property string crashReportLabel:
        root.crashReporter !== null && root.crashReporter.reportCount > 0
            ? "Отчёты о падениях: " + root.crashReporter.reportCount
            : "Отчёты о падениях"

    // Настройки воспроизведения: сейчас это перекрёстное затухание.
    readonly property var playbackSettings:
        root.controller !== null && root.controller !== undefined &&
        root.controller.playbackSettingsController !== undefined
            ? root.controller.playbackSettingsController
            : null

    readonly property int crossfadeSeconds:
        root.playbackSettings !== null ? root.playbackSettings.crossfadeSeconds : 0

    // Состояние сети: в офлайне сверху видно, что доступно только скачанное.
    readonly property var connectivity:
        root.controller !== null && root.controller !== undefined &&
        root.controller.connectivity !== undefined
            ? root.controller.connectivity
            : null

    readonly property bool offline:
        root.connectivity !== null && root.connectivity.online === false

    readonly property int pendingOutboxCount:
        root.controller !== null && root.controller !== undefined &&
        root.controller.outbox !== undefined
            ? Number(root.controller.outbox.pendingCount)
            : 0

    implicitHeight: root.barHeight

    Rectangle {
        anchors.fill: parent
        color: AppTheme.backgroundPrimary
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 28
        anchors.rightMargin: 28

        spacing: 8

        Item {
            id: backArea

            Layout.preferredWidth: root.canGoBack ? 40 : 0
            Layout.preferredHeight: 36

            visible: root.canGoBack

            Rectangle {
                anchors.fill: parent
                radius: 10

                color: backMouseArea.containsMouse ? AppTheme.panelHover : "transparent"
            }

            Text {
                anchors.centerIn: parent

                text: "‹"
                color: backMouseArea.containsMouse ? AppTheme.textPrimary : AppTheme.textSecondary
                font.pixelSize: 30
                font.weight: Font.Light
            }

            MouseArea {
                id: backMouseArea

                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor

                onClicked: root.backRequested()
            }
        }

        Item { Layout.fillWidth: true }

        Rectangle {
            visible: root.offline

            Layout.preferredHeight: 26
            Layout.preferredWidth: offlineLabel.implicitWidth + 20

            radius: 13
            color: AppTheme.panel

            border.width: 1
            border.color: AppTheme.warning

            Label {
                id: offlineLabel

                anchors.centerIn: parent

                text: root.pendingOutboxCount > 0
                    ? qsTr("Нет сети · действий в очереди: %1").arg(root.pendingOutboxCount)
                    : qsTr("Нет сети — доступны только скачанные треки")

                color: AppTheme.warning
                font.pixelSize: 11
            }
        }
    }
}