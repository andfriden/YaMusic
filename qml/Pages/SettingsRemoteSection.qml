import QtQuick
import QtQuick.Controls.Basic
import YaMusic 1.0

pragma ComponentBehavior: Bound

// Пульт в браузере: включение, QR-код, адрес и новый код доступа.
Column {
    id: root

    property var remote: null

    width: parent ? parent.width : 0
    spacing: 8

    Text {
        width: parent.width
        text: qsTr("Web remote")
        color: AppTheme.textSecondary
        font.pixelSize: 11
        font.bold: true
    }

    Text {
        width: parent.width
        text: qsTr("Пульт с телефона в браузере: плеер, очередь и поиск. Звук остаётся на компьютере.")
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

            text: qsTr("Включить пульт")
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

                color: root.remote !== null && root.remote.enabled
                    ? AppTheme.accent
                    : AppTheme.panelSecondary

                border.width: 1
                border.color: AppTheme.border

                Text {
                    anchors.centerIn: parent

                    text: root.remote !== null && root.remote.enabled ? "✓" : ""
                    color: AppTheme.accentOn
                    font.pixelSize: 11
                }
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor

                onClicked: {
                    if (root.remote !== null) {
                        root.remote.enabled = !root.remote.enabled
                    }
                }
            }
        }
    }

    Text {
        width: parent.width
        visible: root.remote !== null && root.remote.errorString.length > 0

        text: root.remote !== null ? root.remote.errorString : ""
        color: AppTheme.error
        font.pixelSize: 10
        wrapMode: Text.Wrap
    }

    Text {
        width: parent.width
        visible: root.remote !== null && root.remote.enabled
        text: qsTr("Откройте ссылку или отсканируйте QR-код на телефоне в той же локальной сети.")
        color: AppTheme.textMuted
        font.pixelSize: 10
        wrapMode: Text.Wrap
    }

    Rectangle {
        visible: root.remote !== null && root.remote.enabled &&
                 root.remote.qrDataUrl.length > 0
        width: 228
        height: 228
        x: (root.width - width) / 2
        radius: 14
        color: "#ffffff"

        Image {
            anchors.fill: parent
            anchors.margins: 6

            source: root.remote !== null && root.remote.enabled
                ? root.remote.qrDataUrl
                : ""
            fillMode: Image.PreserveAspectFit
            cache: false
            smooth: true
        }
    }

    Row {
        width: parent.width
        height: 26
        spacing: 8
        visible: root.remote !== null && root.remote.enabled

        Text {
            width: 72
            height: parent.height

            text: qsTr("Адрес")
            color: AppTheme.textSecondary
            font.pixelSize: 12

            verticalAlignment: Text.AlignVCenter
        }

        Text {
            width: parent.width - 80
            height: parent.height

            text: root.remote !== null ? root.remote.address : ""
            color: AppTheme.textPrimary
            font.pixelSize: 12
            font.family: "monospace"

            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            maximumLineCount: 1
        }
    }

    Row {
        width: parent.width
        spacing: 8
        visible: root.remote !== null && root.remote.enabled

        Rectangle {
            width: copyLabel.implicitWidth + 24
            height: 28
            radius: 8

            color: copyArea.containsMouse ? AppTheme.panelActive : AppTheme.panelSecondary
            border.width: 1
            border.color: AppTheme.borderSubtle

            Text {
                id: copyLabel
                anchors.centerIn: parent
                text: qsTr("Скопировать ссылку")
                color: AppTheme.textPrimary
                font.pixelSize: 12
            }

            MouseArea {
                id: copyArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor

                onClicked: {
                    if (root.remote !== null) root.remote.copyLink()
                }
            }
        }

        Rectangle {
            visible: root.remote !== null && root.remote.hasAlternativeAddress
            width: otherLabel.implicitWidth + 24
            height: 28
            radius: 8

            color: otherArea.containsMouse ? AppTheme.panelActive : AppTheme.panelSecondary
            border.width: 1
            border.color: AppTheme.borderSubtle

            Text {
                id: otherLabel
                anchors.centerIn: parent
                text: qsTr("Другая сеть")
                color: AppTheme.textPrimary
                font.pixelSize: 12
            }

            MouseArea {
                id: otherArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor

                onClicked: {
                    if (root.remote !== null) root.remote.nextAddress()
                }
            }
        }

        Rectangle {
            width: newLabel.implicitWidth + 24
            height: 28
            radius: 8

            color: newArea.containsMouse ? AppTheme.panelActive : AppTheme.panelSecondary
            border.width: 1
            border.color: AppTheme.borderSubtle

            Text {
                id: newLabel
                anchors.centerIn: parent
                text: qsTr("Новый код")
                color: AppTheme.textPrimary
                font.pixelSize: 12
            }

            MouseArea {
                id: newArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor

                onClicked: {
                    if (root.remote !== null) root.remote.newCode()
                }
            }
        }
    }

    Text {
        width: parent.width
        visible: root.remote !== null && root.remote.enabled

        text: qsTr("Ссылка с кодом действует до перезапуска приложения или нажатия «Новый код».")
        color: AppTheme.textMuted
        font.pixelSize: 10
        wrapMode: Text.Wrap
    }
}
