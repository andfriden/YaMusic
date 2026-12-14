import QtQuick
import YaMusic 1.0

pragma ComponentBehavior: Bound

// Устройство вывода звука: системное по умолчанию или явно выбранное.
// Выбор действует для всех треков; если выбранное устройство отключится,
// звук идёт в системное, пока устройство не вернётся.
Column {
    id: root

    property var playbackSettings: null

    width: parent ? parent.width : 0
    spacing: 8

    readonly property string selectedId:
        root.playbackSettings !== null ? root.playbackSettings.audioOutputDeviceId : ""

    readonly property var devices:
        root.playbackSettings !== null ? root.playbackSettings.audioOutputDevices : []

    readonly property bool selectedMissing:
        root.selectedId.length > 0 && !root.hasDevice(root.selectedId)

    function hasDevice(deviceId) {
        for (let i = 0; i < root.devices.length; ++i) {
            if (root.devices[i].id === deviceId) {
                return true
            }
        }

        return false
    }

    function selectDevice(deviceId) {
        if (root.playbackSettings !== null) {
            root.playbackSettings.audioOutputDeviceId = deviceId
        }
    }

    Text {
        width: parent.width
        text: qsTr("Устройство вывода")
        color: AppTheme.textSecondary
        font.pixelSize: 11
        font.bold: true

        horizontalAlignment: Text.AlignHCenter
        anchors.topMargin: 6
    }

    Row {
        id: systemRow

        readonly property var host: parent

        width: parent.width
        height: 24
        spacing: 8

        function isCurrent() {
            return systemRow.host.selectedId.length === 0
        }

        Text {
            width: parent.width - 28
            height: parent.height

            text: qsTr("Системное по умолчанию")
            color: AppTheme.textPrimary
            font.pixelSize: 12

            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            maximumLineCount: 1
        }

        Item {
            width: 20
            height: 20

            anchors.verticalCenter: parent.verticalCenter

            Rectangle {
                anchors.fill: parent
                radius: width / 2

                color: systemRow.isCurrent()
                    ? AppTheme.accent
                    : AppTheme.panelSecondary

                border.width: 1
                border.color: AppTheme.border
            }

            Text {
                anchors.centerIn: parent

                text: systemRow.isCurrent() ? "✓" : ""
                color: AppTheme.accentOn
                font.pixelSize: 11
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor

                onClicked: systemRow.host.selectDevice("")
            }
        }
    }

    Repeater {
        model: root.devices

        delegate: Row {
            id: deviceRow

            required property var modelData

            readonly property var host: parent

            width: parent.width
            height: 24
            spacing: 8

            function isCurrent() {
                return deviceRow.host.selectedId === deviceRow.modelData.id
            }

            Text {
                width: parent.width - 28
                height: parent.height

                text: deviceRow.modelData.name.length > 0
                    ? deviceRow.modelData.name
                    : deviceRow.modelData.id
                color: AppTheme.textPrimary
                font.pixelSize: 12

                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
                maximumLineCount: 1
            }

            Item {
                width: 20
                height: 20

                anchors.verticalCenter: parent.verticalCenter

                Rectangle {
                    anchors.fill: parent
                    radius: width / 2

                    color: deviceRow.isCurrent()
                        ? AppTheme.accent
                        : AppTheme.panelSecondary

                    border.width: 1
                    border.color: AppTheme.border
                }

                Text {
                    anchors.centerIn: parent

                    text: deviceRow.isCurrent() ? "✓" : ""
                    color: AppTheme.accentOn
                    font.pixelSize: 11
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor

                    onClicked: deviceRow.host.selectDevice(deviceRow.modelData.id)
                }
            }
        }
    }

    Text {
        width: parent.width
        visible: root.selectedMissing

        text: qsTr("Сохранённое устройство сейчас недоступно — звук идёт в системное, пока устройство не появится")
        color: AppTheme.textMuted
        font.pixelSize: 10
        wrapMode: Text.Wrap
        maximumLineCount: 2
    }

    Text {
        width: parent.width
        text: qsTr("Изменения применяются сразу и сохраняются между запусками")
        color: AppTheme.textMuted
        font.pixelSize: 10
        wrapMode: Text.Wrap
        maximumLineCount: 2
    }

    Rectangle {
        width: parent.width
        height: 1
        color: AppTheme.borderSubtle
    }
}
