import QtQuick
import QtQuick.Controls.Basic
import YaMusic 1.0

pragma ComponentBehavior: Bound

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

        // Делегаты под Bound не видят root: контроллер живёт на колонке.
        property var controller: root.controller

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

            delegate: Item {
                id: historyRow

                required property int index
                required property string trackId
                required property string title
                required property string version
                required property string artist
                required property string artistId
                required property string album
                required property string albumId
                required property string coverUri
                required property int durationMs

                readonly property var host: parent

                width: historyRow.host.width
                height: 64

                // TrackRow объявляет те же имена, поэтому роли передаём
                // из обёртки: повторно объявить required property нельзя.
                TrackRow {
                    anchors.fill: parent

                    controller: historyRow.host.controller
                    rowIndex: historyRow.index
                    trackId: historyRow.trackId
                    title: historyRow.title
                    version: historyRow.version
                    artist: historyRow.artist
                    artistId: historyRow.artistId
                    album: historyRow.album
                    albumId: historyRow.albumId
                    coverUri: historyRow.coverUri
                    durationMs: historyRow.durationMs
                    showLike: true

                    onActivated: {
                        if (historyRow.host.controller) {
                            historyRow.host.controller.selectRecentListening(
                                historyRow.index)
                        }
                    }
                }
            }
        }
    }
}
