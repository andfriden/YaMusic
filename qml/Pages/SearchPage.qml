import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import YaMusic 1.0

pragma ComponentBehavior: Bound

Item {
    id: root

    property var controller

    // Страница занимает всю высоту области просмотра, а не свою контентную.
    readonly property bool fillHeight: true

    readonly property var searchController:
        root.controller !== null && root.controller !== undefined &&
        root.controller.searchController !== undefined
            ? root.controller.searchController
            : null

    readonly property var history:
        root.searchController !== null && root.searchController.history !== undefined
            ? root.searchController.history
            : []

    readonly property string correction:
        root.searchController !== null && root.searchController.correction !== undefined
            ? String(root.searchController.correction)
            : ""

    readonly property bool hasQuery:
        root.searchController !== null &&
        String(root.searchController.query || "").length > 0

    // Выбор подсказки из истории поиска. Живёт здесь, а не в делегате:
    // делегату в режиме Bound id компонента недоступны.
    function pickHistory(value) {
        searchBar.setText(String(value || ""))
        searchBar.performSearch()
    }

    // Живой поиск: подсказки чуть раньше, результаты — после паузы в наборе.
    function scheduleSearch(text) {
        const query = String(text || "").trim()

        if (query.length === 0) {
            suggestTimer.stop()
            liveSearchTimer.stop()

            if (root.searchController !== null) {
                root.searchController.requestSuggestions("")
                root.searchController.search("")
            }

            return
        }

        suggestTimer.restart()

        if (query.length >= 2) {
            liveSearchTimer.restart()
        } else {
            liveSearchTimer.stop()
        }
    }

    Timer {
        id: suggestTimer

        interval: 220
        repeat: false

        onTriggered: {
            if (root.searchController !== null) {
                root.searchController.requestSuggestions(searchBar.text)
            }
        }
    }

    Timer {
        id: liveSearchTimer

        interval: 350
        repeat: false

        onTriggered: {
            const query = searchBar.text.trim()

            if (query.length < 2) {
                return
            }

            if (root.searchController !== null) {
                root.searchController.search(query)
            }
        }
    }

    Component.onCompleted: searchBar.focusSearch()

    width: parent ? parent.width : 0
    height: parent ? parent.height : 700
    implicitWidth: width
    implicitHeight: height

    Rectangle {
        anchors.fill: parent
        color: AppTheme.backgroundPrimary
    }

    PlaylistPicker {
        id: addToPlaylistPopup
        controller: root.controller
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 16

        SearchBar {
            id: searchBar

            Layout.fillWidth: true
            Layout.preferredHeight: 42

            controller: root.controller

            onQueryEdited: function(text) {
                root.scheduleSearch(text)
            }
            onSearchSubmitted: {
                suggestTimer.stop()
                liveSearchTimer.stop()
            }
        }

        Label {
            Layout.fillWidth: true
            visible: root.correction.length > 0
            text: qsTr("Показаны результаты для «") + root.correction + "»"
            color: AppTheme.textSecondary
            font.pixelSize: 12
            elide: Text.ElideRight
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: !root.hasQuery
            spacing: 10

            Label {
                Layout.fillWidth: true
                visible: root.history.length > 0
                text: qsTr("Недавние запросы")
                color: AppTheme.textPrimary
                font.pixelSize: 18
                font.weight: Font.DemiBold
            }

            Flow {
                Layout.fillWidth: true
                spacing: 8
                visible: root.history.length > 0

                Repeater {
                    // В режиме Bound делегат не видит id компонента,
                    // поэтому ручку выбора передаём прямо в модели.
                    model: root.history.map(function(entry) {
                        return { value: entry, host: root }
                    })

                    delegate: Rectangle {
                        id: historyChip

                        required property var modelData

                        width: historyChipLabel.implicitWidth + 24
                        height: 32
                        radius: 16

                        color: historyMouse.containsMouse
                            ? AppTheme.panelActive
                            : AppTheme.panelSecondary

                        border.width: 1
                        border.color: AppTheme.borderSubtle

                        Text {
                            id: historyChipLabel

                            anchors.centerIn: parent
                            text: historyChip.modelData.value
                            color: AppTheme.textPrimary
                            font.pixelSize: 13
                        }

                        MouseArea {
                            id: historyMouse

                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor

                            onClicked: {
                                // qmllint disable missing-property
                                historyChip.modelData.host.pickHistory(historyChip.modelData.value)
                                // qmllint enable missing-property
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                visible: root.history.length > 0

                Item { Layout.fillWidth: true }

                Rectangle {
                    width: clearHistoryLabel.implicitWidth + 20
                    height: 30
                    radius: 8

                    color: clearHistoryMouse.containsMouse
                        ? AppTheme.panelHover
                        : "transparent"

                    Text {
                        id: clearHistoryLabel

                        anchors.centerIn: parent
                        text: qsTr("Очистить историю")
                        color: AppTheme.textSecondary
                        font.pixelSize: 12
                    }

                    MouseArea {
                        id: clearHistoryMouse

                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor

                        onClicked: {
                            if (root.searchController !== null) {
                                root.searchController.clearHistory()
                            }
                        }
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                visible: root.history.length === 0
                text: qsTr("Введите запрос — результаты появятся по мере ввода")
                color: AppTheme.textMuted
                font.pixelSize: 13
            }

            Item { Layout.fillHeight: true }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.hasQuery
            color: AppTheme.backgroundPrimary

            Column {
                anchors.fill: parent
                spacing: 8

                Rectangle {
                    width: parent.width
                    height: 36
                    color: AppTheme.backgroundPrimary

                    Row {
                        anchors.left: parent.left
                        anchors.leftMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 24

                        Repeater {
                            model: ["Треки", "Альбомы", "Исполнители", "Плейлисты"].map(function(name) {
                                return { name: name, host: tabBar }
                            })

                            delegate: Rectangle {
                                required property var modelData

                                width: tabLabel.implicitWidth + 16
                                height: 32
                                radius: 6

                                color: modelData.name === modelData.host.currentTab
                                    ? AppTheme.accent
                                    : "transparent"

                                Label {
                                    id: tabLabel

                                    anchors.centerIn: parent

                                    text: parent.modelData.name
                                    color: modelData.name === modelData.host.currentTab
                                        ? AppTheme.accentOn
                                        : AppTheme.textSecondary
                                    font.pixelSize: 13
                                    font.bold: modelData.name === modelData.host.currentTab
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor

                                    onClicked: {
                                        // qmllint disable missing-property
                                        parent.modelData.host.currentTab = parent.modelData.name
                                        // qmllint enable missing-property
                                    }
                                }
                            }
                        }
                    }
                }

                Item {
                    width: parent.width
                    height: parent.height - 44

                    ListView {
                        id: tracksView

                        property var controller: root.controller
                        property var addPopup: addToPlaylistPopup

                        visible: tabBar.currentIndex === 0
                        anchors.fill: parent

                        model: root.controller !== null ? root.controller.searchModel : null
                        clip: true
                        spacing: 6

                        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                        onAtYEndChanged: {
                            if (atYEnd && root.controller) {
                                root.controller.loadMoreSearchResults()
                            }
                        }

                        delegate: Item {
                            id: searchTrack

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

                            width: view.width -
                                (view.ScrollBar.vertical.visible ? 10 : 0)
                            height: 68

                            TrackRow {
                                anchors.fill: parent

                                controller: searchTrack.view.controller
                                rowIndex: searchTrack.index
                                trackId: searchTrack.trackId
                                title: searchTrack.title
                                version: searchTrack.version
                                artist: searchTrack.artist
                                artistId: searchTrack.artistId
                                artists: searchTrack.artists
                                album: searchTrack.album
                                albumId: searchTrack.albumId
                                coverUri: searchTrack.coverUri
                                durationMs: searchTrack.durationMs
                                showAdd: true

                                onActivated: {
                                    // qmllint disable missing-property
                                    const search = searchTrack.view.controller
                                    // qmllint enable missing-property
                                    if (search) {
                                        search.selectSearchResult(searchTrack.index)
                                    }
                                }

                                onAddRequested: function(trackId, albumId) {
                                    // qmllint disable missing-property
                                    const popup = searchTrack.view.addPopup
                                    // qmllint enable missing-property
                                    popup.trackId = trackId
                                    popup.albumId = albumId
                                    popup.open()
                                }
                            }
                        }

                        Label {
                            anchors.centerIn: parent

                            text: root.controller && root.controller.searching
                                ? qsTr("Поиск...")
                                : qsTr("Ничего не найдено")

                            color: AppTheme.textSecondary

                            visible: root.controller !== null &&
                                root.controller.searchModel.count === 0
                        }
                    }

                    ListView {
                        id: albumsView

                        property var controller: root.controller

                        visible: tabBar.currentIndex === 1
                        anchors.fill: parent

                        model: root.controller !== null ? root.controller.searchAlbumsModel : null
                        clip: true
                        spacing: 6

                        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                        delegate: Rectangle {
                            id: albumRow

                            required property int index
                            required property string albumId
                            required property string title
                            required property string coverUri
                            required property int year

                            readonly property var view: ListView.view

                            width: view.width -
                                (view.ScrollBar.vertical.visible ? 10 : 0)
                            height: 68
                            radius: 8

                            color: albumMouseArea.containsMouse
                                ? AppTheme.panelActive
                                : AppTheme.panelSecondary

                            MouseArea {
                                id: albumMouseArea

                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                z: 0

                                onClicked: {
                                    // qmllint disable missing-property
                                    const search = (albumRow.view.controller)
                                    // qmllint enable missing-property
                                    if (search) {
                                        search.selectSearchAlbum(index)
                                    }
                                }
                            }

                            Image {
                                id: albumCover

                                anchors.left: parent.left
                                anchors.leftMargin: 8
                                anchors.verticalCenter: parent.verticalCenter

                                width: 52
                                height: 52

                                source: coverUri.length > 0 ? "image://yandex/" + coverUri : ""
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                cache: true

                                Rectangle {
                                    anchors.fill: parent
                                    radius: 6
                                    color: AppTheme.surface

                                    visible: albumCover.status !== Image.Ready

                                    Label {
                                        anchors.centerIn: parent
                                        text: "♪"
                                        color: AppTheme.textSecondary
                                        font.pixelSize: 20
                                    }
                                }
                            }

                            Column {
                                anchors.left: albumCover.right
                                anchors.leftMargin: 12
                                anchors.right: yearLabel.left
                                anchors.rightMargin: 12
                                anchors.verticalCenter: parent.verticalCenter

                                spacing: 2

                                Label {
                                    width: parent.width

                                    text: title.length > 0 ? title : qsTr("Без названия")
                                    color: AppTheme.textPrimary
                                    font.pixelSize: 14
                                    font.bold: true
                                    elide: Text.ElideRight
                                }

                                Label {
                                    width: parent.width

                                    text: year > 0 ? String(year) : ""
                                    color: AppTheme.textMuted
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                }
                            }

                            Label {
                                id: yearLabel

                                anchors.right: parent.right
                                anchors.rightMargin: 14
                                anchors.verticalCenter: parent.verticalCenter

                                text: year > 0 ? String(year) : ""
                                color: AppTheme.textSecondary
                                font.pixelSize: 11
                            }
                        }

                        onAtYEndChanged: {
                            if (atYEnd && root.controller) {
                                root.controller.loadMoreSearchResults()
                            }
                        }

                        Label {
                            anchors.centerIn: parent

                            text: root.controller && root.controller.searching
                                ? qsTr("Поиск...")
                                : qsTr("Альбомы не найдены")

                            color: AppTheme.textSecondary

                            visible: root.controller !== null &&
                                root.controller.searchAlbumsModel.count === 0
                        }
                    }

                    ListView {
                        id: artistsView

                        property var controller: root.controller

                        visible: tabBar.currentIndex === 2
                        anchors.fill: parent

                        model: root.controller !== null ? root.controller.searchArtistsModel : null
                        clip: true
                        spacing: 6

                        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                        delegate: Rectangle {
                            id: artistRow

                            required property int index
                            required property string artistId
                            required property string name
                            required property string coverUri

                            readonly property var view: ListView.view

                            width: view.width -
                                (view.ScrollBar.vertical.visible ? 10 : 0)
                            height: 68
                            radius: 8

                            color: artistMouseArea.containsMouse
                                ? AppTheme.panelActive
                                : AppTheme.panelSecondary

                            MouseArea {
                                id: artistMouseArea

                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                z: 0

                                onClicked: {
                                    // qmllint disable missing-property
                                    const search = (artistRow.view.controller)
                                    // qmllint enable missing-property
                                    if (search) {
                                        search.selectSearchArtist(index)
                                    }
                                }
                            }

                            Rectangle {
                                anchors.left: parent.left
                                anchors.leftMargin: 8
                                anchors.verticalCenter: parent.verticalCenter

                                width: 52
                                height: 52
                                radius: 26
                                color: AppTheme.surface

                                Image {
                                    id: artistCover

                                    anchors.fill: parent

                                    source: coverUri.length > 0 ? "image://yandex/" + coverUri : ""
                                    fillMode: Image.PreserveAspectCrop
                                    asynchronous: true
                                    cache: true
                                }

                                Label {
                                    anchors.centerIn: parent

                                    text: "♪"
                                    color: AppTheme.textSecondary
                                    font.pixelSize: 20

                                    visible: artistCover.status !== Image.Ready
                                }
                            }

                            Label {
                                anchors.left: parent.left
                                anchors.leftMargin: 72
                                anchors.right: parent.right
                                anchors.rightMargin: 14
                                anchors.verticalCenter: parent.verticalCenter

                                text: name.length > 0 ? name : qsTr("Без имени")
                                color: AppTheme.textPrimary
                                font.pixelSize: 14
                                font.bold: true
                                elide: Text.ElideRight
                            }
                        }

                        onAtYEndChanged: {
                            if (atYEnd && root.controller) {
                                root.controller.loadMoreSearchResults()
                            }
                        }

                        Label {
                            anchors.centerIn: parent

                            text: root.controller && root.controller.searching
                                ? qsTr("Поиск...")
                                : qsTr("Исполнители не найдены")

                            color: AppTheme.textSecondary

                            visible: root.controller !== null &&
                                root.controller.searchArtistsModel.count === 0
                        }
                    }

                    ListView {
                        id: playlistsView

                        property var controller: root.controller

                        visible: tabBar.currentIndex === 3
                        anchors.fill: parent

                        model: root.controller !== null ? root.controller.searchPlaylistsModel : null
                        clip: true
                        spacing: 6

                        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                        delegate: Rectangle {
                            id: playlistRow

                            required property int index
                            required property string uid
                            required property int kind
                            required property string title
                            required property string coverUri
                            required property int trackCount

                            readonly property var view: ListView.view

                            width: view.width -
                                (view.ScrollBar.vertical.visible ? 10 : 0)
                            height: 68
                            radius: 8

                            color: playlistMouseArea.containsMouse
                                ? AppTheme.panelActive
                                : AppTheme.panelSecondary

                            MouseArea {
                                id: playlistMouseArea

                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                z: 0

                                onClicked: {
                                    // qmllint disable missing-property
                                    const search = (playlistRow.view.controller)
                                    // qmllint enable missing-property
                                    if (search) {
                                        search.selectSearchPlaylist(index)
                                    }
                                }
                            }

                            Image {
                                id: playlistCover

                                anchors.left: parent.left
                                anchors.leftMargin: 8
                                anchors.verticalCenter: parent.verticalCenter

                                width: 52
                                height: 52

                                source: coverUri.length > 0 ? "image://yandex/" + coverUri : ""
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                cache: true

                                Rectangle {
                                    anchors.fill: parent
                                    radius: 6
                                    color: AppTheme.surface

                                    visible: playlistCover.status !== Image.Ready

                                    Label {
                                        anchors.centerIn: parent
                                        text: "♪"
                                        color: AppTheme.textSecondary
                                        font.pixelSize: 20
                                    }
                                }
                            }

                            Column {
                                anchors.left: playlistCover.right
                                anchors.leftMargin: 12
                                anchors.right: parent.right
                                anchors.rightMargin: 14
                                anchors.verticalCenter: parent.verticalCenter

                                spacing: 2

                                Label {
                                    width: parent.width

                                    text: title.length > 0 ? title : qsTr("Без названия")
                                    color: AppTheme.textPrimary
                                    font.pixelSize: 14
                                    font.bold: true
                                    elide: Text.ElideRight
                                }

                                Label {
                                    width: parent.width

                                    text: trackCount > 0
                                        ? qsTr("%1 треков").arg(trackCount)
                                        : ""
                                    color: AppTheme.textMuted
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                }
                            }
                        }

                        onAtYEndChanged: {
                            if (atYEnd && root.controller) {
                                root.controller.loadMoreSearchResults()
                            }
                        }

                        Label {
                            anchors.centerIn: parent

                            text: root.controller && root.controller.searching
                                ? qsTr("Поиск...")
                                : qsTr("Плейлисты не найдены")

                            color: AppTheme.textSecondary

                            visible: root.controller !== null &&
                                root.controller.searchPlaylistsModel.count === 0
                        }
                    }
                }
            }
        }
    }

    QtObject {
        id: tabBar

        property string currentTab: "Треки"
        property int currentIndex: {
            switch (currentTab) {
                case "Треки": return 0
                case "Альбомы": return 1
                case "Исполнители": return 2
                case "Плейлисты": return 3
                default: return 0
            }
        }
    }
}