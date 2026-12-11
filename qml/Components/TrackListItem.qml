import QtQuick
import YaMusic 1.0

pragma ComponentBehavior: Bound

// Строка трека в очереди и списке похожих.
Item {
        id: item

        required property int sourceIndex
        required property string title
        required property string artist
        required property string artistId
        required property string coverUri
        required property int durationMs

        // Все исполнители трека: [{"id", "name"}]. Если список не задан,
        // ссылки строятся из одного artist/artistId.
        property var artists: []
        property var controller: null
        property color accent: AppTheme.accent

        readonly property var linkArtists: {
            if (item.artists && item.artists.length > 0) {
                return item.artists
            }
            if (item.artist.length > 0) {
                return [{
                    id: item.artistId,
                    name: item.artist
                }]
            }
            return []
        }

        readonly property bool hasController:
            item.controller !== null && item.controller !== undefined

        signal activated()

        width: parent ? parent.width : 0
        height: 60

        Rectangle {
            anchors.fill: parent
            radius: 8

            color: itemMouse.containsMouse
                ? Qt.rgba(item.accent.r, item.accent.g, item.accent.b, 0.14)
                : "transparent"

            Behavior on color {
                ColorAnimation { duration: 140; easing.type: Easing.OutCubic }
            }

            Image {
                id: itemArtwork

                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter

                width: 46
                height: 46

                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                cache: true

                source: item.coverUri.length > 0
                    ? "image://yandex/" + item.coverUri
                    : ""

                Rectangle {
                    anchors.fill: parent

                    visible: itemArtwork.status !== Image.Ready

                    radius: 6
                    color: AppTheme.artworkPlaceholder

                    Icon {
                        anchors.centerIn: parent

                        glyph: "note"
                        color: AppTheme.textMuted
                        size: 18
                        strokeWidth: 1.7
                    }
                }
            }

            Column {
                anchors.left: itemArtwork.right
                anchors.right: durationText.left
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: 12
                anchors.rightMargin: 8

                spacing: 2

                Text {
                    width: parent.width

                    text: item.title || ""
                    color: AppTheme.textPrimary
                    font.pixelSize: 13

                    elide: Text.ElideRight
                }

                ArtistLinks {
                    width: parent.width
                    clip: true

                    artists: item.linkArtists
                    controller: item.controller
                    // qmllint disable missing-property
                    pixelSize: Qt.application.font.pixelSize
                    // qmllint enable missing-property
                    baseColor: AppTheme.textSecondary
                }
            }

            Text {
                id: durationText

                anchors.right: parent.right
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter

                text: AppTheme.formatTime(item.durationMs)
                color: AppTheme.textMuted
                font.pixelSize: 11
            }

            MouseArea {
                id: itemMouse

                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor

                acceptedButtons: Qt.LeftButton | Qt.RightButton

                onClicked: function(mouse) {
                    if (mouse.button === Qt.LeftButton) {
                        item.activated()
                    }
                }

                onPressed: function(mouse) {
                    if (mouse.button !== Qt.RightButton || !item.hasController) {
                        return
                    }

                    item.controller.copyTrack(item.title, item.artist)
                }
            }
        }
    }
