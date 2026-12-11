import QtQuick
import YaMusic 1.0

pragma ComponentBehavior: Bound

// Панель очереди и похожих треков в развёрнутом плеере.
Item {
    id: queuePanel

    property var controller: null
    property color accent: AppTheme.accent
    property string sourceTitle: ""
    property bool showingSimilar: false

    readonly property bool hasController:
        queuePanel.controller !== null && queuePanel.controller !== undefined

    width: parent ? parent.width * 0.42 : 0
    height: parent ? parent.height : 0

    Text {
        id: sourceTitleLabel

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top

        text: queuePanel.sourceTitle
        color: AppTheme.textPrimary
        font.pixelSize: 20
        font.weight: Font.DemiBold

        elide: Text.ElideRight
        visible: text.length > 0
    }

    Rectangle {
        id: previousTrackCard

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: sourceTitleLabel.visible ? sourceTitleLabel.bottom : parent.top
        anchors.topMargin: sourceTitleLabel.visible ? 16 : 0

        height: 68
        radius: 10

        color: Qt.rgba(
            queuePanel.accent.r, queuePanel.accent.g, queuePanel.accent.b,
            previousMouseArea.containsMouse ? 0.12 : 0.055)

        border.width: 1
        border.color: Qt.rgba(
            queuePanel.accent.r, queuePanel.accent.g, queuePanel.accent.b, 0.10)

        opacity: 0.72
        visible: queuePanel.hasPreviousTrack()

        Image {
            id: previousArtwork

            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: 9

            width: 48
            height: 48

            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true

            source: {
                const uri = String(queuePanel.previousTrackData().coverUri || "")
                return uri.length > 0 ? "image://yandex/" + uri : ""
            }

            Rectangle {
                anchors.fill: parent

                visible: previousArtwork.status !== Image.Ready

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
            anchors.left: previousArtwork.right
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: 12
            anchors.rightMargin: 12

            spacing: 2

            Text {
                width: parent.width

                text: queuePanel.previousTrackData().title || ""
                color: AppTheme.textSecondary
                font.pixelSize: 13

                elide: Text.ElideRight
            }

            Text {
                width: parent.width

                text: queuePanel.previousTrackData().artist || ""
                color: AppTheme.textMuted
                font.pixelSize: 12

                elide: Text.ElideRight
            }
        }

        MouseArea {
            id: previousMouseArea

            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor

            enabled: queuePanel.hasPreviousTrack()

            onClicked: {
                queuePanel.selectQueueTrack(queuePanel.currentTrackIndex() - 1)
            }
        }
    }

    Row {
        id: queueHeader

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: previousTrackCard.visible
            ? previousTrackCard.bottom
            : (sourceTitleLabel.visible ? sourceTitleLabel.bottom : parent.top)
        anchors.topMargin: previousTrackCard.visible || sourceTitleLabel.visible ? 22 : 0

        height: 36
        spacing: 16

        Rectangle {
            id: upNextTab

            width: upNextLabel.implicitWidth + 16
            height: 32

            radius: 6
            color: !queuePanel.showingSimilar
                ? Qt.rgba(queuePanel.accent.r, queuePanel.accent.g, queuePanel.accent.b, 0.14)
                : "transparent"

            Text {
                id: upNextLabel

                anchors.centerIn: parent

                text: qsTr("Далее")
                color: !queuePanel.showingSimilar ? queuePanel.accent : AppTheme.textSecondary
                font.pixelSize: 14
                font.weight: Font.DemiBold
            }

            MouseArea {
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor

                onClicked: queuePanel.showingSimilar = false
            }
        }

        Rectangle {
            id: similarTab

            width: similarLabel.implicitWidth + 16
            height: 32

            radius: 6
            color: queuePanel.showingSimilar
                ? Qt.rgba(queuePanel.accent.r, queuePanel.accent.g, queuePanel.accent.b, 0.14)
                : "transparent"

            Text {
                id: similarLabel

                anchors.centerIn: parent

                text: qsTr("Похожие")
                color: queuePanel.showingSimilar ? queuePanel.accent : AppTheme.textSecondary
                font.pixelSize: 14
                font.weight: Font.DemiBold
            }

            MouseArea {
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor

                onClicked: queuePanel.showingSimilar = true
            }
        }
    }

    ListView {
        id: queueView

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: queueHeader.bottom
        anchors.bottom: parent.bottom
        anchors.topMargin: 10

        spacing: 5
        clip: true

        visible: !queuePanel.showingSimilar

        model: upNextModel

        delegate: TrackListItem {
            controller: queuePanel.controller
            accent: queuePanel.accent

            onActivated: queuePanel.selectQueueTrack(sourceIndex)
        }
    }

    ListView {
        id: similarView

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: queueHeader.bottom
        anchors.bottom: parent.bottom
        anchors.topMargin: 10

        spacing: 5
        clip: true

        visible: queuePanel.showingSimilar

        model: queuePanel.hasController ? queuePanel.controller.similarTracksModel : null

        delegate: TrackListItem {
            required property var modelData

            controller: queuePanel.controller
            accent: queuePanel.accent
            artists: modelData.artists

            onActivated: {
                if (queuePanel.hasController) {
                    queuePanel.controller.selectSimilarTrack(sourceIndex)
                }
            }
        }
    }

    ListModel {
        id: upNextModel
    }

    Connections {
        target: queuePanel.controller

        function onCurrentTrackChanged() {
            queuePanel.rebuildUpNext()
        }

        function onQueueChanged() {
            queuePanel.rebuildUpNext()
        }

        function onPlaybackSourceChanged() {
            queuePanel.rebuildUpNext()
        }
    }

    Component.onCompleted: {
        queuePanel.rebuildUpNext()
    }

    function currentTrackIndex() {
        if (!queuePanel.hasController) {
            return -1
        }

        return Number(queuePanel.controller.queueCurrentIndex)
    }

    function hasPreviousTrack() {
        return queuePanel.currentTrackIndex() > 0
    }

    function previousTrackData() {
        const empty = {
            id: "", title: "", artist: "", artistId: "",
            coverUri: "", durationMs: 0
        }

        const currentIndex = queuePanel.currentTrackIndex()

        if (currentIndex <= 0 || !queuePanel.hasController) {
            return empty
        }

        const data = queuePanel.controller.queueTrackData(currentIndex - 1)

        return data !== null && data !== undefined ? data : empty
    }

    function rebuildUpNext() {
        upNextModel.clear()

        if (!queuePanel.hasController) {
            return
        }

        const count = Number(queuePanel.controller.queueCount)
        const currentIndex = Number(queuePanel.controller.queueCurrentIndex)

        if (count <= 0 || currentIndex < 0) {
            return
        }

        for (let i = currentIndex + 1; i < count; ++i) {
            const track = queuePanel.controller.queueTrackData(i)

            if (track === null || track === undefined) {
                continue
            }

            if (String(track.id || "").length === 0) {
                continue
            }

            upNextModel.append({
                sourceIndex: i,
                title: String(track.title || ""),
                artist: String(track.artist || ""),
                artistId: String(track.artistId || ""),
                coverUri: String(track.coverUri || ""),
                durationMs: Number(track.durationMs || 0)
            })
        }
    }

    function selectQueueTrack(index) {
        if (!queuePanel.hasController) {
            return
        }

        const sourceType = String(queuePanel.controller.playbackSourceType || "")

        switch (sourceType) {
            case "myWave":
                queuePanel.controller.selectMyWaveTrack(index)
                break
            case "playlist":
                queuePanel.controller.selectPlaylistTrack(index)
                break
            case "likes":
                queuePanel.controller.selectLikedTrack(index)
                break
            case "album":
                queuePanel.controller.selectAlbumTrack(index)
                break
            case "artist":
                queuePanel.controller.selectArtistTrack(index)
                break
            case "search":
                queuePanel.controller.selectSearchResult(index)
                break
            default:
                break
        }
    }
}
