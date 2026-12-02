import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Effects
import YaMusic 1.0

Item {
    id: root

    property var controller
    property bool homeMode: false

    readonly property int sectionSpacing: 32
    readonly property int titleSpacing: 14
    readonly property int cardSpacing: 18
    readonly property int maxCardWidth: 260
    readonly property int artworkTextSpacing: 10
    readonly property int titleHeight: 20
    readonly property int trackCountHeight: 16

    implicitHeight: sectionsColumn.implicitHeight

    Column {
        id: sectionsColumn

        width: parent.width
        spacing: root.sectionSpacing

        Repeater {
            model: root.controller !== null && root.controller !== undefined
                ? root.controller.personalPlaylistsModel
                : null

            delegate: Column {
                id: sectionItem

                required property string title
                required property string type
                required property var playlists
                required property var albums
                required property string viewAll

                // На главной остаётся только подборка «Собираем для вас»:
                // новые плейлисты и релизы открываются кнопками-разделами.
                readonly property bool allowedOnHome:
                    !root.homeMode ||
                    sectionItem.type === "personal-playlists" ||
                    sectionItem.type === "likes-and-history" ||
                    (root.controller !== null && root.controller !== undefined &&
                     Number(root.controller.landingTabIndex || 0) > 0)

                readonly property bool isAlbumsSection:
                    sectionItem.type === "new-releases" ||
                    (sectionItem.playlists.length === 0 &&
                     sectionItem.albums.length > 0)

                // На главной — не больше 4 карточек в ряду
                readonly property var visiblePlaylists:
                    root.homeMode
                        ? sectionItem.playlists.slice(0, 4)
                        : sectionItem.playlists

                readonly property bool hasContent:
                    sectionItem.isAlbumsSection
                        ? sectionItem.albums !== null && sectionItem.albums !== undefined &&
                          sectionItem.albums.length > 0
                        : sectionItem.visiblePlaylists !== null &&
                          sectionItem.visiblePlaylists !== undefined &&
                          sectionItem.visiblePlaylists.length > 0

                width: sectionsColumn.width
                spacing: root.titleSpacing

                visible: sectionItem.allowedOnHome && sectionItem.hasContent

                readonly property real cardWidth: {
                    const count = sectionItem.isAlbumsSection
                        ? sectionItem.albums.length
                        : sectionItem.visiblePlaylists.length

                    if (count <= 0) {
                        return 0
                    }

                    // Один-два элемента в блоке не должны растягиваться
                    // на всю ширину страницы.
                    return Math.min(
                        (sectionItem.width -
                            Math.max(0, count - 1) * root.cardSpacing) / count,
                        root.maxCardWidth)
                }

                readonly property real cardHeight:
                    sectionItem.cardWidth + root.artworkTextSpacing +
                    root.titleHeight + root.trackCountHeight + 8

                Row {
                    width: parent.width
                    height: 26
                    spacing: 12

                    Label {
                        width: Math.max(0, parent.width -
                            (viewAllText.visible ? viewAllText.implicitWidth + 12 : 0))
                        height: parent.height

                        text: sectionItem.title

                        color: AppTheme.textPrimary
                        font.pixelSize: 20
                        font.weight: Font.DemiBold

                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                        maximumLineCount: 1
                    }

                    Text {
                        id: viewAllText

                        anchors.verticalCenter: parent.verticalCenter

                        visible: String(sectionItem.viewAll || "").length > 0
                        text: qsTr("Смотреть всё")
                        color: AppTheme.textSecondary
                        font.pixelSize: 13

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor

                            onClicked: {
                                if (root.controller) {
                                    root.controller.openViewAll(sectionItem.viewAll,
                                                                sectionItem.title)
                                }
                            }
                        }
                    }
                }

                // Градиентный акцентный штрих под заголовком секции.
                Rectangle {
                    width: 40
                    height: 3
                    radius: 1.5

                    gradient: Gradient {
                        GradientStop { position: 0.0; color: AppTheme.accent }
                        GradientStop { position: 1.0; color: AppTheme.mauveAccent }
                    }
                }

                Row {
                    width: parent.width
                    height: sectionItem.cardHeight

                    spacing: root.cardSpacing

                    Repeater {
                        model: sectionItem.isAlbumsSection
                            ? sectionItem.albums
                            : sectionItem.visiblePlaylists

                        delegate: Item {
                            id: playlistCard

                            required property var modelData

                            readonly property bool isAlbumCard:
                                sectionItem.isAlbumsSection

                            width: sectionItem.cardWidth
                            height: sectionItem.cardHeight

                            Item {
                                    id: artworkWrap

                                    width: sectionItem.cardWidth
                                    height: sectionItem.cardWidth

                                    anchors.left: parent.left
                                    anchors.top: parent.top

                                    // Мягкая тень под обложкой.
                                    MultiEffect {
                                        anchors.fill: parent
                                        source: artworkBox
                                        shadowEnabled: true
                                        shadowBlur: 0.4
                                        shadowColor: AppTheme.shadowColor
                                        shadowVerticalOffset: 4
                                        shadowOpacity: 0.5
                                        z: -1
                                    }

                                    Rectangle {
                                        id: artworkBox

                                        anchors.fill: parent

                                        radius: 12
                                        color: AppTheme.panelSubtle
                                        clip: true

                                        scale: playlistMouseArea.containsMouse ? 1.015 : 1.0

                                        Behavior on scale {
                                            NumberAnimation { duration: 140; easing.type: Easing.OutCubic }
                                        }

                                        Image {
                                            id: cover

                                            anchors.fill: parent

                                            source: playlistCard.modelData.coverUri &&
                                                String(playlistCard.modelData.coverUri).length > 0
                                                ? "image://yandex/" + String(playlistCard.modelData.coverUri)
                                                : ""

                                            sourceSize: Qt.size(
                                                Math.max(1, artworkBox.width * 2),
                                                Math.max(1, artworkBox.height * 2))

                                            fillMode: Image.PreserveAspectCrop
                                            asynchronous: true
                                            cache: true
                                            smooth: true

                                            visible: status === Image.Ready
                                        }

                                        Label {
                                            anchors.centerIn: parent

                                            text: "♪"
                                            color: AppTheme.textSecondary
                                            font.pixelSize: 32

                                            visible: cover.status !== Image.Ready
                                        }

                                        Rectangle {
                                            anchors.fill: parent
                                            radius: 12

                                            color: playlistMouseArea.containsMouse
                                                ? AppTheme.panelHover
                                                : "transparent"
                                            opacity: playlistMouseArea.containsMouse ? 0.08 : 0

                                            Behavior on opacity {
                                                NumberAnimation { duration: 120 }
                                            }
                                        }
                                    }
                                }

                            Label {
                                id: titleLabel

                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: artworkWrap.bottom
                                anchors.topMargin: root.artworkTextSpacing

                                height: root.titleHeight

                                text: String(playlistCard.modelData.title || "")

                                color: AppTheme.textPrimary
                                font.pixelSize: 14
                                font.weight: Font.Medium

                                verticalAlignment: Text.AlignVCenter
                                elide: Text.ElideRight
                                maximumLineCount: 1
                            }

                            Label {
                                id: trackCountLabel

                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: titleLabel.bottom
                                anchors.topMargin: 2

                                height: root.trackCountHeight

                                text: playlistCard.isAlbumCard
                                    ? (Number(playlistCard.modelData.year || 0) > 0
                                        ? String(playlistCard.modelData.year)
                                        : "")
                                    : (Number(playlistCard.modelData.trackCount || 0) > 0
                                        ? qsTr("%1 треков").arg(
                                            Number(playlistCard.modelData.trackCount))
                                        : "")

                                color: AppTheme.textMuted
                                font.pixelSize: 11

                                verticalAlignment: Text.AlignVCenter
                                elide: Text.ElideRight
                                maximumLineCount: 1

                                visible: text.length > 0
                            }

                            MouseArea {
                                id: playlistMouseArea

                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                acceptedButtons: Qt.LeftButton | Qt.RightButton

                                onClicked: (mouse) => {
                                    if (mouse.button === Qt.RightButton) {
                                        playlistCard.cardMenu.open()
                                        return
                                    }

                                    if (root.controller === null || root.controller === undefined) {
                                        return
                                    }

                                    if (playlistCard.isAlbumCard) {
                                        const albumId = String(playlistCard.modelData.albumId || "")

                                        if (albumId.length === 0) {
                                            return
                                        }

                                        root.controller.loadAlbum(albumId)
                                    } else {
                                        const specialId = String(playlistCard.modelData.id || "")

                                        if (specialId === "likes") {
                                            root.controller.openLikesPage()
                                            return
                                        }
                                        if (specialId === "history") {
                                            root.controller.openHistoryPage()
                                            return
                                        }

                                        const uid = String(playlistCard.modelData.uid || "")
                                        const kind = Number(playlistCard.modelData.kind || 0)

                                        if (uid.length === 0 || kind <= 0) {
                                            return
                                        }

                                        root.controller.selectPersonalPlaylist(uid, kind)
                                    }
                                }

                                onPressAndHold: {
                                    playlistCard.cardMenu.open()
                                }
                            }

                            Menu {
                                id: cardMenu

                                width: 220

                                MenuItem {
                                    text: qsTr("Слушать")

                                    onClicked: {
                                        const kind = Number(playlistCard.modelData.kind || 0)
                                        const uid = String(playlistCard.modelData.uid || "")

                                        if (kind > 0 && uid.length > 0 && root.controller) {
                                            root.controller.selectPersonalPlaylist(uid, kind)
                                        }
                                    }
                                }

                                MenuItem {
                                    text: qsTr("Открыть")

                                    onClicked: {
                                        const kind = Number(playlistCard.modelData.kind || 0)
                                        const uid = String(playlistCard.modelData.uid || "")

                                        if (kind > 0 && uid.length > 0 && root.controller) {
                                            root.controller.selectPersonalPlaylist(uid, kind)
                                        }
                                    }
                                }

                                MenuItem {
                                    text: qsTr("Переименовать")

                                    onClicked: {
                                        playlistCard.renameDialog.newName = String(playlistCard.modelData.title || "")
                                        playlistCard.renameDialog.open()
                                    }
                                }

                                MenuItem {
                                    text: qsTr("Удалить")

                                    onClicked: {
                                        playlistCard.deleteDialog.open()
                                    }
                                }
                            }

                            Dialog {
                                id: renameDialog

                                property string newName: ""

                                title: qsTr("Новое название")
                                standardButtons: Dialog.Ok | Dialog.Cancel
                                width: 320

                                contentItem: Column {
                                    spacing: 12

                                    TextField {
                                        width: 280

                                        text: renameDialog.newName
                                        selectByMouse: true

                                        onAccepted: renameDialog.accept()
                                        Component.onCompleted: forceActiveFocus()
                                    }
                                }

                                onAccepted: {
                                    const uid = String(playlistCard.modelData.uid || "")
                                    const kind = Number(playlistCard.modelData.kind || 0)

                                    if (root.controller && uid.length > 0 && kind > 0) {
                                        root.controller.renamePlaylist(uid, kind, renameDialog.newName.trim())
                                    }
                                }
                            }

                            Dialog {
                                id: deleteDialog

                                title: qsTr("Удалить плейлист?")
                                standardButtons: Dialog.Yes | Dialog.No
                                width: 320

                                onAccepted: {
                                    const uid = String(playlistCard.modelData.uid || "")
                                    const kind = Number(playlistCard.modelData.kind || 0)

                                    if (root.controller && uid.length > 0 && kind > 0) {
                                        root.controller.deletePlaylist(uid, kind)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}