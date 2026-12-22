import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import YaMusic 1.0

pragma ComponentBehavior: Bound

// Правый блок нижней панели: скачивание, текст, громкость, мини-плеер, развернуть.
RowLayout {
    id: utilities

    property var controller: null
    property bool hasTrack: false
    property color accent: AppTheme.accent

    readonly property var sleepTimer:
        utilities.controller !== null && utilities.controller !== undefined &&
        utilities.controller.sleepTimerController !== undefined
            ? utilities.controller.sleepTimerController
            : null

    signal lyricsRequested()
    signal miniPlayerRequested()
    signal expandedRequested()

    component SleepTimerMenuItem: MenuItem {
        id: item

        contentItem: Text {
            leftPadding: 10
            rightPadding: 10

            text: item.text
            font.pixelSize: 13
            color: item.enabled
                ? (item.highlighted ? AppTheme.accent : AppTheme.textPrimary)
                : AppTheme.textMuted
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
        }

        background: Rectangle {
            implicitHeight: 32
            radius: 6
            color: item.highlighted ? AppTheme.panelHover : "transparent"
        }
    }

    component SleepTimerMenuSeparator: MenuSeparator {
        contentItem: Rectangle {
            implicitHeight: 1
            color: AppTheme.borderSubtle
        }
    }

    Layout.fillWidth: true
    Layout.minimumWidth: 250
    Layout.preferredWidth: 360
    Layout.maximumWidth: 430

    spacing: 8

    Item {
        Layout.fillWidth: true
    }

    Item {
        width: 38
        height: 38

        visible: utilities.hasTrack

        Rectangle {
            anchors.fill: parent
            radius: 19

            color: downloadMouseArea.containsMouse ? AppTheme.panelHover : "transparent"
        }

        Label {
            id: downloadIcon

            anchors.centerIn: parent

            property int dlState:
                utilities.controller !== null && utilities.controller.downloadService
                    ? utilities.controller.downloadService.state
                    : 0

            text: downloadIcon.dlState === 1 ? "…" : "↓"
            color: downloadIcon.dlState === 2
                ? AppTheme.accent
                : (downloadIcon.dlState === 3 ? AppTheme.error : AppTheme.textSecondary)
            font.pixelSize: 16
        }

        MouseArea {
            id: downloadMouseArea

            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor

            enabled: utilities.hasTrack && utilities.controller !== null

            onClicked: {
                if (!utilities.controller) {
                    return
                }

                utilities.controller.downloadCurrentTrack()
            }
        }

        PlayerTip {
            text: {
                const state = downloadIcon.dlState

                if (state === 1) {
                    return qsTr("Скачивание…")
                }
                if (state === 2) {
                    return qsTr("Скачано")
                }
                if (state === 3) {
                    return qsTr("Повторить скачивание")
                }
                return qsTr("Скачать трек")
            }
            target: downloadMouseArea
        }
    }

    Item {
        width: 38
        height: 38

        visible: utilities.hasTrack

        Rectangle {
            anchors.fill: parent
            radius: 19

            color: lyricsMouseArea.containsMouse ? AppTheme.panelHover : "transparent"
        }

        Icon {
            anchors.centerIn: parent

            glyph: "lyrics"
            color: AppTheme.textSecondary
            size: 19
            strokeWidth: 1.7
        }

        MouseArea {
            id: lyricsMouseArea

            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor

            onClicked: utilities.lyricsRequested()
        }

        PlayerTip {
            text: qsTr("Текст песни")
            target: lyricsMouseArea
        }
    }

    Item {
        id: sleepTimerButton

        width: 38
        height: 38

        readonly property bool running:
            utilities.sleepTimer !== null && utilities.sleepTimer.active

        Rectangle {
            anchors.fill: parent
            radius: 19

            color: sleepTimerMouseArea.containsMouse || sleepTimerButton.running
                ? AppTheme.panelHover
                : "transparent"
        }

        Icon {
            anchors.centerIn: parent

            visible: !sleepTimerButton.running

            glyph: "timer"
            color: AppTheme.textSecondary
            size: 19
            strokeWidth: 1.7
        }

        Text {
            // Пока таймер идёт, вместо иконки — обратный отсчёт: кнопка не
            // меняет ширину, и ряд кнопок не сдвигается.
            anchors.centerIn: parent

            visible: sleepTimerButton.running

            text: utilities.sleepTimer !== null ? utilities.sleepTimer.remainingText : ""
            color: AppTheme.textPrimary
            font.pixelSize: 9
            font.bold: true
        }

        MouseArea {
            id: sleepTimerMouseArea

            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Таймер сна")

            onClicked: sleepTimerMenu.popup()
        }

        PlayerTip {
            text: sleepTimerButton.running
                ? qsTr("Таймер сна: %1").arg(utilities.sleepTimer.remainingText)
                : qsTr("Таймер сна")
            target: sleepTimerMouseArea
        }

        Menu {
            id: sleepTimerMenu

            padding: 6
            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

            background: Rectangle {
                implicitWidth: 190
                implicitHeight: 6

                radius: 10
                color: AppTheme.panel
                border.width: 1
                border.color: AppTheme.border
            }

            SleepTimerMenuItem {
                text: qsTr("15 минут")

                onTriggered: {
                    if (utilities.sleepTimer) {
                        utilities.sleepTimer.startMinutes(15)
                    }
                }
            }

            SleepTimerMenuItem {
                text: qsTr("30 минут")

                onTriggered: {
                    if (utilities.sleepTimer) {
                        utilities.sleepTimer.startMinutes(30)
                    }
                }
            }

            SleepTimerMenuItem {
                text: qsTr("45 минут")

                onTriggered: {
                    if (utilities.sleepTimer) {
                        utilities.sleepTimer.startMinutes(45)
                    }
                }
            }

            SleepTimerMenuItem {
                text: qsTr("60 минут")

                onTriggered: {
                    if (utilities.sleepTimer) {
                        utilities.sleepTimer.startMinutes(60)
                    }
                }
            }

            SleepTimerMenuItem {
                text: qsTr("90 минут")

                onTriggered: {
                    if (utilities.sleepTimer) {
                        utilities.sleepTimer.startMinutes(90)
                    }
                }
            }

            SleepTimerMenuItem {
                // Ждать нечего, пока не играет трек с известной длительностью.
                enabled: utilities.controller !== null &&
                         utilities.controller !== undefined &&
                         utilities.controller.duration > 0
                text: qsTr("До конца трека")

                onTriggered: {
                    if (utilities.sleepTimer) {
                        utilities.sleepTimer.startEndOfTrack()
                    }
                }
            }

            SleepTimerMenuSeparator {
                visible: sleepTimerButton.running
            }

            SleepTimerMenuItem {
                visible: sleepTimerButton.running
                text: qsTr("Выключить таймер")

                onTriggered: {
                    if (utilities.sleepTimer) {
                        utilities.sleepTimer.stop()
                    }
                }
            }
        }
    }

    Item {
        width: 40
        height: 38

        Rectangle {
            anchors.fill: parent
            radius: 10

            color: quietMouseArea.containsMouse
                ? AppTheme.panelHover
                : (utilities.controller && utilities.controller.quietMode
                    ? AppTheme.panelActive
                    : "transparent")
        }

        Label {
            anchors.centerIn: parent

            text: qsTr("Тихо")
            color: utilities.controller && utilities.controller.quietMode
                ? utilities.accent
                : AppTheme.textSecondary
            font.pixelSize: 11
            font.bold: utilities.controller && utilities.controller.quietMode
        }

        MouseArea {
            id: quietMouseArea

            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor

            onClicked: {
                if (utilities.controller) {
                    utilities.controller.toggleQuietMode()
                }
            }
        }

        PlayerTip {
            text: utilities.controller && utilities.controller.quietMode
                ? qsTr("Включить обычную громкость")
                : qsTr("Тихий режим")
            target: quietMouseArea
        }
    }

    Item {
        width: 38
        height: 38

        Rectangle {
            anchors.fill: parent
            radius: 19

            color: volumeMouseArea.containsMouse ? AppTheme.panelHover : "transparent"
        }

        Label {
            anchors.centerIn: parent

            text: utilities.controller &&
                  !utilities.controller.muted &&
                  utilities.controller.volume > 0
                ? "◖"
                : "×"
            color: AppTheme.textSecondary
            font.pixelSize: 19
        }

        MouseArea {
            id: volumeMouseArea

            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor

            onClicked: {
                if (!utilities.controller) {
                    return
                }

                if (utilities.controller.muted || utilities.controller.volume <= 0) {
                    if (utilities.controller.muted) {
                        utilities.controller.setMuted(false)
                    }
                    if (utilities.controller.volume <= 0) {
                        utilities.controller.setVolume(1)
                    }
                } else {
                    utilities.controller.setMuted(true)
                }
            }
        }

        PlayerTip {
            text: utilities.controller &&
                  (utilities.controller.muted || utilities.controller.volume <= 0)
                ? qsTr("Включить звук")
                : qsTr("Выключить звук")
            target: volumeMouseArea
        }
    }

    Slider {
        id: volumeSlider

        Layout.preferredWidth: 95
        Layout.maximumWidth: 95
        // В стиле Fusion высота слайдера иначе нулевая: у переопределённых
        // background и handle нет implicit-размеров, и бегунок не ловит щелчки.
        Layout.preferredHeight: 38

        from: 0
        to: 1

        value: utilities.controller ? utilities.controller.volume : 0

        Behavior on value {
            enabled: !volumeSlider.pressed
            NumberAnimation {
                duration: 1000
                easing.type: Easing.OutCubic
            }
        }

        onMoved: {
            if (utilities.controller) {
                if (utilities.controller.muted) {
                    utilities.controller.setMuted(false)
                }
                utilities.controller.setVolume(value)
            }
        }

        background: Rectangle {
            implicitWidth: 95
            implicitHeight: 4

            x: volumeSlider.leftPadding
            y: volumeSlider.topPadding + volumeSlider.availableHeight / 2 - height / 2

            width: volumeSlider.availableWidth
            height: implicitHeight
            radius: 2

            color: AppTheme.panelSecondary

            Rectangle {
                width: volumeSlider.visualPosition * parent.width
                height: parent.height
                radius: 2

                color: utilities.accent
            }
        }

        handle: Rectangle {
            implicitWidth: 10
            implicitHeight: 10

            x: volumeSlider.leftPadding +
               volumeSlider.visualPosition * (volumeSlider.availableWidth - width)
            y: volumeSlider.topPadding + volumeSlider.availableHeight / 2 - height / 2

            radius: 5

            color: utilities.accent
        }
    }

    Item {
        width: 38
        height: 38

        Rectangle {
            anchors.fill: parent
            radius: 19

            color: miniMouseArea.containsMouse ? AppTheme.panelHover : "transparent"
        }

        Icon {
            anchors.centerIn: parent

            glyph: "mini"
            color: AppTheme.textSecondary
            size: 18
            strokeWidth: 1.7
        }

        MouseArea {
            id: miniMouseArea

            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor

            onClicked: utilities.miniPlayerRequested()
        }

        PlayerTip {
            text: qsTr("Мини-плеер")
            target: miniMouseArea
        }
    }

    Item {
        width: 38
        height: 38

        Rectangle {
            anchors.fill: parent
            radius: 19

            color: expandMouseArea.containsMouse ? AppTheme.panelHover : "transparent"
        }

        Icon {
            anchors.centerIn: parent

            glyph: "expand"
            color: AppTheme.textSecondary
            size: 18
            strokeWidth: 1.7
        }

        MouseArea {
            id: expandMouseArea

            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor

            onClicked: utilities.expandedRequested()
        }

        PlayerTip {
            text: qsTr("Развернуть плеер")
            target: expandMouseArea
            alignRight: true
        }
    }
}
