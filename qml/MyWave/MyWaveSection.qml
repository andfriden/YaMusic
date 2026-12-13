import QtQuick
import QtQuick.Controls.Basic
import YaMusic 1.0

pragma ComponentBehavior: Bound

Item {
    id: root

    property var controller: null
    property bool compactMode: false
    property bool waveLiked: false

    readonly property bool hasController:
        root.controller !== null && root.controller !== undefined

    readonly property var waveModel:
        root.hasController ? root.controller.myWaveModel : null

    readonly property int trackCount:
        root.waveModel !== null && root.waveModel !== undefined
            ? Number(root.waveModel.count)
            : 0

    readonly property bool hasTracks: root.trackCount > 0

    readonly property int horizontalMargin: root.compactMode ? 12 : 20
    readonly property int verticalMargin: root.compactMode ? 12 : 20
    readonly property int contentSpacing: root.compactMode ? 10 : 14
    readonly property int headerHeight: root.compactMode ? 28 : 38
    readonly property int trackHeight: root.compactMode ? 58 : 68
    readonly property int trackSpacing: 6
    readonly property int accentHeight: 3

    readonly property int maxVisibleTracks: root.compactMode ? 5 : 10

    readonly property int visibleTrackCount:
        Math.min(root.trackCount, root.maxVisibleTracks)

    readonly property int listHeight:
        root.visibleTrackCount > 0
            ? root.visibleTrackCount * root.trackHeight +
              Math.max(0, root.visibleTrackCount - 1) * root.trackSpacing
            : 0

    readonly property int contentHeight:
        root.hasTracks
            ? root.headerHeight + root.accentHeight + root.contentSpacing * 2 + root.listHeight
            : root.headerHeight

    implicitHeight:
        root.hasTracks ? root.verticalMargin * 2 + root.contentHeight : 0

    Rectangle {
        anchors.fill: parent

        visible: root.hasTracks

        radius: root.compactMode ? 10 : 14
        color: AppTheme.panel
        border.width: 1
        border.color: AppTheme.borderSubtle
    }

    Row {
        visible: root.hasTracks
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.rightMargin: root.horizontalMargin
        anchors.topMargin: root.verticalMargin
        spacing: 12
        z: 2

        Text {
            text: root.waveLiked ? "♥" : "♡"
            color: root.waveLiked ? AppTheme.accent : AppTheme.textSecondary
            font.pixelSize: 16

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor

                onClicked: {
                    if (!root.hasController) return
                    root.waveLiked = !root.waveLiked
                    root.controller.likeMyWave(root.waveLiked)
                }
            }
        }

        Text {
            height: 18
            text: qsTr("Поделиться")
            color: AppTheme.textSecondary
            font.pixelSize: 12
            verticalAlignment: Text.AlignVCenter

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor

                onClicked: {
                    if (root.hasController) root.controller.shareMyWave()
                }
            }
        }
    }

    Column {
        id: contentColumn

        x: root.horizontalMargin
        y: root.verticalMargin

        width: Math.max(0, root.width - root.horizontalMargin * 2)
        height: Math.max(0, root.height - root.verticalMargin * 2)
        clip: true

        spacing: root.contentSpacing

        Label {
            width: root.hasTracks ? Math.max(0, parent.width - 96) : parent.width
            height: root.headerHeight

            text: qsTr("Моя волна")

            color: AppTheme.textPrimary
            font.pixelSize: root.compactMode ? 18 : 26
            font.bold: true

            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            maximumLineCount: 1
        }

        // Градиентный акцентный штрих под заголовком «Моя волна».
        Rectangle {
            width: 46
            height: root.accentHeight
            radius: 1.5

            gradient: Gradient {
                GradientStop { position: 0.0; color: AppTheme.accent }
                GradientStop { position: 1.0; color: AppTheme.mauveAccent }
            }
        }

        ListView {
            id: trackList
            objectName: "myWaveTrackList"

            property var controller: root.controller
            property var hasController: root.hasController
            property int rowHeight: root.trackHeight
            property bool compact: root.compactMode

            width: parent.width
            height: Math.max(0, Math.min(root.listHeight,
                contentColumn.height - root.headerHeight - root.accentHeight
                - root.contentSpacing * 2))

            model: root.waveModel

            clip: true
            spacing: root.trackSpacing

            boundsBehavior: Flickable.StopAtBounds
            interactive: root.trackCount * root.trackHeight
                + Math.max(0, root.trackCount - 1) * root.trackSpacing > height
            cacheBuffer: root.trackHeight * 3

            ScrollBar.vertical: ScrollBar {
                policy: trackList.interactive
                    ? ScrollBar.AsNeeded
                    : ScrollBar.AlwaysOff
            }

            Connections {
                target: root.waveModel
                function onModelReset() { trackList.positionViewAtBeginning() }
            }

            delegate: Item {
                id: waveTrack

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

                width: ListView.view.width -
                    (ListView.view.ScrollBar.vertical.visible ? 10 : 0)
                // qmllint disable missing-property
                height: ListView.view.rowHeight
                // qmllint enable missing-property

                TrackRow {
                    anchors.fill: parent

                    // qmllint disable missing-property
                    controller: ListView.view.controller
                    // qmllint enable missing-property
                    rowIndex: waveTrack.index
                    trackId: waveTrack.trackId
                    title: waveTrack.title
                    version: waveTrack.version
                    artist: waveTrack.artist
                    artistId: waveTrack.artistId
                    artists: waveTrack.artists
                    album: waveTrack.album
                    albumId: waveTrack.albumId
                    coverUri: waveTrack.coverUri
                    durationMs: waveTrack.durationMs

                    // В модели "Моей волны" trackId есть, но подсвечиваем
                    // по паре title+artist — так надёжнее при повторах
                    currentMatch: "titleArtist"

                    // qmllint disable missing-property
                    rowHeight: ListView.view.rowHeight
                    // qmllint enable missing-property
                    showAdd: false
                    showLike: false
                    showDislike: true

                    // Альбом в компактном режиме скрываем — не хватает ширины
                    // qmllint disable missing-property
                    showAlbum: !ListView.view.compact && waveTrack.album.length > 0
                    // qmllint enable missing-property

                    onActivated: {
                        // qmllint disable missing-property
                        const hasController = waveTrack.view.hasController
                        const tracks = waveTrack.view.controller
                        // qmllint enable missing-property

                        if (hasController) {
                            tracks.selectMyWaveTrack(waveTrack.index)
                        }
                    }
                }
            }
        }
    }
}