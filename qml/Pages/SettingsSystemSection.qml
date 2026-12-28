import QtQuick
import QtQuick.Controls.Basic
import YaMusic 1.0

pragma ComponentBehavior: Bound

// Интеграция с ОС: уведомления о смене трека, обложка и меню Dock,
// автозапуск при входе в систему.
Column {
    id: root

    property var systemIntegration: null

    width: parent ? parent.width : 0
    spacing: 8

    Text {
        width: parent.width
        text: qsTr("Интеграция с системой")
        color: AppTheme.textSecondary
        font.pixelSize: 11
        font.bold: true
    }

    Row {
        width: parent.width
        height: 26
        spacing: 8

        Text {
            width: parent.width - 28
            height: parent.height

            text: qsTr("Уведомления о смене трека")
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
                radius: 4

                color: root.systemIntegration !== null &&
                       root.systemIntegration.trackNotifications
                    ? AppTheme.accent
                    : AppTheme.panelSecondary

                border.width: 1
                border.color: AppTheme.border

                Text {
                    anchors.centerIn: parent

                    text: root.systemIntegration !== null &&
                          root.systemIntegration.trackNotifications ? "✓" : ""
                    color: AppTheme.accentOn
                    font.pixelSize: 11
                }
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor

                onClicked: {
                    if (root.systemIntegration !== null) {
                        root.systemIntegration.trackNotifications =
                            !root.systemIntegration.trackNotifications
                    }
                }
            }
        }
    }

    Text {
        width: parent.width

        text: qsTr("Уведомление с названием, исполнителем и обложкой при смене трека")
        color: AppTheme.textMuted
        font.pixelSize: 10
        wrapMode: Text.Wrap
    }

    Row {
        width: parent.width
        height: 26
        spacing: 8

        visible: root.systemIntegration !== null && root.systemIntegration.dockSupported

        Text {
            width: parent.width - 28
            height: parent.height

            text: qsTr("Обложка трека на иконке Dock")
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
                radius: 4

                color: root.systemIntegration !== null &&
                       root.systemIntegration.dockShowsCover
                    ? AppTheme.accent
                    : AppTheme.panelSecondary

                border.width: 1
                border.color: AppTheme.border

                Text {
                    anchors.centerIn: parent

                    text: root.systemIntegration !== null &&
                          root.systemIntegration.dockShowsCover ? "✓" : ""
                    color: AppTheme.accentOn
                    font.pixelSize: 11
                }
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor

                onClicked: {
                    if (root.systemIntegration !== null) {
                        root.systemIntegration.dockShowsCover =
                            !root.systemIntegration.dockShowsCover
                    }
                }
            }
        }
    }

    Text {
        width: parent.width
        visible: root.systemIntegration !== null && root.systemIntegration.dockSupported

        text: qsTr("В меню Dock — воспроизведение, следующий и предыдущий трек; клик по иконке возвращает окно")
        color: AppTheme.textMuted
        font.pixelSize: 10
        wrapMode: Text.Wrap
    }

    Row {
        width: parent.width
        height: 26
        spacing: 8

        Text {
            width: parent.width - 28
            height: parent.height

            text: qsTr("Запускать при входе в систему")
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
                radius: 4

                color: root.systemIntegration !== null && root.systemIntegration.autostart
                    ? AppTheme.accent
                    : AppTheme.panelSecondary

                border.width: 1
                border.color: AppTheme.border

                Text {
                    anchors.centerIn: parent

                    text: root.systemIntegration !== null && root.systemIntegration.autostart
                        ? "✓"
                        : ""
                    color: AppTheme.accentOn
                    font.pixelSize: 11
                }
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor

                onClicked: {
                    if (root.systemIntegration !== null) {
                        root.systemIntegration.autostart =
                            !root.systemIntegration.autostart
                    }
                }
            }
        }
    }

    Text {
        width: parent.width
        visible: root.systemIntegration !== null &&
                 root.systemIntegration.autostartError.length > 0

        text: root.systemIntegration !== null ? root.systemIntegration.autostartError : ""
        color: AppTheme.error
        font.pixelSize: 10
        wrapMode: Text.Wrap
    }
}
