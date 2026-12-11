import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import YaMusic 1.0

pragma ComponentBehavior: Bound

Item {
    id: root

    property var controller: null

    readonly property var library: root.controller ? root.controller.podcastsController : null
    readonly property var shelf: root.library ? root.library.shelf : []
    readonly property var episodes: root.library ? root.library.episodes : []
    readonly property var searchResults: root.library ? root.library.searchResults : []

    property int selectedTab: 0

    readonly property bool loading: root.library
        ? (root.selectedTab === 0 ? root.library.loadingShelf
           : root.selectedTab === 1 ? root.library.loadingEpisodes
           : root.library.searching)
        : false

    readonly property string errorText: root.library
        ? (root.selectedTab === 0 ? root.library.shelfError
           : root.selectedTab === 1 ? root.library.episodesError
           : root.library.searchError)
        : ""

    readonly property int itemCount: root.selectedTab === 0 ? root.shelf.length
        : root.selectedTab === 1 ? root.episodes.length
        : root.searchResults.length

    readonly property int columns:
        Math.max(1, Math.floor((content.width + 16) / 180))

    width: parent ? parent.width : 0
    implicitWidth: width
    implicitHeight: content.implicitHeight + 40
    height: implicitHeight

    Component.onCompleted: {
        if (root.library) {
            root.library.refresh()
        }
    }

    component PageButton: Button {
        id: control

        implicitHeight: 40
        implicitWidth: label.implicitWidth + 28
        padding: 12

        contentItem: Label {
            id: label

            text: control.text
            color: control.enabled ? AppTheme.textPrimary : AppTheme.textMuted
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }

        background: Rectangle {
            radius: 8
            color: control.checked ? AppTheme.panelActive
                : control.hovered ? AppTheme.panelHover : AppTheme.panel
            border.width: 1
            border.color: control.activeFocus ? AppTheme.accent : AppTheme.borderSubtle
        }
    }

    Rectangle {
        anchors.fill: parent
        color: AppTheme.backgroundPrimary
    }

    Column {
        id: content

        x: 20
        y: 20
        width: Math.max(0, root.width - 40)
        spacing: 20

        RowLayout {
            width: parent.width

            Label {
                Layout.fillWidth: true

                text: qsTr("Подкасты")
                color: AppTheme.textPrimary
                font.pixelSize: 28
                font.bold: true
                elide: Text.ElideRight
            }

            PageButton {
                objectName: "refreshPodcasts"
                text: qsTr("Обновить")
                enabled: root.library && (root.selectedTab === 2
                    ? !root.library.searching && searchField.text.trim().length > 0
                    : !root.library.loadingShelf && !root.library.loadingEpisodes)
                onClicked: {
                    if (root.selectedTab === 2) root.library.search(searchField.text)
                    else root.library.refresh()
                }
            }
        }

        RowLayout {
            width: parent.width
            spacing: 12

            PageButton {
                objectName: "shelfTab"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredWidth: 1
                text: qsTr("Моя полка (%1)").arg(root.shelf.length)
                checked: root.selectedTab === 0
                onClicked: root.selectedTab = 0
            }

            PageButton {
                objectName: "episodesTab"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredWidth: 1
                text: qsTr("Новые выпуски (%1)").arg(root.episodes.length)
                checked: root.selectedTab === 1
                onClicked: root.selectedTab = 1
            }

            PageButton {
                objectName: "searchTab"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredWidth: 1
                text: qsTr("Поиск")
                checked: root.selectedTab === 2
                onClicked: {
                    root.selectedTab = 2
                    searchField.forceActiveFocus()
                }
            }
        }

        RowLayout {
            width: parent.width
            visible: root.selectedTab === 2
            spacing: 8

            TextField {
                id: searchField

                objectName: "podcastSearchField"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredHeight: 40
                text: root.library ? root.library.searchQuery : ""
                placeholderText: qsTr("Название подкаста")
                Accessible.name: qsTr("Поиск подкастов")
                color: AppTheme.textPrimary
                placeholderTextColor: AppTheme.textMuted
                selectByMouse: true
                leftPadding: 12
                rightPadding: 12

                background: Rectangle {
                    radius: 8
                    color: AppTheme.panel
                    border.width: 1
                    border.color: searchField.activeFocus
                        ? AppTheme.accent
                        : AppTheme.borderSubtle
                }

                onAccepted: {
                    if (root.library) root.library.search(text)
                }

                Keys.onEscapePressed: {
                    clear()
                    if (root.library) root.library.search("")
                }
            }

            PageButton {
                objectName: "submitPodcastSearch"
                text: qsTr("Найти")
                enabled: root.library && searchField.text.trim().length > 0
                onClicked: root.library.search(searchField.text)
            }

            PageButton {
                objectName: "clearPodcastSearch"
                text: qsTr("Сбросить")
                enabled: root.library
                    && (searchField.text.length > 0 || root.library.searchQuery.length > 0)
                onClicked: {
                    searchField.clear()
                    root.library.search("")
                    searchField.forceActiveFocus()
                }
            }
        }

        Label {
            width: parent.width
            visible: root.selectedTab === 2 && root.library
                && root.library.searchQuery.length > 0
            text: root.library
                ? qsTr("Результаты для «%1»: %2")
                    .arg(root.library.searchQuery)
                    .arg(root.searchResults.length)
                : ""
            color: AppTheme.textSecondary
            wrapMode: Text.Wrap
        }

        Label {
            width: parent.width
            visible: root.loading
            text: qsTr("Загрузка…")
            color: AppTheme.textSecondary
        }

        Label {
            objectName: "podcastsError"
            width: parent.width
            visible: root.errorText.length > 0
            text: root.errorText
            wrapMode: Text.Wrap
            color: AppTheme.warning
        }

        Label {
            objectName: "podcastsEmpty"
            width: parent.width
            visible: !root.loading && root.errorText.length === 0 && root.itemCount === 0
            text: root.selectedTab === 0
                ? qsTr("На вашей полке пока ничего нет. Сохранённые подкасты и выпуски появятся здесь.")
                : root.selectedTab === 1
                    ? qsTr("Новых выпусков пока нет.")
                    : !root.library || root.library.searchQuery.length === 0
                        ? qsTr("Введите название и нажмите Enter или «Найти». Поиск по всему каталогу подкастов.")
                        : root.library.hasMoreSearch
                            ? qsTr("На этой странице подкастов нет. Нажмите «Показать ещё».")
                            : qsTr("Подкасты не найдены. Попробуйте другой запрос.")
            wrapMode: Text.Wrap
            color: AppTheme.textSecondary
        }

        Grid {
            width: parent.width
            visible: root.selectedTab !== 1
            columns: root.columns
            spacing: 16

            Repeater {
                model: root.selectedTab === 0
                    ? root.shelf
                    : root.selectedTab === 2
                        ? root.searchResults
                        : []

                delegate: AbstractButton {
                    id: card

                    required property var modelData
                    required property int index

                    objectName: (root.selectedTab === 2 ? "searchCard" : "shelfCard") + index
                    width: Math.floor((content.width - (root.columns - 1) * 16)
                        / root.columns)
                    height: width + 76
                    padding: 8

                    Accessible.name: String(modelData.title || "")
                    ToolTip.visible: hovered
                    ToolTip.delay: 700
                    ToolTip.text: String(modelData.title || "")

                    onClicked: {
                        if (root.selectedTab === 2) root.library.openSearchResult(index)
                        else root.library.openShelfItem(index)
                    }

                    background: Rectangle {
                        radius: 10
                        color: card.hovered ? AppTheme.panelHover : AppTheme.panel
                        border.width: card.activeFocus ? 2 : 0
                        border.color: AppTheme.accent
                    }

                    contentItem: Column {
                        spacing: 8

                        Rectangle {
                            width: parent.width
                            height: width
                            color: AppTheme.artworkPlaceholder
                            radius: 8
                            clip: true

                            Image {
                                id: cover

                                anchors.fill: parent

                                source: card.modelData.coverUri
                                    ? "image://yandex/" + card.modelData.coverUri
                                    : ""
                                sourceSize: Qt.size(320, 320)
                                asynchronous: true
                                fillMode: Image.PreserveAspectCrop
                            }

                            Label {
                                anchors.centerIn: parent
                                visible: cover.status !== Image.Ready
                                text: "♪"
                                color: AppTheme.textMuted
                                font.pixelSize: 32
                            }
                        }

                        Label {
                            width: parent.width

                            text: String(card.modelData.title || "")
                            color: AppTheme.textPrimary
                            font.bold: true
                            elide: Text.ElideRight
                            maximumLineCount: 1
                        }

                        Label {
                            width: parent.width

                            text: card.modelData.kind === "track" ? qsTr("Сохранённый выпуск")
                                : card.modelData.kind === "playlist" ? qsTr("Плейлист")
                                : card.modelData.contentType === "audiobook" ? qsTr("Аудиокнига")
                                : qsTr("Подкаст")
                            color: AppTheme.textSecondary
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }

        PageButton {
            objectName: "morePodcastSearch"
            visible: root.selectedTab === 2 && root.library && root.library.hasMoreSearch
            enabled: root.library && !root.library.searching
            anchors.horizontalCenter: parent.horizontalCenter
            text: root.loading ? qsTr("Загрузка…") : qsTr("Показать ещё")
            onClicked: root.library.loadMoreSearch()
        }

        Column {
            width: parent.width
            spacing: 4
            visible: root.selectedTab === 1

            Repeater {
                model: root.episodes

                delegate: TrackRow {
                    required property var modelData
                    required property int index

                    objectName: "podcastEpisode" + index
                    width: content.width
                    controller: root.controller
                    rowIndex: index
                    trackId: modelData.id
                    title: modelData.title
                    artist: modelData.albumTitle || qsTr("Подкаст")
                    albumId: modelData.albumId
                    coverUri: modelData.coverUri
                    durationMs: modelData.durationMs
                    showAlbum: false
                    titleLinkToAlbum: false
                    opacity: modelData.available ? 1 : 0.45
                    onActivated: root.library.playEpisode(index)
                }
            }
        }
    }
}
