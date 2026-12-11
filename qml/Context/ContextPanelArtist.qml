import QtQuick
import QtQuick.Controls.Basic
import YaMusic 1.0

pragma ComponentBehavior: Bound

Item {
    id: root

    property var controller

    readonly property var artistController:
        root.controller !== null && root.controller !== undefined &&
        root.controller.artistController !== undefined && root.controller.artistController !== null
            ? root.controller.artistController
            : null

    readonly property var similarArtistsModel:
        root.artistController !== null &&
        root.artistController.similarArtistsModel !== undefined &&
        root.artistController.similarArtistsModel !== null
            ? root.artistController.similarArtistsModel
            : null

    Rectangle {
        id: panel

        anchors.fill: parent

        color: AppTheme.backgroundSecondary
        border.width: 1
        border.color: AppTheme.borderSubtle
        radius: 12

        Column {
            anchors.fill: parent
            anchors.margins: 14

            spacing: 12

            Label {
                width: parent.width

                text: qsTr("Похожие исполнители")
                color: AppTheme.textPrimary
                font.pixelSize: 17
                font.bold: true
                elide: Text.ElideRight
            }

            Label {
                width: parent.width

                text: qsTr("Исполнители с похожим звучанием")
                color: AppTheme.textMuted
                font.pixelSize: 11
                wrapMode: Text.WordWrap
            }

            Item {
                width: parent.width
                height: parent.height - 70

                ListView {
                    id: artistsView

                    property var artistController: root.artistController

                    anchors.fill: parent

                    clip: true
                    spacing: 8

                    model: root.similarArtistsModel

                    boundsBehavior: Flickable.StopAtBounds

                    ScrollBar.vertical: ScrollBar {
                        policy: artistsView.contentHeight > artistsView.height
                            ? ScrollBar.AsNeeded
                            : ScrollBar.AlwaysOff
                    }

                    delegate: Rectangle {
                        id: artistRow

                        readonly property var view: ListView.view

                        required property int index
                        required property string artistId
                        required property string name
                        required property string coverUri

                        width: ListView.view.width
                        height: 58

                        radius: 8
                        color: mouseArea.containsMouse
                            ? AppTheme.panelActive
                            : AppTheme.panelSecondary

                        border.width: 1
                        border.color: mouseArea.containsMouse
                            ? AppTheme.border
                            : AppTheme.borderSubtle

                        Rectangle {
                            id: artwork

                            width: 44
                            height: 44

                            anchors.left: parent.left
                            anchors.leftMargin: 7
                            anchors.verticalCenter: parent.verticalCenter

                            radius: width / 2
                            color: AppTheme.artworkPlaceholder
                            clip: true

                            Image {
                                id: image

                                anchors.fill: parent

                                source: artistRow.coverUri.length > 0
                                    ? "image://yandex/" + artistRow.coverUri
                                    : ""
                                sourceSize: Qt.size(44, 44)

                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                cache: true

                                visible: status === Image.Ready
                            }

                            Label {
                                anchors.centerIn: parent

                                text: "♪"
                                color: AppTheme.textMuted
                                font.pixelSize: 18

                                visible: image.status !== Image.Ready
                            }
                        }

                        Column {
                            anchors.left: artwork.right
                            anchors.leftMargin: 11
                            anchors.right: parent.right
                            anchors.rightMargin: 10
                            anchors.verticalCenter: parent.verticalCenter

                            spacing: 2

                            Label {
                                width: parent.width

                                text: artistRow.name
                                color: AppTheme.textPrimary
                                font.pixelSize: 13
                                font.bold: true
                                elide: Text.ElideRight
                            }

                            Label {
                                width: parent.width

                                text: qsTr("Исполнитель")
                                color: AppTheme.textMuted
                                font.pixelSize: 11
                            }
                        }

                        MouseArea {
                            id: mouseArea

                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor

                            onClicked: {
                                // qmllint disable missing-property
                                const artists = artistRow.view.artistController
                                // qmllint enable missing-property

                                if (artists !== null) {
                                    artists.selectSimilarArtist(artistRow.index)
                                }
                            }
                        }
                    }
                }

                Label {
                    anchors.centerIn: parent

                    width: parent.width - 20

                    text: root.artistController !== null && root.artistController.loading
                        ? qsTr("Загрузка...")
                        : qsTr("Нет похожих исполнителей")

                    color: AppTheme.textDisabled
                    font.pixelSize: 12

                    horizontalAlignment: Text.AlignHCenter
                    visible: artistsView.count === 0
                }
            }
        }
    }
}