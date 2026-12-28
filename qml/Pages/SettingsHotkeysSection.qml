import QtQuick
import QtQuick.Controls.Basic
import YaMusic 1.0

pragma ComponentBehavior: Bound

// Настраиваемые глобальные горячие клавиши. Нажмите на поле сочетания и
// введите новое; Backspace отключает действие, Esc отменяет запись.
Column {
    id: root

    property var hotkeys: null
    property string capturingId: ""
    property string captureHint: ""

    readonly property var bindingList:
        root.hotkeys !== null && root.hotkeys !== undefined ? root.hotkeys.bindings : []
    readonly property bool supported:
        root.hotkeys !== null && root.hotkeys !== undefined && root.hotkeys.supported

    width: parent ? parent.width : 0
    spacing: 8

    Item {
        id: keyCatcher

        width: parent.width
        height: 0
        focus: root.capturingId !== ""

        Keys.onPressed: function(event) {
            if (root.capturingId === "")
                return

            if (event.key === Qt.Key_Escape) {
                root.capturingId = ""
                root.captureHint = ""
                event.accepted = true
                return
            }

            if (event.key === Qt.Key_Backspace || event.key === Qt.Key_Delete) {
                if (root.hotkeys !== null)
                    root.hotkeys.clearBinding(root.capturingId)
                root.capturingId = ""
                root.captureHint = ""
                event.accepted = true
                return
            }

            if (root.hotkeys === null)
                return

            const sequence = root.hotkeys.sequenceFromKey(event.key, event.modifiers)
            if (sequence.length > 0) {
                root.hotkeys.setBinding(root.capturingId, sequence)
                root.capturingId = ""
                root.captureHint = ""
            } else {
                root.captureHint = qsTr("Удерживайте Ctrl, Alt, Shift или Meta вместе с другой клавишей")
            }
            event.accepted = true
        }
    }

    Text {
        width: parent.width
        text: qsTr("Горячие клавиши")
        color: AppTheme.textSecondary
        font.pixelSize: 11
        font.bold: true
    }

    Text {
        width: parent.width
        text: qsTr("Работают, даже когда окно плеера свёрнуто или не в фокусе. Нажмите на сочетание и введите новое; Backspace отключает действие, Esc отменяет запись.")
        color: AppTheme.textMuted
        font.pixelSize: 10
        wrapMode: Text.Wrap
    }

    Text {
        width: parent.width
        visible: root.hotkeys !== null && !root.hotkeys.supported

        text: root.hotkeys !== null ? root.hotkeys.supportError : ""
        color: AppTheme.error
        font.pixelSize: 10
        wrapMode: Text.Wrap
    }

    Text {
        width: parent.width
        visible: root.captureHint.length > 0

        text: root.captureHint
        color: AppTheme.textMuted
        font.pixelSize: 10
        wrapMode: Text.Wrap
    }

    Repeater {
        model: root.bindingList

        delegate: Column {
            id: bindingRow

            required property var modelData

            width: root.width
            spacing: 4

            Row {
                width: parent.width
                height: 30
                spacing: 8

                Text {
                    width: parent.width - 208
                    height: parent.height

                    text: bindingRow.modelData.title
                    color: AppTheme.textPrimary
                    font.pixelSize: 12

                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }

                Rectangle {
                    width: 200
                    height: 28

                    anchors.verticalCenter: parent.verticalCenter

                    radius: 6
                    color: AppTheme.panelSecondary
                    border.width: 1
                    border.color: root.capturingId === bindingRow.modelData.id
                        ? AppTheme.accent
                        : AppTheme.border

                    Text {
                        anchors.centerIn: parent
                        width: parent.width - 12

                        text: root.capturingId === bindingRow.modelData.id
                            ? qsTr("Нажмите сочетание…")
                            : (bindingRow.modelData.display.length > 0
                                ? bindingRow.modelData.display
                                : qsTr("Не назначено"))
                        color: root.capturingId === bindingRow.modelData.id
                            ? AppTheme.accent
                            : (bindingRow.modelData.display.length > 0
                                ? AppTheme.textPrimary
                                : AppTheme.textMuted)
                        font.pixelSize: 11
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        enabled: root.supported

                        onClicked: {
                            root.capturingId = bindingRow.modelData.id
                            root.captureHint = ""
                            keyCatcher.forceActiveFocus()
                        }
                    }
                }
            }

            Text {
                width: parent.width
                visible: bindingRow.modelData.error.length > 0

                text: bindingRow.modelData.error
                color: AppTheme.error
                font.pixelSize: 10
                wrapMode: Text.Wrap
            }
        }
    }

    Rectangle {
        width: 190
        height: 28
        visible: root.supported

        radius: 6
        color: AppTheme.panelSecondary
        border.width: 1
        border.color: AppTheme.border

        Text {
            anchors.centerIn: parent
            text: qsTr("Сбросить по умолчанию")
            color: AppTheme.textPrimary
            font.pixelSize: 11
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor

            onClicked: {
                root.capturingId = ""
                root.captureHint = ""
                if (root.hotkeys !== null)
                    root.hotkeys.resetDefaults()
            }
        }
    }
}
