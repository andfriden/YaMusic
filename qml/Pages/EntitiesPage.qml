import QtQuick
import QtQuick.Controls.Basic
import YaMusic 1.0

pragma ComponentBehavior: Bound

// «Смотреть всё» у блока лендинга: альбомы, плейлисты и исполнители.
Item {
    id: root

    property var controller: null

    readonly property var items: root.controller ? root.controller.entities : []
    readonly property bool loading: root.controller ? root.controller.entitiesLoading : false

    width: parent ? parent.width : 0
    implicitHeight: content.implicitHeight + 40
    height: implicitHeight

    Column {
        id: content

        width: parent.width
        spacing: 18

        Label {
            width: parent.width
            height: text.length > 0 ? 32 : 0

            text: root.controller ? root.controller.entitiesTitle : ""
            color: AppTheme.textPrimary
            font.pixelSize: 24
            font.weight: Font.DemiBold
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            maximumLineCount: 1
            visible: text.length > 0
        }

        Label {
            width: parent.width

            text: qsTr("Загрузка…")
            color: AppTheme.textMuted
            font.pixelSize: 13
            visible: root.loading
        }

        Label {
            width: parent.width

            text: qsTr("Здесь пока ничего нет")
            color: AppTheme.textMuted
            font.pixelSize: 13
            visible: !root.loading && root.items.length === 0
        }

        Flow {
            property var controller: root.controller

            width: parent.width
            spacing: 18

            Repeater {
                model: root.items

                delegate: Item {
                    id: card

                    required property var modelData
                    required property int index

                    readonly property var host: parent

                    width: 164
                    height: 232

                    Column {
                        width: parent.width
                        spacing: 8

                        Rectangle {
                            width: 164
                            height: 164
                            radius: card.modelData.round ? 82 : 10
                            clip: true
                            color: AppTheme.panel

                            Image {
                                anchors.fill: parent
                                sourceSize: Qt.size(328, 328)
                                fillMode: Image.PreserveAspectCrop
                                source: card.modelData.coverUri &&
                                    card.modelData.coverUri.length > 0
                                    ? "image://yandex/" + card.modelData.coverUri +
                                        "?size=328"
                                    : ""
                            }
                        }

                        Text {
                            width: parent.width

                            text: card.modelData.title || ""
                            color: AppTheme.textPrimary
                            font.pixelSize: 13
                            wrapMode: Text.WordWrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }

                        Text {
                            width: parent.width

                            text: card.modelData.subtitle || ""
                            color: AppTheme.textSecondary
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            maximumLineCount: 1
                            elide: Text.ElideRight
                            visible: text.length > 0
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor

                        onClicked: {
                            if (card.host.controller) card.host.controller.openEntity(card.index)
                        }
                    }
                }
            }
        }
    }
}
