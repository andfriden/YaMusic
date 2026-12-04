import QtQuick
import QtQuick.Controls.Basic
import YaMusic 1.0

// Качество аудио: низкое, среднее, высокое или lossless.
Column {
    id: root

    property var audioQuality: null

    width: parent ? parent.width : 0
    spacing: 8

            Text {
                width: parent.width
                text: qsTr("Качество аудио")
                color: AppTheme.textSecondary
                font.pixelSize: 11
                font.bold: true

                horizontalAlignment: Text.AlignHCenter
                anchors.topMargin: 6
            }

            Repeater {
                model: [
                    { key: "low", title: qsTr("Низкое") },
                    { key: "normal", title: qsTr("Среднее") },
                    { key: "high", title: qsTr("Высокое") },
                    { key: "lossless", title: "Lossless" }
                ]

                delegate: Row {
                    id: qualityRow

                    required property var modelData

                    width: parent.width
                    height: 24
                    spacing: 8

                    function isCurrent() {
                        return root.audioQuality !== null &&
                            root.audioQuality.quality === modelData.key
                    }

                    Text {
                        width: parent.width - 28
                        height: parent.height

                        text: modelData.title
                        color: AppTheme.textPrimary
                        font.pixelSize: 12

                        verticalAlignment: Text.AlignVCenter
                    }

                    Item {
                        width: 20
                        height: 20

                        anchors.verticalCenter: parent.verticalCenter

                        Rectangle {
                            anchors.fill: parent
                            radius: width / 2

                            color: qualityRow.isCurrent()
                                ? AppTheme.accent
                                : AppTheme.panelSecondary

                            border.width: 1
                            border.color: AppTheme.border

                            Text {
                                anchors.centerIn: parent

                                text: qualityRow.isCurrent() ? "✓" : ""
                                color: AppTheme.accentOn
                                font.pixelSize: 11
                            }
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor

                            onClicked: {
                                if (root.audioQuality !== null) {
                                    root.audioQuality.setQuality(modelData.key)
                                }
                            }
                        }
                    }
                }
            }

            Rectangle {
                width: parent.width
                height: 1
                color: AppTheme.borderSubtle
            }
}
