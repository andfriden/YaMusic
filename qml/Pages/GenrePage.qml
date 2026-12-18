import QtQuick
import QtQuick.Controls.Basic
import YaMusic 1.0

pragma ComponentBehavior: Bound

Item {
    id: root

    property var controller: null
    property string genreId: ""
    property string genreTitle: ""
    property string genreImage: ""
    property string genreColor: ""

    readonly property var genreController:
        root.controller !== null && root.controller !== undefined &&
        root.controller.genreController !== null && root.controller.genreController !== undefined
            ? root.controller.genreController
            : null

    // Кнопка радио поверх цветной обложки жанра: на светлой теме
    // тёмный текст, на тёмной — акцент
    readonly property color radioButtonColor:
        AppTheme.dark
            ? AppTheme.accent
            : Qt.rgba(0, 0, 0, 0.84)

    readonly property color radioButtonHoverColor:
        AppTheme.dark
            ? AppTheme.accentHover
            : Qt.rgba(0.15, 0.15, 0.15, 1.0)

    readonly property int margin: 20

    width: parent ? parent.width : 0
    implicitWidth: width
    implicitHeight: contentColumn.implicitHeight + 48
    height: implicitHeight

    Rectangle {
        anchors.fill: parent
        color: AppTheme.backgroundPrimary
    }

    Column {
        id: contentColumn

        width: root.width - root.margin * 2
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: root.margin

        spacing: 28

        Row {
            width: parent.width
            height: 180

            spacing: 24

            Rectangle {
                width: 180
                height: 180

                radius: 14
                color: root.genreColor.length > 0 ? root.genreColor : AppTheme.panel
                clip: true

                Image {
                    anchors.fill: parent

                    source: root.genreImage.length > 0
                        ? "image://yandex/" + root.genreImage
                        : ""

                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    cache: true
                }
            }

            Column {
                anchors.verticalCenter: parent.verticalCenter

                width: parent.width - 204
                spacing: 8

                Label {
                    width: parent.width

                    text: root.genreTitle
                    color: AppTheme.textPrimary
                    font.pixelSize: 32
                    font.bold: true
                    elide: Text.ElideRight
                }

                Label {
                    text: root.genreController && root.genreController.genreLoading
                        ? "Загрузка плейлистов..."
                        : root.genreController && root.genreController.genrePlaylists &&
                          root.genreController.genrePlaylists.length > 0
                            ? root.genreController.genrePlaylists.length + " плейлистов"
                            : ""

                    color: AppTheme.textSecondary
                    font.pixelSize: 15
                }

                Rectangle {
                    id: radioButton

                    visible: root.genreId.length > 0

                    width: radioLabel.implicitWidth + 32
                    height: 36

                    radius: 8
                    color: radioMouse.containsMouse
                        ? root.radioButtonHoverColor
                        : root.radioButtonColor

                    Behavior on color {
                        ColorAnimation { duration: 140; easing.type: Easing.OutCubic }
                    }

                    enabled: !root.genreController || !root.genreController.stationLoading
                    opacity: enabled ? 1.0 : 0.5

                    Label {
                        id: radioLabel

                        anchors.centerIn: parent

                        text: root.genreController && root.genreController.stationLoading
                            ? "Загрузка..."
                            : "▶  Радио"

                        color: AppTheme.accentOn
                        font.pixelSize: 13
                        font.bold: true
                    }

                    MouseArea {
                        id: radioMouse

                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        enabled: parent.enabled

                        onClicked: {
                            if (root.genreController) {
                                root.genreController.loadGenreStation(root.genreId)
                            }
                        }
                    }
                }
            }
        }

        Rectangle {
            width: parent.width

            height: root.genreController !== null &&
                root.genreController.stationModel !== null &&
                root.genreController.stationModel.count > 0
                ? 60 + Math.min(root.genreController.stationModel.count, 6) * 68
                : 0

            radius: 12
            color: AppTheme.panel
            border.width: 1
            border.color: AppTheme.borderSubtle

            visible: height > 0

            Column {
                anchors.fill: parent
                anchors.margins: 14

                spacing: 10

                Label {
                    width: parent.width

                    text: qsTr("Радиостанция")
                    color: AppTheme.textPrimary
                    font.pixelSize: 22
                    font.bold: true
                }

                ListView {
                    id: stationView

                    // В Bound-режиме делегат не видит root: контроллер
                    // объявлен на самом списке.
                    property var controller: root.controller

                    width: parent.width
                    height: Math.min(count, 6) * 68

                    model: root.genreController !== null
                        ? root.genreController.stationModel
                        : null

                    clip: true
                    spacing: 4

                    interactive: count > 6

                    ScrollBar.vertical: ScrollBar {
                        policy: stationView.count > 6 ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
                    }

                    delegate: Item {
                        id: stationRow

                        readonly property var view: ListView.view

                        required property int index
                        required property string trackId
                        required property string title
                        required property string version
                        required property string artist
                        required property string artistId
                        required property var artists
                        required property string coverUri
                        required property int durationMs

                        width: view.width
                        height: 64

                        TrackRow {
                            anchors.fill: parent

                            // qmllint disable missing-property
                            controller: stationRow.view.controller
                            // qmllint enable missing-property
                            rowIndex: stationRow.index
                            trackId: stationRow.trackId
                            title: stationRow.title
                            version: stationRow.version
                            artist: stationRow.artist
                            artistId: stationRow.artistId
                            artists: stationRow.artists
                            coverUri: stationRow.coverUri
                            durationMs: stationRow.durationMs
                            showAlbum: false

                            onActivated: {
                                if (controller) {
                                    controller.selectGenreStationTrack(
                                        stationRow.index)
                                }
                            }
                        }
                    }
                }
            }
        }

        Label {
            width: parent.width

            text: qsTr("Плейлисты")
            color: AppTheme.textPrimary
            font.pixelSize: 24
            font.bold: true
        }

        GenrePlaylistsGrid {
            width: parent.width
            controller: root.controller
            genreController: root.genreController
        }

    }

    onGenreIdChanged: {
        if (root.genreController !== null && root.genreId.length > 0) {
            root.genreController.loadGenre(root.genreId)
        }
    }
}