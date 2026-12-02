import QtQuick
import QtQuick.Controls.Basic
import YaMusic 1.0

// Тестовая страница истории прослушиваний: те же треки, что в
// /music-history, с переходом в плеер по нажатию.
Item {
    id: root

    property var controller: null

    readonly property var historyModel:
        root.controller ? root.controller.recentListeningModel : null

    readonly property int trackCount:
        root.historyModel ? Number(root.historyModel.count) : 0

    width: parent ? parent.width : 0
    implicitHeight: content.implicitHeight + 40
    height: implicitHeight

    Column {
        id: content

        width: parent.width
        spacing: 14

        Label {
            width: parent.width

            text: qsTr("История прослушиваний")
            color: AppTheme.textPrimary
            font.pixelSize: 24
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }

        Label {
            width: parent.width

            text: qsTr("Пока пусто")
            color: AppTheme.textMuted
            font.pixelSize: 13
            visible: root.trackCount === 0
        }

        Repeater {
            model: root.historyModel

            delegate: TrackRow {
                width: content.width

                controller: root.controller
                rowIndex: index
                trackId: model.trackId
                title: model.title
                artist: model.artist
                artistId: model.artistId
                album: model.album
                albumId: model.albumId
                coverUri: model.coverUri
                durationMs: model.durationMs
                showLike: true

                onActivated: {
                    if (root.controller) root.controller.selectRecentListening(index)
                }
            }
        }
    }
}
