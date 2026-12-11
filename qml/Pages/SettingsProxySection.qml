import QtQuick
import QtQuick.Controls.Basic
import YaMusic 1.0

pragma ComponentBehavior: Bound

// Сеть: системный прокси, прямое подключение или ручные HTTP/SOCKS5.
Column {
    id: root

    property var proxy: null

    width: parent ? parent.width : 0
    spacing: 8

            Text {
                width: parent.width
                text: qsTr("Прокси")
                color: AppTheme.textSecondary
                font.pixelSize: 11
                font.bold: true
            }

            Text {
                width: parent.width

                text: qsTr("Через прокси идут все сетевые запросы приложения: учётная запись, каталог, обложки, обновления. Изменения применяются сразу.")
                color: AppTheme.textMuted
                font.pixelSize: 10
                wrapMode: Text.Wrap
            }

            Row {
                // Родитель делегата: в Bound-режиме id root недоступен.
                property var proxy: root.proxy

                width: parent.width
                spacing: 8

                Repeater {
                    model: [
                        { key: "system", title: qsTr("Системный") },
                        { key: "direct", title: qsTr("Напрямую") },
                        { key: "manual", title: qsTr("Вручную") }
                    ]

                    delegate: Rectangle {
                        id: modeButton

                        required property var modelData

                        readonly property var host: parent

                        width: modeLabel.implicitWidth + 24
                        height: 26
                        radius: 6

                        readonly property bool selected:
                            modeButton.host.proxy !== null &&
                            modeButton.host.proxy.mode === modeButton.modelData.key

                        color: selected
                               ? AppTheme.accent
                               : (modeMouse.containsMouse ? AppTheme.panelHover : AppTheme.panelSecondary)

                        border.width: 1
                        border.color: AppTheme.borderSubtle

                        Text {
                            id: modeLabel

                            anchors.centerIn: parent

                            text: modeButton.modelData.title
                            color: parent.selected ? AppTheme.accentOn : AppTheme.textPrimary
                            font.pixelSize: 12
                        }

                        MouseArea {
                            id: modeMouse

                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor

                            onClicked: {
                                if (modeButton.host.proxy) {
                                    modeButton.host.proxy.setMode(modeButton.modelData.key)
                                }
                            }
                        }
                    }
                }
            }

            Column {
                width: parent.width
                spacing: 8

                visible: root.proxy !== null && root.proxy.mode === "manual"

                Row {
                    property var proxy: root.proxy

                    width: parent.width
                    spacing: 8

                    Repeater {
                        model: [
                            { key: "http", title: "HTTP" },
                            { key: "socks5", title: "SOCKS5" }
                        ]

                        delegate: Rectangle {
                            id: typeButton

                            required property var modelData

                            readonly property var host: parent

                            width: typeLabel.implicitWidth + 24
                            height: 26
                            radius: 6

                            readonly property bool selected:
                                typeButton.host.proxy !== null &&
                                typeButton.host.proxy.type === typeButton.modelData.key

                            color: selected
                                   ? AppTheme.accent
                                   : (typeMouse.containsMouse ? AppTheme.panelHover : AppTheme.panelSecondary)

                            border.width: 1
                            border.color: AppTheme.borderSubtle

                            Text {
                                id: typeLabel

                                anchors.centerIn: parent

                                text: typeButton.modelData.title
                                color: parent.selected ? AppTheme.accentOn : AppTheme.textPrimary
                                font.pixelSize: 12
                            }

                            MouseArea {
                                id: typeMouse

                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor

                                onClicked: {
                                    if (typeButton.host.proxy) {
                                        typeButton.host.proxy.setType(typeButton.modelData.key)
                                    }
                                }
                            }
                        }
                    }
                }

                Row {
                    width: parent.width
                    height: 30
                    spacing: 8

                    Text {
                        width: 140
                        height: parent.height

                        text: qsTr("Адрес")
                        color: AppTheme.textPrimary
                        font.pixelSize: 12

                        verticalAlignment: Text.AlignVCenter
                    }

                    TextField {
                        width: parent.width - 148

                        text: root.proxy ? root.proxy.host : ""
                        placeholderText: qsTr("proxy.example.com")
                        selectByMouse: true

                        onTextEdited: if (root.proxy) {
                            root.proxy.setHost(text)
                        }
                    }
                }

                Row {
                    width: parent.width
                    height: 30
                    spacing: 8

                    Text {
                        width: 140
                        height: parent.height

                        text: qsTr("Порт")
                        color: AppTheme.textPrimary
                        font.pixelSize: 12

                        verticalAlignment: Text.AlignVCenter
                    }

                    TextField {
                        width: 100

                        text: root.proxy ? root.proxy.port : ""

                        inputMethodHints: Qt.ImhDigitsOnly
                        validator: IntValidator { bottom: 1; top: 65535 }

                        onTextEdited: if (root.proxy && text.length > 0) {
                            root.proxy.setPort(parseInt(text))
                        }
                    }
                }

                Row {
                    width: parent.width
                    height: 30
                    spacing: 8

                    Text {
                        width: 140
                        height: parent.height

                        text: qsTr("Пользователь")
                        color: AppTheme.textPrimary
                        font.pixelSize: 12

                        verticalAlignment: Text.AlignVCenter
                    }

                    TextField {
                        width: parent.width - 148

                        text: root.proxy ? root.proxy.user : ""
                        selectByMouse: true

                        onTextEdited: if (root.proxy) {
                            root.proxy.setUser(text)
                        }
                    }
                }

                Row {
                    width: parent.width
                    height: 30
                    spacing: 8

                    Text {
                        width: 140
                        height: parent.height

                        text: qsTr("Пароль")
                        color: AppTheme.textPrimary
                        font.pixelSize: 12

                        verticalAlignment: Text.AlignVCenter
                    }

                    TextField {
                        width: parent.width - 148

                        text: root.proxy ? root.proxy.password : ""
                        echoMode: TextInput.Password
                        selectByMouse: true

                        onTextEdited: if (root.proxy) {
                            root.proxy.setPassword(text)
                        }
                    }
                }
            }
}
