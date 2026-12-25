import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Dialogs
import YaMusic 1.0

pragma ComponentBehavior: Bound

Item {
    id: root

    property var controller

    // Страница занимает всю высоту области просмотра, а не свою контентную.
    readonly property bool fillHeight: true

    readonly property var localMusic:
        root.controller !== null && root.controller !== undefined &&
        root.controller.localMusicController !== undefined
            ? root.controller.localMusicController
            : null

    readonly property var tracksModel:
        root.localMusic !== null ? root.localMusic.model : null

    readonly property bool scanning:
        root.localMusic !== null && root.localMusic.scanning

    readonly property var folders:
        root.localMusic !== null && root.localMusic.folders !== undefined
            ? root.localMusic.folders
            : []

    readonly property int totalTracks:
        root.localMusic !== null ? Number(root.localMusic.trackCount) : 0

    readonly property int visibleTracks:
        root.tracksModel !== null ? Number(root.tracksModel.count) : 0

    readonly property string activeSortField:
        root.tracksModel !== null && root.tracksModel.sortField !== undefined
            ? String(root.tracksModel.sortField)
            : "title"

    readonly property bool sortAscending:
        root.tracksModel !== null && root.tracksModel.sortAscending !== undefined
            ? Boolean(root.tracksModel.sortAscending)
            : true

    function setSortField(field) {
        if (root.tracksModel !== null) {
            root.tracksModel.sortField = field
        }
    }

    function toggleSortOrder() {
        if (root.tracksModel !== null) {
            root.tracksModel.sortAscending = !root.tracksModel.sortAscending
        }
    }

    width: parent ? parent.width : 0
    height: parent ? parent.height : 700
    implicitWidth: width
    implicitHeight: height

    FolderDialog {
        id: folderDialog

        title: qsTr("Выберите папку с музыкой")

        onAccepted: {
            if (root.localMusic !== null) {
                root.localMusic.addFolder(selectedFolder.toString())
            }
        }
    }

    component ActionButton: Rectangle {
        id: button

        property string label: ""
        property bool active: false

        signal clicked()

        implicitWidth: buttonLabel.implicitWidth + 24
        implicitHeight: 32

        radius: 7
        color: button.active
            ? AppTheme.panelActive
            : buttonMouse.containsMouse ? AppTheme.panelHover : AppTheme.panel

        border.width: 1
        border.color: button.active ? AppTheme.accent : AppTheme.borderSubtle
        opacity: button.enabled ? 1 : 0.5

        Label {
            id: buttonLabel

            anchors.centerIn: parent

            text: button.label
            color: AppTheme.textPrimary
            font.pixelSize: 12
        }

        MouseArea {
            id: buttonMouse

            anchors.fill: parent
            enabled: button.enabled
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor

            onClicked: button.clicked()
        }
    }

    Rectangle {
        anchors.fill: parent
        color: AppTheme.backgroundPrimary
    }

    Flickable {
        id: pageFlickable

        anchors.fill: parent

        clip: true
        boundsBehavior: Flickable.StopAtBounds

        contentWidth: width
        contentHeight: contentColumn.implicitHeight + 40

        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        Column {
            id: contentColumn

            property var controller: root.controller

            width: pageFlickable.width - 40
            anchors.left: parent.left
            anchors.leftMargin: 20
            anchors.top: parent.top
            anchors.topMargin: 20

            spacing: 16

            RowLayout {
                width: parent.width
                spacing: 10

                Label {
                    Layout.fillWidth: true

                    text: qsTr("Локальная музыка")
                    color: AppTheme.textPrimary
                    font.pixelSize: 28
                    font.bold: true
                }

                ActionButton {
                    label: qsTr("Добавить папку")

                    onClicked: folderDialog.open()
                }

                ActionButton {
                    label: qsTr("Пересканировать")
                    enabled: root.folders.length > 0 && !root.scanning

                    onClicked: {
                        if (root.localMusic !== null) {
                            root.localMusic.rescan()
                        }
                    }
                }

                ActionButton {
                    visible: root.scanning
                    label: qsTr("Отменить")

                    onClicked: {
                        if (root.localMusic !== null) {
                            root.localMusic.cancelScan()
                        }
                    }
                }
            }

            Column {
                width: parent.width
                spacing: 8

                Label {
                    text: qsTr("Папки с музыкой")
                    color: AppTheme.textPrimary
                    font.pixelSize: 16
                    font.bold: true
                }

                Label {
                    width: parent.width
                    visible: root.folders.length === 0

                    text: qsTr("Папки ещё не выбраны. Добавьте папку с аудиофайлами — приложение просканирует её в фоне.")
                    color: AppTheme.textSecondary
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                }

                Repeater {
                    model: root.folders

                    delegate: Rectangle {
                        id: folderRow

                        required property var modelData

                        readonly property var host: parent
                        readonly property string folderPath: String(folderRow.modelData || "")
                        readonly property var localMusic: folderRow.host ? folderRow.host.localMusic : null
                        readonly property bool available: folderRow.localMusic !== null && folderRow.localMusic !== undefined
                            ? folderRow.localMusic.isFolderAvailable(folderRow.folderPath)
                            : true

                        width: folderRow.host ? folderRow.host.width : 0
                        height: 44

                        radius: 8
                        color: AppTheme.panelSecondary
                        border.width: 1
                        border.color: AppTheme.borderSubtle

                        Label {
                            anchors.left: parent.left
                            anchors.leftMargin: 14
                            anchors.right: folderRemoveButton.left
                            anchors.rightMargin: 10
                            anchors.verticalCenter: parent.verticalCenter

                            text: folderRow.available
                                ? folderRow.folderPath
                                : folderRow.folderPath + "  (" + qsTr("недоступна") + ")"

                            color: folderRow.available ? AppTheme.textPrimary : AppTheme.textMuted
                            font.pixelSize: 13
                            elide: Text.ElideMiddle
                        }

                        Rectangle {
                            id: folderRemoveButton

                            anchors.right: parent.right
                            anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter

                            width: 76
                            height: 28

                            radius: 7
                            color: folderRemoveMouse.containsMouse ? AppTheme.panelHover : "transparent"
                            border.width: 1
                            border.color: AppTheme.borderSubtle

                            Label {
                                anchors.centerIn: parent

                                text: qsTr("Убрать")
                                color: AppTheme.textSecondary
                                font.pixelSize: 11
                            }

                            MouseArea {
                                id: folderRemoveMouse

                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor

                                onClicked: {
                                    if (folderRow.localMusic !== null && folderRow.localMusic !== undefined) {
                                        folderRow.localMusic.removeFolder(folderRow.folderPath)
                                    }
                                }
                            }
                        }
                    }
                }
            }

            RowLayout {
                width: parent.width
                spacing: 12

                Label {
                    Layout.fillWidth: true

                    text: root.totalTracks > 0
                        ? (root.visibleTracks === root.totalTracks
                            ? qsTr("Треков: %1").arg(root.totalTracks)
                            : qsTr("Показано: %1 из %2").arg(root.visibleTracks).arg(root.totalTracks))
                        : qsTr("Треков пока нет")

                    color: AppTheme.textSecondary
                    font.pixelSize: 13
                }

                ActionButton {
                    visible: root.visibleTracks > 0
                    label: qsTr("Слушать все")

                    onClicked: {
                        if (root.localMusic !== null) {
                            root.localMusic.playAll()
                        }
                    }
                }
            }

            RowLayout {
                width: parent.width
                visible: root.scanning
                spacing: 12

                Label {
                    text: root.localMusic !== null && root.localMusic.totalFiles > 0
                        ? qsTr("Сканирование… %1 из %2")
                            .arg(root.localMusic.scannedFiles)
                            .arg(root.localMusic.totalFiles)
                        : qsTr("Сканирование…")

                    color: AppTheme.textSecondary
                    font.pixelSize: 12
                }

                Rectangle {
                    Layout.fillWidth: true
                    height: 4
                    radius: 2
                    color: AppTheme.borderSubtle

                    Rectangle {
                        width: parent.width * (root.localMusic !== null ? root.localMusic.scanProgress : 0) / 100
                        height: parent.height
                        radius: 2
                        color: AppTheme.accent
                    }
                }
            }

            TextField {
                id: searchField

                width: parent.width
                height: 36

                placeholderText: qsTr("Поиск: название, исполнитель, альбом")
                color: AppTheme.textPrimary
                placeholderTextColor: AppTheme.textMuted
                selectionColor: AppTheme.accent
                selectedTextColor: AppTheme.textPrimary
                font.pixelSize: 13

                background: Rectangle {
                    radius: 9
                    color: searchField.activeFocus ? AppTheme.panelActive : AppTheme.panel
                    border.width: 1
                    border.color: searchField.activeFocus ? AppTheme.accent : AppTheme.borderSubtle
                }

                onTextChanged: {
                    if (root.tracksModel !== null) {
                        root.tracksModel.filterText = text
                    }
                }
            }

            RowLayout {
                width: parent.width
                spacing: 8

                Label {
                    text: qsTr("Сортировка:")
                    color: AppTheme.textSecondary
                    font.pixelSize: 12
                }

                ActionButton {
                    label: qsTr("Название")
                    active: root.activeSortField === "title"
                    onClicked: root.setSortField("title")
                }

                ActionButton {
                    label: qsTr("Исполнитель")
                    active: root.activeSortField === "artist"
                    onClicked: root.setSortField("artist")
                }

                ActionButton {
                    label: qsTr("Альбом")
                    active: root.activeSortField === "album"
                    onClicked: root.setSortField("album")
                }

                ActionButton {
                    label: qsTr("Длительность")
                    active: root.activeSortField === "duration"
                    onClicked: root.setSortField("duration")
                }

                ActionButton {
                    label: root.sortAscending ? "↑" : "↓"

                    onClicked: root.toggleSortOrder()
                }
            }

            Label {
                width: parent.width
                visible: root.totalTracks === 0 && root.folders.length > 0 && !root.scanning

                text: qsTr("В выбранных папках не найдено аудиофайлов")
                color: AppTheme.textSecondary
                font.pixelSize: 13
            }

            Label {
                width: parent.width
                visible: root.totalTracks > 0 && root.visibleTracks === 0

                text: qsTr("Ничего не найдено по запросу")
                color: AppTheme.textSecondary
                font.pixelSize: 13
            }

            Repeater {
                model: root.visibleTracks > 0 ? root.tracksModel : null

                delegate: Item {
                    id: localRow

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

                    width: localRow.host ? localRow.host.width : 0
                    height: 64

                    TrackRow {
                        anchors.fill: parent

                        controller: localRow.host ? localRow.host.controller : null
                        rowIndex: localRow.index
                        trackId: localRow.trackId
                        title: localRow.title
                        version: localRow.version
                        artist: localRow.artist
                        artistId: localRow.artistId
                        album: localRow.album
                        albumId: localRow.albumId
                        coverUri: localRow.coverUri
                        durationMs: localRow.durationMs
                        showAlbum: true
                        showLike: false
                        titleLinkToAlbum: false

                        onActivated: {
                            if (localRow.host && localRow.host.controller &&
                                localRow.host.controller.localMusicController) {
                                localRow.host.controller.localMusicController.playTrack(localRow.index)
                            }
                        }
                    }
                }
            }
        }
    }
}
