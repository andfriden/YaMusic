import QtQuick
import QtQuick.Controls.Basic
import YaMusic 1.0

pragma ComponentBehavior: Bound

// Раздел «Обновления»: автопроверка и кнопка ручной проверки.
Column {
    id: root

    property var updateController: null
    property bool autoCheckEnabled: false
    property string updateBadge: ""

    signal checkRequested()

    width: parent ? parent.width : 0
    spacing: 8

            Text {
                width: parent.width
                text: qsTr("Обновления")
                color: AppTheme.textSecondary
                font.pixelSize: 11
                font.bold: true

                horizontalAlignment: Text.AlignHCenter
                anchors.topMargin: 6
            }

            Row {
                width: parent.width
                height: 24
                spacing: 8

                Text {
                    width: parent.width - 28
                    height: parent.height

                    text: qsTr("Проверять при запуске")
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

                        color: root.autoCheckEnabled ? AppTheme.accent : AppTheme.panelSecondary

                        border.width: 1
                        border.color: AppTheme.border

                        Text {
                            anchors.centerIn: parent

                            text: root.autoCheckEnabled ? "✓" : ""
                            color: AppTheme.accentOn
                            font.pixelSize: 11
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor

                        onClicked: {
                            if (root.updateController) {
                                root.updateController.autoCheckEnabled = !root.autoCheckEnabled
                            }
                        }
                    }
                }
            }

            Rectangle {
                width: parent.width
                height: 34
                radius: 8

                color: updateArea.containsMouse ? AppTheme.panelActive : AppTheme.panelSecondary

                border.width: 1
                border.color: AppTheme.borderSubtle

                Text {
                    anchors.centerIn: parent

                    text: root.updateBadge.length > 0
                        ? root.updateBadge
                        : qsTr("Проверить обновления")
                    color: updateArea.containsMouse ? AppTheme.accent : AppTheme.textPrimary
                    font.pixelSize: 13
                    font.weight: Font.Medium
                }

                MouseArea {
                    id: updateArea

                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor

                    onClicked: root.checkRequested()
                }
            }

            Rectangle {
                width: parent.width
                height: 1
                color: AppTheme.borderSubtle
            }
}
