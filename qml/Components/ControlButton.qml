import QtQuick
import YaMusic 1.0

pragma ComponentBehavior: Bound

// Круглая кнопка управления плеером с подсказкой.
Rectangle {
        id: controlButton

        property color accent: AppTheme.accent
        property string text: ""
        property string tip: ""
        property int fontSize: 21
        property string glyph: ""
        property real iconSize: 22
        property real iconWidth: 1.8
        property color iconColor: AppTheme.textPrimary

        signal clicked()

        radius: width / 2

        color: mouseArea.containsMouse
            ? Qt.rgba(accent.r, accent.g, accent.b, 0.14)
            : "transparent"

        Behavior on color {
            ColorAnimation { duration: 140; easing.type: Easing.OutCubic }
        }

        Icon {
            anchors.centerIn: parent

            visible: parent.glyph.length > 0

            glyph: parent.glyph
            color: parent.iconColor
            size: parent.iconSize
            strokeWidth: parent.iconWidth
        }

        Text {
            anchors.centerIn: parent

            visible: parent.glyph.length === 0

            text: parent.text
            color: AppTheme.textPrimary
            font.pixelSize: parent.fontSize
        }

        MouseArea {
            id: mouseArea

            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor

            onClicked: parent.clicked()
        }

        PlayerTip {
            text: controlButton.tip
            target: mouseArea
        }
    }
