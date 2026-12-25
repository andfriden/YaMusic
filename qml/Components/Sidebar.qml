import QtQuick
import QtQuick.Controls.Basic
import YaMusic 1.0

pragma ComponentBehavior: Bound

Item {
    id: root

    property string currentSection: "home"
    property int sidebarWidth: 220
    property var controller

    signal sectionSelected(string section)

    readonly property int itemHeight: 40

    implicitWidth: root.sidebarWidth
    implicitHeight: column.height

    Rectangle {
        anchors.fill: parent
        color: AppTheme.backgroundSecondary
    }

    Rectangle {
        anchors.top: parent.top
        anchors.right: parent.right
        width: 1
        height: parent.height
        color: AppTheme.divider
    }

    Column {
        id: column

        width: parent.width

        // ---- Бренд ----
        Item {
            width: parent.width
            height: 64

            Text {
                anchors.left: parent.left
                anchors.leftMargin: 20
                anchors.verticalCenter: parent.verticalCenter

                text: qsTr("YaMusic")
                color: AppTheme.textPrimary
                font.pixelSize: 20
                font.weight: Font.Bold
            }
        }

        // ---- Навигация ----
        Repeater {
            model: [
                { title: qsTr("Главная"), section: "home", glyph: "note" },
                { title: qsTr("Поиск"), section: "search", glyph: "search" },
                { title: qsTr("Моя волна"), section: "wave", glyph: "wave" },
                { title: qsTr("Новые релизы"), section: "releases", glyph: "chart" },
                { title: qsTr("Жанры"), section: "genres", glyph: "genre" },
                { title: qsTr("Станции"), section: "stations", glyph: "station" },
                { title: qsTr("Подкасты"), section: "podcasts", glyph: "podcast" },
                { title: qsTr("Плейлисты"), section: "playlists", glyph: "playlist" },
                { title: qsTr("Локальная музыка"), section: "local", glyph: "folder" },
                { title: qsTr("Спорт"), section: "sport", glyph: "sport" },
                { title: qsTr("Мне нравится"), section: "liked", glyph: "heartFilled" },
                { title: qsTr("Загрузки"), section: "downloads", glyph: "download" },
                { title: qsTr("Статистика"), section: "stats", glyph: "stats" },
                { title: qsTr("Настройки"), section: "settings", glyph: "settings" }
            ]

            delegate: Item {
                id: navItem

                required property var modelData

                readonly property bool active:
                    root.currentSection === modelData.section

                Accessible.role: Accessible.PageTab
                Accessible.name: navItem.modelData.title
                Accessible.selected: navItem.active
                Accessible.onPressAction:
                    root.sectionSelected(navItem.modelData.section)

                width: parent.width
                height: root.itemHeight

                Rectangle {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12

                    radius: 10

                    color: navItem.active
                        ? AppTheme.panelActive
                        : navMouse.containsMouse ? AppTheme.panelHover : "transparent"

                    Behavior on color {
                        ColorAnimation { duration: 100 }
                    }
                }

                Row {
                    anchors.left: parent.left
                    anchors.leftMargin: 24
                    anchors.right: parent.right
                    anchors.rightMargin: 12
                    anchors.verticalCenter: parent.verticalCenter

                    spacing: 12

                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        glyph: navItem.modelData.glyph
                        color: navItem.active ? AppTheme.textPrimary : AppTheme.textSecondary
                        size: 17
                    }

                    Text {
                        anchors.verticalCenter: parent.verticalCenter

                        text: navItem.modelData.title
                        color: navItem.active ? AppTheme.textPrimary : AppTheme.textSecondary
                        font.pixelSize: 14
                        font.weight: navItem.active ? Font.DemiBold : Font.Normal

                        elide: Text.ElideRight
                    }
                }

                MouseArea {
                    id: navMouse

                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor

                    onClicked: root.sectionSelected(navItem.modelData.section)
                }
            }
        }

        // ---- Закреплённое ----
        Item {
            width: parent.width
            height: 26

            visible: root.controller !== null && root.controller !== undefined &&
                     root.controller.pins !== undefined && root.controller.pins.length > 0

            Text {
                anchors.left: parent.left
                anchors.leftMargin: 24
                anchors.verticalCenter: parent.verticalCenter

                text: qsTr("Закреплённое")
                color: AppTheme.textMuted
                font.pixelSize: 11
            }
        }

        Repeater {
            model: root.controller !== null && root.controller !== undefined &&
                   root.controller.pins !== undefined
                ? root.controller.pins
                : []

            delegate: Item {
                id: pinItem

                required property var modelData

                Accessible.role: Accessible.Button
                Accessible.name: pinItem.modelData.title
                Accessible.onPressAction: {
                    if (root.controller !== null && root.controller !== undefined) {
                        root.controller.openPin(modelData.target)
                    }
                }

                width: parent.width
                height: 36

                Rectangle {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12

                    radius: 8
                    color: pinMouse.containsMouse ? AppTheme.panelHover : "transparent"
                }

                Row {
                    anchors.left: parent.left
                    anchors.leftMargin: 24
                    anchors.right: parent.right
                    anchors.rightMargin: 12
                    anchors.verticalCenter: parent.verticalCenter

                    spacing: 10

                    Image {
                        width: 22
                        height: 22
                        sourceSize: Qt.size(22, 22)
                        fillMode: Image.PreserveAspectCrop
                        visible: pinItem.modelData.coverUri.length > 0
                        source: pinItem.modelData.coverUri.length > 0
                            ? (pinItem.modelData.coverUri.indexOf("http") === 0
                                ? pinItem.modelData.coverUri
                                : "image://yandex/" + pinItem.modelData.coverUri + "?size=44")
                            : ""
                    }

                    Text {
                        width: Math.max(0, parent.width - 32)
                        text: pinItem.modelData.title
                        color: AppTheme.textSecondary
                        font.pixelSize: 13
                        elide: Text.ElideRight
                    }
                }

                MouseArea {
                    id: pinMouse

                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor

                    onClicked: root.controller.openPin(pinItem.modelData.target)
                }
            }
        }
    }
}