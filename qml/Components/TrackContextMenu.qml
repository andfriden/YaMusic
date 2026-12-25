import QtQuick
import QtQuick.Controls.Basic
import YaMusic 1.0

pragma ComponentBehavior: Bound

// Контекстное меню трека: те же действия, что доступны в списках и плеере,
// плюс запуск «Моей волны» по этому треку.
Menu {
    id: root

    property var controller
    property string trackId: ""
    // Не title: у Menu это FINAL-свойство заголовка меню.
    property string trackTitle: ""
    property string artist: ""
    property string artistId: ""
    property string album: ""
    property string albumId: ""
    property string coverUri: ""
    property int durationMs: 0
    property bool liked: false
    property bool disliked: false
    property bool showAdd: false

    signal addToPlaylistRequested()

    readonly property bool hasController:
        root.controller !== null && root.controller !== undefined

    readonly property var about:
        root.hasController && root.controller.lyricsController !== undefined
            ? root.controller.lyricsController
            : null

    readonly property bool hasTrack: root.trackId.length > 0

    // Локальный трек: действия, которые уходят в API Яндекса, недоступны.
    readonly property bool localTrack: root.trackId.indexOf("local-") === 0

    padding: 6
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    background: Rectangle {
        implicitWidth: 250
        implicitHeight: 6

        radius: 10
        color: AppTheme.panel
        border.width: 1
        border.color: AppTheme.border
    }

    component TrackMenuItem: MenuItem {
        id: item

        contentItem: Text {
            leftPadding: 10
            rightPadding: 10

            text: item.text
            font.pixelSize: 13
            color: item.enabled
                ? (item.highlighted ? AppTheme.accent : AppTheme.textPrimary)
                : AppTheme.textMuted
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
        }

        background: Rectangle {
            implicitHeight: 32
            radius: 6
            color: item.highlighted ? AppTheme.panelHover : "transparent"
        }
    }

    component TrackMenuSeparator: MenuSeparator {
        contentItem: Rectangle {
            implicitHeight: 1
            color: AppTheme.borderSubtle
        }
    }

    TrackMenuItem {
        text: qsTr("Моя волна по треку")

        visible: !root.localTrack
        enabled: root.hasTrack && root.hasController &&
            root.controller.stationsController !== undefined

        onTriggered: {
            if (root.hasController && root.controller.stationsController) {
                root.controller.stationsController.startTrackWave(root.trackId, root.trackTitle)
            }
        }
    }

    TrackMenuItem {
        text: root.liked
            ? qsTr("Убрать из «Мне нравится»")
            : qsTr("Нравится")

        visible: !root.localTrack
        enabled: root.hasTrack && root.hasController

        onTriggered: {
            if (root.hasController) {
                root.controller.toggleLike(root.trackId, root.liked)
            }
        }
    }

    TrackMenuItem {
        text: root.disliked
            ? qsTr("Убрать дизлайк")
            : qsTr("Не нравится")

        visible: !root.localTrack
        enabled: root.hasTrack && root.hasController

        onTriggered: {
            if (root.hasController) {
                root.controller.toggleDislike(root.trackId, root.disliked)
            }
        }
    }

    TrackMenuSeparator {}

    TrackMenuItem {
        text: qsTr("Добавить в плейлист")

        visible: root.showAdd && !root.localTrack
        enabled: root.hasTrack && root.hasController

        onTriggered: root.addToPlaylistRequested()
    }

    TrackMenuItem {
        text: qsTr("Скачать")

        visible: !root.localTrack
        enabled: root.hasTrack && root.hasController

        onTriggered: {
            if (!root.hasController) {
                return
            }

            root.controller.downloadTrack(
                root.trackId,
                root.trackTitle,
                root.artist,
                root.album,
                root.coverUri,
                root.durationMs
            )
        }
    }

    TrackMenuItem {
        text: qsTr("О треке")

        visible: !root.localTrack
        enabled: root.hasTrack && root.about !== null

        onTriggered: {
            if (root.about === null) return
            root.about.loadTrackAbout(root.trackId, root.albumId)
            aboutDialog.open()
        }
    }

    TrackMenuSeparator {}

    TrackMenuItem {
        text: qsTr("Перейти к исполнителю")

        enabled: root.artistId.length > 0 && root.hasController

        onTriggered: {
            if (root.hasController) {
                root.controller.loadArtist(root.artistId)
            }
        }
    }

    TrackMenuItem {
        text: qsTr("Перейти к альбому")

        enabled: root.albumId.length > 0 && root.hasController

        onTriggered: {
            if (root.hasController) {
                root.controller.loadAlbum(root.albumId)
            }
        }
    }

    TrackMenuItem {
        text: qsTr("Скопировать «Исполнитель — Название»")

        enabled: root.hasController

        onTriggered: {
            if (root.hasController) {
                root.controller.copyTrack(root.trackTitle, root.artist)
            }
        }
    }

    Dialog {
        id: aboutDialog

        parent: Overlay.overlay
        anchors.centerIn: Overlay.overlay
        modal: true
        padding: 16

        width: Math.min(460, (parent ? parent.width : 460) - 48)
        height: Math.min(520, (parent ? parent.height : 520) - 80)

        background: Rectangle {
            radius: 12
            color: AppTheme.panel
            border.width: 1
            border.color: AppTheme.border
        }

        contentItem: Column {
            spacing: 8

            Text {
                width: parent.width
                text: qsTr("О треке")
                color: AppTheme.textPrimary
                font.pixelSize: 16
                font.bold: true
                elide: Text.ElideRight
            }

            Text {
                width: parent.width
                text: root.trackTitle
                color: AppTheme.textPrimary
                font.pixelSize: 13
                elide: Text.ElideRight
            }

            Text {
                width: parent.width
                text: root.artist
                color: AppTheme.textSecondary
                font.pixelSize: 12
                elide: Text.ElideRight
            }

            ScrollView {
                width: parent.width
                height: Math.max(80, aboutDialog.availableHeight - 96)
                clip: true

                Column {
                    width: parent.width
                    spacing: 8

                    Text {
                        width: parent.width
                        text: root.about !== null ? root.about.trackDescription : ""
                        visible: text.length > 0
                        color: AppTheme.textSecondary
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }

                    Repeater {
                        model: root.about !== null ? root.about.trackCredits : []

                        delegate: Row {
                            id: creditRow

                            required property var modelData

                            width: parent.width
                            spacing: 6

                            Text {
                                width: 130
                                text: creditRow.modelData.role
                                color: AppTheme.textSecondary
                                font.pixelSize: 12
                                elide: Text.ElideRight
                            }

                            Text {
                                width: Math.max(0, parent.width - 136)
                                text: creditRow.modelData.value
                                color: AppTheme.textPrimary
                                font.pixelSize: 12
                                wrapMode: Text.WordWrap
                            }
                        }
                    }

                    Text {
                        width: parent.width
                        text: qsTr("Загрузка…")
                        visible: root.about !== null && root.about.trackAboutLoading
                        color: AppTheme.textMuted
                        font.pixelSize: 12
                    }
                }
            }
        }
    }
}
