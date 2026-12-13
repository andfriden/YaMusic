import QtQuick
import QtQuick.Controls.Basic
import YaMusic 1.0

pragma ComponentBehavior: Bound

Item {
    id: root

    property var controller

    PlaylistPicker {
        id: addToPlaylistPopup
        controller: root.controller
    }

    Rectangle {
        anchors.fill: parent

        radius: 10
        color: AppTheme.panel
        border.width: 1
        border.color: AppTheme.borderSubtle

        Column {
            anchors.fill: parent
            anchors.margins: 12

            spacing: 12

            Row {
                width: parent.width
                spacing: 10

                Label {
                    text: root.controller && root.controller.currentPlaylistTitle
                        ? root.controller.currentPlaylistTitle
                        : qsTr("Плейлист")

                    color: AppTheme.textPrimary
                    font.pixelSize: 18
                    font.bold: true

                    anchors.verticalCenter: parent.verticalCenter
                }

                Label {
                    text: root.controller && root.controller.currentPlaylistTrackCount > 0
                        ? root.controller.currentPlaylistTrackCount + qsTr(" треков")
                        : ""

                    color: AppTheme.textSecondary

                    anchors.verticalCenter: parent.verticalCenter
                }
            }

            ListView {
                id: tracksView

                property var controller: root.controller
                property var addPopup: addToPlaylistPopup
                property int rowHeight: 68
                property bool removable:
                    tracksView.controller !== null &&
                    tracksView.controller.currentPlaylistKind > 0

                width: parent.width
                height: parent.height - 45

                clip: true
                spacing: 6

                model: root.controller && root.controller.playlistModel
                    ? root.controller.playlistModel
                    : null

                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                delegate: Item {
                    id: playlistTrack

                    readonly property var view: ListView.view

                    required property int index
                    required property string trackId
                    required property string title
                    required property string version
                    required property string artist
                    required property string artistId
                    required property var artists
                    required property string album
                    required property string albumId
                    required property string coverUri
                    required property int durationMs
                    required property bool liked

                    width: view.width -
                        (view.ScrollBar.vertical.visible ? 10 : 0)
                    height: view.rowHeight

                    TrackRow {
                        anchors.fill: parent

                        controller: playlistTrack.view.controller
                        rowIndex: playlistTrack.index
                        trackId: playlistTrack.trackId
                        title: playlistTrack.title
                        version: playlistTrack.version
                        artist: playlistTrack.artist
                        artistId: playlistTrack.artistId
                        artists: playlistTrack.artists
                        album: playlistTrack.album
                        albumId: playlistTrack.albumId
                        coverUri: playlistTrack.coverUri
                        durationMs: playlistTrack.durationMs
                        liked: playlistTrack.liked
                        showLike: true
                        showDislike: true
                        showAdd: true
                        // qmllint disable missing-property
                        showRemove: playlistTrack.view.removable
                        // qmllint enable missing-property

                        onActivated: {
                            // qmllint disable missing-property
                            const tracks = playlistTrack.view.controller
                            // qmllint enable missing-property
                            if (tracks !== null) {
                                tracks.selectPlaylistTrack(playlistTrack.index)
                            }
                        }

                        onRemoveRequested: function(i) {
                            // qmllint disable missing-property
                            const tracks = playlistTrack.view.controller
                            // qmllint enable missing-property
                            if (tracks !== null) {
                                tracks.removeTrackFromPlaylist(i)
                            }
                        }

                        onAddRequested: function(trackId, albumId) {
                            // qmllint disable missing-property
                            const popup = playlistTrack.view.addPopup
                            // qmllint enable missing-property
                            popup.trackId = trackId
                            popup.albumId = albumId
                            popup.open()
                        }
                    }
                }

                Label {
                    anchors.centerIn: parent

                    text: root.controller && root.controller.loadingPlaylist
                        ? qsTr("Загрузка плейлиста...")
                        : qsTr("В плейлисте нет треков")

                    color: AppTheme.textSecondary
                    font.pixelSize: 13

                    visible: root.controller &&
                        (root.controller.loadingPlaylist ||
                         (root.controller.playlistModel !== null &&
                          root.controller.playlistModel.count === 0))
                }
            }
        }
    }
}