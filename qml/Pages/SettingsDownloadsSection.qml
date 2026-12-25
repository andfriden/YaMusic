import QtQuick
import YaMusic 1.0

pragma ComponentBehavior: Bound

// Настройки загрузок: раскладка файлов по папкам, текущая папка и резерв.
Column {
    id: root

    property var downloadService: null

    width: parent ? parent.width : 0
    spacing: 8

    readonly property string currentLayout:
        root.downloadService !== null && root.downloadService.layout !== undefined
            ? String(root.downloadService.layout || "flat")
            : "flat"

    readonly property string downloadDirectory:
        root.downloadService !== null && root.downloadService.downloadDirectory !== undefined
            ? String(root.downloadService.downloadDirectory || "")
            : ""

    readonly property int reserveMb:
        root.downloadService !== null && root.downloadService.reserveMb !== undefined
            ? Number(root.downloadService.reserveMb)
            : 1024

    readonly property var layouts: [
        { key: "flat", title: qsTr("Все в одну папку") },
        { key: "artist_album", title: qsTr("Исполнитель / альбом") },
        { key: "album", title: qsTr("По альбомам") },
        { key: "playlist", title: qsTr("По плейлистам") }
    ]

    Text {
        width: parent.width

        text: qsTr("Загрузки")
        color: AppTheme.textSecondary
        font.pixelSize: 11
        font.bold: true

        anchors.topMargin: 6
    }

    Text {
        width: parent.width

        text: qsTr("Раскладка файлов")
        color: AppTheme.textPrimary
        font.pixelSize: 12

        anchors.topMargin: 2
    }

    Repeater {
        model: root.layouts

        delegate: Row {
            id: layoutRow

            required property var modelData

            readonly property var host: parent

            width: parent.width
            height: 24
            spacing: 8

            function isCurrent() {
                return layoutRow.host.currentLayout === layoutRow.modelData.key
            }

            Text {
                width: parent.width - 28
                height: parent.height

                text: layoutRow.modelData.title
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

                    color: layoutRow.isCurrent()
                        ? AppTheme.accent
                        : AppTheme.panelSecondary

                    border.width: 1
                    border.color: AppTheme.border
                }

                Text {
                    anchors.centerIn: parent

                    text: layoutRow.isCurrent() ? "✓" : ""
                    color: AppTheme.accentOn
                    font.pixelSize: 11
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor

                    onClicked: {
                        if (layoutRow.host.downloadService !== null &&
                            layoutRow.host.downloadService !== undefined) {
                            layoutRow.host.downloadService.layout = layoutRow.modelData.key
                        }
                    }
                }
            }
        }
    }

    Text {
        width: parent.width

        visible: root.downloadDirectory.length > 0
        text: qsTr("Папка загрузок: %1").arg(root.downloadDirectory)
        color: AppTheme.textMuted
        font.pixelSize: 11
        elide: Text.ElideMiddle
        maximumLineCount: 1
    }

    Text {
        width: parent.width

        text: qsTr("Свободное место на диске не займём меньше резерва: %1 МБ").arg(root.reserveMb)
        color: AppTheme.textMuted
        font.pixelSize: 10
        wrapMode: Text.Wrap
    }
}
