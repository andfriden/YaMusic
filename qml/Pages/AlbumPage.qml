import QtQuick
import QtQuick.Controls.Basic
import YaMusic 1.0

pragma ComponentBehavior: Bound

Item {
    id: root

    property var controller
    property bool filterOpen: false

    width: parent ? parent.width : 0
    implicitHeight: pageColumn.implicitHeight + 56

    readonly property var albumController:
        root.controller !== null && root.controller !== undefined &&
        root.controller.albumController !== null && root.controller.albumController !== undefined
            ? root.controller.albumController
            : null

    readonly property var albumModel:
        root.albumController !== null &&
        root.albumController.albumModel !== null && root.albumController.albumModel !== undefined
            ? root.albumController.albumModel
            : null

    readonly property bool loading:
        root.albumController !== null && root.albumController.loading === true

    readonly property bool hasAlbum:
        root.albumController !== null && root.albumController.albumId !== ""

    readonly property int trackCount:
        root.albumModel !== null ? root.albumModel.count : 0

    readonly property string albumTitle:
        root.albumController !== null
            ? String(root.albumController.currentAlbumTitle || "")
            : ""

    readonly property string albumArtworkUri:
        root.albumController !== null
            ? String(root.albumController.currentAlbumCoverUri || "")
            : ""

    // Есть ли в альбоме треки, которые Яндекс отдаёт в Music API:
    // у книг и части подкастов звук доступен только во внешнем сервисе.
    readonly property bool hasPlayableTracks:
        root.albumController !== null &&
        root.albumController.currentAlbumPlayable === true

    readonly property string externalText:
        root.albumController !== null
            ? String(root.albumController.currentAlbumExternalText || "")
            : ""

    readonly property string externalUrl:
        root.albumController !== null
            ? String(root.albumController.currentAlbumExternalUrl || "")
            : ""

    function openFilter() {
        root.filterOpen = true
        Qt.callLater(function() {
            albumFilterField.forceActiveFocus()
            albumFilterField.selectAll()
        })
    }

    function closeFilter() {
        albumFilterField.text = ""
        root.filterOpen = false
        if (root.albumModel !== null) {
            root.albumModel.filterText = ""
        }
        albumFilterField.focus = false
    }

    Component.onDestruction: {
        if (root.albumModel !== null) {
            root.albumModel.filterText = ""
        }
    }

    Shortcut {
        sequence: StandardKey.Find
        enabled: root.visible && root.hasAlbum
        onActivated: root.openFilter()
    }

    Connections {
        target: root.albumController

        function onAlbumChanged() {
            if (root.albumModel !== null) {
                root.albumModel.filterText = ""
            }
            albumFilterField.text = ""
            root.filterOpen = false
        }
    }

    PlaylistPicker {
        id: addToPlaylistPopup
        controller: root.controller
    }

    Rectangle {
        anchors.fill: parent
        color: AppTheme.backgroundPrimary
    }

    // Контент скроллит внешний ScrollView в MainLayout
    Column {
        id: pageColumn

        width: root.width
        spacing: 20

        Label {
            width: parent.width
            height: 42

            text: root.albumTitle.length > 0 ? root.albumTitle : qsTr("Альбом")

            color: AppTheme.textPrimary
            font.pixelSize: 32
            font.weight: Font.DemiBold

            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            maximumLineCount: 1
        }

        Rectangle {
            width: parent.width
            height: 216

            radius: 14
            color: AppTheme.panel
            border.width: 1
            border.color: AppTheme.borderSubtle

            Row {
                anchors.fill: parent
                anchors.margins: 18

                spacing: 20

                Rectangle {
                    width: 180
                    height: 180

                    anchors.verticalCenter: parent.verticalCenter

                    radius: 10
                    color: AppTheme.artworkPlaceholder
                    clip: true

                    Image {
                        id: albumImage

                        anchors.fill: parent

                        source: root.albumArtworkUri.length > 0
                            ? "image://yandex/" + root.albumArtworkUri
                            : ""

                        sourceSize: Qt.size(180, 180)

                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                        cache: true
                        smooth: true

                        visible: status === Image.Ready
                    }

                    Label {
                        anchors.centerIn: parent

                        text: "♪"
                        color: AppTheme.textMuted
                        font.pixelSize: 40

                        visible: albumImage.status !== Image.Ready
                    }

                    Rectangle {
                        anchors.fill: parent
                        radius: 10

                        color: "transparent"
                        border.width: 1
                        border.color: AppTheme.border
                    }
                }

                Column {
                    width: parent.width - 200

                    anchors.verticalCenter: parent.verticalCenter

                    spacing: 8

                    Label {
                        text: qsTr("АЛЬБОМ")
                        color: AppTheme.textMuted
                        font.pixelSize: 12
                        font.bold: true
                    }

                    Row {
                        width: parent.width
                        spacing: 10

                        Label {
                            width: parent.width - albumLikeButton.width -
                                albumDownloadButton.width - parent.spacing * 2

                            text: root.albumTitle.length > 0 ? root.albumTitle : qsTr("Альбом")

                            color: AppTheme.textPrimary
                            font.pixelSize: 30
                            font.weight: Font.DemiBold

                            elide: Text.ElideRight
                            maximumLineCount: 2
                        }

                        Item {
                            id: albumLikeButton

                            width: 36
                            height: 36

                            anchors.verticalCenter: parent.verticalCenter

                            visible: root.albumController !== null &&
                                root.albumController.albumId !== ""

                            Label {
                                anchors.centerIn: parent

                                text: root.controller && root.controller.currentAlbumLiked ? "♥" : "♡"
                                color: root.controller && root.controller.currentAlbumLiked
                                    ? AppTheme.accent
                                    : AppTheme.textSecondary
                                font.pixelSize: 22
                            }

                            MouseArea {
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor

                                onClicked: {
                                    if (root.controller) {
                                        root.controller.toggleAlbumLike()
                                    }
                                }
                            }
                        }

                        // Скачать весь альбом в очередь загрузок.
                        Rectangle {
                            id: albumDownloadButton

                            width: albumDownloadLabel.implicitWidth + 24
                            height: 32

                            anchors.verticalCenter: parent.verticalCenter

                            radius: 8
                            color: albumDownloadMouse.containsMouse
                                ? AppTheme.panelHover
                                : AppTheme.panel

                            border.width: 1
                            border.color: AppTheme.borderSubtle

                            visible: root.albumController !== null &&
                                root.albumController.albumId !== "" &&
                                root.trackCount > 0

                            Label {
                                id: albumDownloadLabel

                                anchors.centerIn: parent

                                text: qsTr("↓ Скачать")
                                color: albumDownloadMouse.containsMouse
                                    ? AppTheme.textPrimary
                                    : AppTheme.textSecondary
                                font.pixelSize: 12
                            }

                            MouseArea {
                                id: albumDownloadMouse

                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor

                                onClicked: {
                                    if (root.controller) {
                                        root.controller.downloadCurrentAlbum()
                                    }
                                }
                            }
                        }
                    }

                    Label {
                        text: root.trackCount > 0
                            ? root.trackCount +
                              (root.trackCount === 1 ? qsTr(" трек") : qsTr(" трека"))
                            : qsTr("Нет треков")

                        color: AppTheme.textSecondary
                        font.pixelSize: 13
                    }

                    Label {
                        // Тип релиза: "single" → «Сингл», "compilation" → «Сборник».
                        // Обычный альбом и пустое значение — подпись не нужна,
                        // сверху уже стоит «АЛЬБОМ».
                        visible: root.albumController !== null &&
                            root.albumController.currentAlbumType === "single" ||
                            root.albumController !== null &&
                            root.albumController.currentAlbumType === "compilation"

                        text: root.albumController.currentAlbumType === "single"
                            ? qsTr("Сингл")
                            : qsTr("Сборник")

                        color: AppTheme.textSecondary
                        font.pixelSize: 13
                    }

                    Label {
                        visible: root.albumController !== null &&
                            root.albumController.currentAlbumDescription.length > 0

                        width: parent.width
                        wrapMode: Text.WordWrap

                        text: root.albumController.currentAlbumDescription
                        color: AppTheme.textSecondary
                        font.pixelSize: 13

                        // Длинные описания не растягивают шапку: первые две
                        // строки, остальное обрезается.
                        elide: Text.ElideRight
                        maximumLineCount: 2
                    }
                }
            }
        }

        // У книг и части подкастов звука в Music API нет: API кладёт
        // в альбом готовую ссылку-переход во внешний сервис.
        Item {
            width: parent.width
            height: root.externalUrl.length > 0
                ? root.hasPlayableTracks ? 52 : 74
                : 0

            visible: height > 0

            Rectangle {
                id: externalButton

                width: Math.min(260, parent.width)
                height: 44

                anchors.top: parent.top

                radius: 10

                color: externalMouseArea.containsMouse
                    ? AppTheme.accent
                    : AppTheme.panelActive

                border.width: 1
                border.color: AppTheme.borderSubtle

                Behavior on color {
                    ColorAnimation { duration: 120 }
                }

                Label {
                    anchors.centerIn: parent

                    text: root.externalText.length > 0
                        ? root.externalText
                        : qsTr("Слушать в Яндекс Книгах")

                    color: externalMouseArea.containsMouse
                        ? AppTheme.accentOn
                        : AppTheme.textPrimary

                    font.pixelSize: 14
                    font.weight: Font.Medium
                }

                MouseArea {
                    id: externalMouseArea

                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor

                    onClicked: Qt.openUrlExternally(root.externalUrl)
                }
            }

            Label {
                anchors.top: externalButton.bottom
                anchors.topMargin: 6

                width: parent.width

                visible: !root.hasPlayableTracks

                text: qsTr("Прослушивание доступно только в Яндекс Книгах")

                color: AppTheme.textMuted
                font.pixelSize: 12
                elide: Text.ElideRight
            }
        }

        Row {
            id: albumFilterRow

            visible: root.filterOpen || albumFilterField.text.length > 0

            width: parent.width
            height: 32
            spacing: 8

            TextField {
                id: albumFilterField

                objectName: "albumFilterField"

                width: parent.width - albumFilterClear.width - parent.spacing
                height: 32

                placeholderText: qsTr("Фильтр: название, артист или альбом")
                color: AppTheme.textPrimary
                placeholderTextColor: AppTheme.textMuted
                selectByMouse: true
                leftPadding: 10
                rightPadding: 10

                background: Rectangle {
                    radius: 8
                    color: AppTheme.panelSecondary
                    border.width: 1
                    border.color: albumFilterField.activeFocus
                        ? AppTheme.accent
                        : AppTheme.borderSubtle
                }

                onTextChanged: {
                    if (root.albumModel !== null) {
                        root.albumModel.filterText = text
                    }
                }

                Keys.onEscapePressed: root.closeFilter()
            }

            Rectangle {
                id: albumFilterClear

                width: 72
                height: 32
                radius: 8

                color: albumFilterClearMouse.containsMouse
                    ? AppTheme.panelHover
                    : AppTheme.panelSecondary

                border.width: 1
                border.color: AppTheme.borderSubtle

                Label {
                    anchors.centerIn: parent
                    text: qsTr("Сбросить")
                    color: AppTheme.textPrimary
                    font.pixelSize: 12
                }

                MouseArea {
                    id: albumFilterClearMouse

                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor

                    onClicked: root.closeFilter()
                }
            }
        }

        Rectangle {
            width: parent.width

            height: root.trackCount > 0
                ? 14 + 26 + 10 + Math.min(root.trackCount, 6) * 64 +
                  Math.max(Math.min(root.trackCount, 6) - 1, 0) * 4 + 14
                : 14 + 26 + 10 + 72 + 14

            radius: 12
            color: AppTheme.panel
            border.width: 1
            border.color: AppTheme.borderSubtle

            Column {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                anchors.topMargin: 14
                anchors.bottomMargin: 14

                spacing: 10

                Label {
                    width: parent.width
                    height: 26

                    text: qsTr("Треки")

                    color: AppTheme.textPrimary
                    font.pixelSize: 22
                    font.bold: true

                    verticalAlignment: Text.AlignVCenter
                }

                ListView {
                    id: tracksView

                    property var controller: root.controller
                    property var albumTracks: root.albumController
                    property var addPopup: addToPlaylistPopup

                    width: parent.width

                    height: root.trackCount > 0
                        ? Math.min(root.trackCount, 6) * 64 +
                          Math.max(Math.min(root.trackCount, 6) - 1, 0) * 4
                        : 72

                    model: root.albumModel

                    clip: true
                    spacing: 4

                    interactive: root.trackCount > 6
                    boundsBehavior: Flickable.StopAtBounds

                    ScrollBar.vertical: ScrollBar {
                        policy: tracksView.count > 6 ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
                    }

                    delegate: Item {
                        id: albumTrack

                        readonly property var view: ListView.view

                        required property int index
                        required property string trackId
                        required property string title
                        required property string version
                        required property string artist
                        required property string artistId
                        required property var artists
                        required property string albumId
                        required property string coverUri
                        required property int durationMs
                        required property bool liked
                        required property bool available

                        width: view.width -
                            (view.count > 6 ? 8 : 0)
                        height: 64

                        // Недоступные дорожки приглушаем, но клик оставляем —
                        // он объяснит причину вместо запроса, который вернёт 403.
                        opacity: albumTrack.available === false ? 0.45 : 1.0

                        TrackRow {
                            anchors.fill: parent

                            controller: albumTrack.view.controller
                            rowIndex: albumTrack.index
                            trackId: albumTrack.trackId
                            title: albumTrack.title
                            version: albumTrack.version
                            artist: albumTrack.artist
                            artistId: albumTrack.artistId
                            artists: albumTrack.artists
                            albumId: albumTrack.albumId
                            coverUri: albumTrack.coverUri
                            durationMs: albumTrack.durationMs
                            liked: albumTrack.liked
                            showLike: true
                            showDislike: true
                            showAdd: true

                            // Мы уже в этом альбоме — название трека не ссылка.
                            titleLinkToAlbum: false

                            rowHeight: 64
                            coverSize: 48
                            cornerRadius: 8

                            onActivated: {
                                // qmllint disable missing-property
                                const albums = albumTrack.view.albumTracks
                                // qmllint enable missing-property
                                if (albums !== null) {
                                    albums.selectAlbumTrack(albumTrack.index)
                                }
                            }

                            onAddRequested: function(trackId, albumId) {
                                // qmllint disable missing-property
                                const popup = albumTrack.view.addPopup
                                // qmllint enable missing-property
                                popup.trackId = trackId
                                popup.albumId = albumId
                                popup.open()
                            }
                        }
                    }

                    // Пустое состояние
                    Rectangle {

                        width: parent.width
                        height: 72

                        radius: 8
                        color: AppTheme.panelSecondary
                        border.width: 1
                        border.color: AppTheme.borderSubtle

                        visible: root.trackCount === 0 && !root.loading

                        Label {
                            anchors.centerIn: parent

                            text: albumFilterField.text.trim().length > 0
                                ? qsTr("Ничего не найдено")
                                : qsTr("Треки не найдены")
                            color: AppTheme.textMuted
                            font.pixelSize: 14
                        }
                    }
                }
            }
        }

        // Нижний отступ
        Item {
            width: 1
            height: 100
        }
    }

    BusyIndicator {
        id: loadingIndicator

        anchors.centerIn: parent

        width: 32
        height: 32

        running: root.loading
        visible: running
        z: 100
    }
}