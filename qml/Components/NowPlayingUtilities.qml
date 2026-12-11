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

    signal lyricsRequested()
    signal miniPlayerRequested()
    signal expandedRequested()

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
        width: 38
        height: 38

        Rectangle {
            anchors.fill: parent
            radius: 19

            color: volumeMouseArea.containsMouse ? AppTheme.panelHover : "transparent"
        }

        Label {
            anchors.centerIn: parent

            text: utilities.controller && utilities.controller.volume > 0 ? "◖" : "×"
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

                if (utilities.controller.volume > 0) {
                    utilities.controller.setVolume(0)
                } else {
                    utilities.controller.setVolume(1)
                }
            }
        }

        PlayerTip {
            text: utilities.controller && utilities.controller.volume > 0
                ? qsTr("Выключить звук")
                : qsTr("Включить звук")
            target: volumeMouseArea
        }
    }

    Slider {
        id: volumeSlider

        Layout.preferredWidth: 105
        Layout.maximumWidth: 105
        // В стиле Fusion высота слайдера иначе нулевая: у переопределённых
        // background и handle нет implicit-размеров, и бегунок не ловит щелчки.
        Layout.preferredHeight: 38

        from: 0
        to: 1

        value: utilities.controller ? utilities.controller.volume : 0

        onMoved: {
            if (utilities.controller) {
                utilities.controller.setVolume(value)
            }
        }

        background: Rectangle {
            implicitWidth: 105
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
