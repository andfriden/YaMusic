import QtQuick
import QtQuick.Controls.Basic
import YaMusic 1.0

pragma ComponentBehavior: Bound

Item {
    id: root

    property var controller
    property int rowIndex: -1
    property string trackId: ""
    property string title: ""
    property string artist: ""
    property string artistId: ""
    // Все исполнители трека: [{"id", "name"}]. Если модель не отдала
    // подробный список, ссылки строятся из одного artist/artistId.
    property var artists: []
    property string album: ""
    property string albumId: ""
    property string coverUri: ""
    property int durationMs: 0
    // Вариант трека из API ("Live", "Remix", "Acoustic"): добавляется
    // к названию в скобках, если это не обычная версия.
    property string version: ""

    // Подсветка текущего трека: по trackId (обычно) или по паре
    // title+artist (моя волна — в ролях модели нет trackId)
    property string currentMatch: "id"

    readonly property bool highlighted: root.currentMatch === "titleArtist"
        ? root.hasController
            && String(root.controller.currentTrackTitle || "") === root.title
            && String(root.controller.currentTrackArtist || "") === root.artist
        : root.hasController
            && root.trackId.length > 0
            && String(root.controller.currentTrackId || "") === root.trackId

    // Название с вариантом: "Nothing Else Matters (Live)". Обычные версии
    // (пустая строка, "original", "original version") не добавляются.
    readonly property string displayTitle: {
        const base = root.title.length > 0 ? root.title : qsTr("Без названия")
        const variant = root.version.trim().toLowerCase()

        if (root.version.trim().length === 0
                || variant === "original"
                || variant === "original version") {
            return base
        }

        return base + " (" + root.version.trim() + ")"
    }

    property bool liked: false
    property bool showLike: false
    property bool showDislike: false
    property bool showAdd: false
    property bool showRemove: false
    property bool showAlbum: true

    // Название трека ведёт в его альбом. На странице самого альбома
    // ссылка выключена: там она открывала бы ту же страницу заново.
    property bool titleLinkToAlbum: true

    property bool alwaysBorder: false
    property int scrollbarOffset: 0

    // Бейджи контента: показаны по artistId/trackId через контроллер,
    // счётчики ревизий пересчитывают привязку после загрузки списков.
    property color aiBadgeColor: AppTheme.warning
    property color uncensoredBadgeColor: AppTheme.info

    readonly property bool showAiBadge: {
        if (!root.hasController || root.trackId.length === 0) {
            return false
        }

        // ИИ-трек, если хотя бы один его исполнитель есть в базе Slopless.
        root.controller.aiRevision

        if (root.artists && root.artists.length > 0) {
            for (let i = 0; i < root.artists.length; ++i) {
                const id = String(root.artists[i].id || "")
                if (id.length > 0 && root.controller.isAiArtist(id)) {
                    return true
                }
            }
            return false
        }

        const id = String(root.artistId || "")
        return id.length > 0 && root.controller.isAiArtist(id)
    }

    readonly property bool showUncensoredBadge: {
        if (!root.hasController || root.trackId.length === 0) {
            return false
        }
        root.controller.censorRevision
        return root.controller.isTrackUncensored(root.trackId)
    }

    // Геометрия (в оригиналах отличалась от места к месту)
    property int rowHeight: 68
    property int coverSize: 52
    property int cornerRadius: 8

    readonly property bool hasController:
        root.controller !== null && root.controller !== undefined

    // Артисты для ссылок: подробный список из модели, иначе один
    // исполнитель из artist/artistId, иначе подпись-заглушка.
    readonly property var linkArtists: {
        if (root.artists && root.artists.length > 0) {
            return root.artists
        }
        if (root.artist.length > 0) {
            return [{
                id: root.artistId,
                name: root.artist
            }]
        }
        return [{
            id: "",
            name: qsTr("Неизвестный исполнитель")
        }]
    }

    // Дизлайк не лежит в моделях (у него нет отдельного раздела), поэтому
    // спрашиваем состояние у контроллера и пересчитываем привязку по
    // счётчику изменений — иначе строка не узнала бы о смене дизлайка.
    readonly property bool disliked: {
        if (!root.hasController || root.trackId.length === 0) {
            return false
        }

        root.controller.dislikesRevision
        return root.controller.isTrackDisliked(root.trackId)
    }

    width: parent ? Math.max(0, parent.width - root.scrollbarOffset) : 0
    height: root.rowHeight

    signal activated()
    signal addRequested(string trackId, string albumId)
    signal removeRequested(int index)

    TrackContextMenu {
        id: contextMenu

        controller: root.controller
        trackId: root.trackId
        trackTitle: root.title
        artist: root.artist
        artistId: root.artistId
        album: root.album
        albumId: root.albumId
        coverUri: root.coverUri
        durationMs: root.durationMs
        liked: root.liked
        disliked: root.disliked
        showAdd: root.showAdd

        onAddToPlaylistRequested: root.addRequested(root.trackId, root.albumId)
    }

    Rectangle {
        anchors.fill: parent
        radius: root.cornerRadius

        color: root.highlighted
            ? AppTheme.panelActive
            : rowMouseArea.containsMouse
                ? AppTheme.panelHover
                : AppTheme.panelSecondary

        border.width: root.highlighted || root.alwaysBorder ? 1 : 0
        border.color: root.highlighted ? AppTheme.accent : AppTheme.borderSubtle

        // Акцентная боковая полоска слева — маркер текущего трека.
        Rectangle {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter

            width: 3
            height: root.highlighted ? parent.height - 16 : 0
            radius: 1.5

            color: AppTheme.accent
            opacity: root.highlighted ? 1 : 0

            Behavior on height {
                NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
            }
            Behavior on opacity {
                NumberAnimation { duration: 200 }
            }
        }

        Rectangle {
            id: coverContainer

            width: root.coverSize
            height: root.coverSize

            anchors.left: parent.left
            anchors.leftMargin: 8
            anchors.verticalCenter: parent.verticalCenter

            radius: 6
            color: AppTheme.artworkPlaceholder
            clip: true

            Image {
                id: cover

                anchors.fill: parent

                source: root.coverUri.length > 0
                    ? "image://yandex/" + root.coverUri
                    : ""

                sourceSize: Qt.size(root.coverSize * 2, root.coverSize * 2)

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
                font.pixelSize: root.coverSize * 0.38

                visible: cover.status !== Image.Ready
            }
        }

        Column {
            id: trackInfo

            // Выше фоновой MouseArea строки: иначе клики по названию,
            // исполнителю и альбому перехватывает запуск трека.
            z: 1

            anchors.left: coverContainer.right
            anchors.leftMargin: 12
            anchors.right: badgesRow.visible ? badgesRow.left : durationLabel.left
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter

            spacing: 2

            Item {
                id: titleArea

                width: Math.min(titleLabel.implicitWidth, trackInfo.width)
                height: titleLabel.height

                Label {
                    id: titleLabel

                    width: parent.width

                    text: root.displayTitle

                    color: titleMouseArea.containsMouse && titleMouseArea.enabled
                        ? AppTheme.accent
                        : AppTheme.textPrimary
                    font.pixelSize: 14
                    font.bold: true

                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }

                MouseArea {
                    id: titleMouseArea

                    anchors.fill: parent

                    hoverEnabled: true
                    enabled: root.titleLinkToAlbum &&
                        root.albumId.length > 0 && root.hasController
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    z: 10

                    onClicked: {
                        if (root.hasController && root.albumId.length > 0) {
                            root.controller.loadAlbum(root.albumId)
                        }
                    }
                }
            }

            Item {
                id: artistArea

                width: Math.min(artistLinks.implicitWidth, trackInfo.width)
                height: artistLinks.implicitHeight

                ArtistLinks {
                    id: artistLinks

                    width: parent.width
                    clip: true

                    artists: root.linkArtists
                    controller: root.controller
                    pixelSize: 12
                    baseColor: AppTheme.textSecondary
                }
            }

            Item {
                id: albumArea

                width: trackInfo.width
                height: Math.max(albumLink.height, 14)

                visible: root.showAlbum && root.album.length > 0

                // Ссылка на альбом — тот же EntityLink, что и у имён артистов:
                // одинаковое поведение клика и подсветки во всех списках.
                EntityLink {
                    id: albumLink

                    width: Math.min(implicitWidth, albumArea.width)
                    clip: true

                    text: root.album
                    entityId: root.albumId
                    entityType: "album"
                    controller: root.controller
                    baseColor: AppTheme.textMuted
                    font.pixelSize: 10
                }
            }
        }

        // Бейджи контента стоят в правой группе — вместе с длительностью и
        // кнопками, по вертикальному центру карточки.
        Row {
            id: badgesRow

            anchors.right: durationLabel.left
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter

            visible: root.showAiBadge || root.showUncensoredBadge
            spacing: 4

            Badge {
                visible: root.showAiBadge
                text: qsTr("AI")
                badgeColor: root.aiBadgeColor
            }

            Badge {
                visible: root.showUncensoredBadge
                text: qsTr("Без цензуры")
                badgeColor: root.uncensoredBadgeColor
            }
        }

        Label {
            id: durationLabel

            width: 44

            anchors.right: rightButtons.left
            anchors.rightMargin: 6
            anchors.verticalCenter: parent.verticalCenter

            text: AppTheme.formatDuration(root.durationMs)

            color: AppTheme.textSecondary
            font.pixelSize: 11
            horizontalAlignment: Text.AlignRight
        }

        Row {
            id: rightButtons

            // Выше фоновой MouseArea строки, иначе кнопки «×», «+»,
            // лайк и дизлайк не получают клики.
            z: 1

            anchors.right: parent.right
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter

            spacing: 2

            Item {
                width: 30
                height: 30

                visible: root.showRemove

                Label {
                    anchors.centerIn: parent

                    text: "×"
                    color: removeMouse.containsMouse ? AppTheme.accent : AppTheme.textMuted
                    font.pixelSize: 18
                    font.bold: true
                }

                MouseArea {
                    id: removeMouse

                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor

                    onClicked: root.removeRequested(root.rowIndex)
                }
            }

            Item {
                width: 30
                height: 30

                visible: root.showAdd

                Label {
                    anchors.centerIn: parent

                    text: "+"
                    color: addMouse.containsMouse ? AppTheme.accent : AppTheme.textMuted
                    font.pixelSize: 18
                    font.bold: true
                }

                MouseArea {
                    id: addMouse

                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor

                    onClicked: root.addRequested(root.trackId, root.albumId)
                }
            }

            Item {
                width: 34
                height: 34

                visible: root.showLike

                Label {
                    anchors.centerIn: parent

                    text: root.liked ? "♥" : "♡"
                    color: root.liked ? AppTheme.accent : AppTheme.textSecondary
                    font.pixelSize: 21
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor

                    onClicked: {
                        if (root.hasController && root.trackId.length > 0) {
                            root.controller.toggleLike(root.trackId, root.liked)
                        }
                    }
                }
            }

            Item {
                width: 34
                height: 34

                visible: root.showDislike

                Label {
                    anchors.centerIn: parent

                    text: "♡"
                    color: root.disliked
                        ? AppTheme.accent
                        : dislikeMouse.containsMouse ? AppTheme.textPrimary : AppTheme.textSecondary
                    font.pixelSize: 21

                    Behavior on color {
                        ColorAnimation { duration: 120 }
                    }
                }

                // Перечёркнутое сердце — признак дизлайка.
                Rectangle {
                    anchors.centerIn: parent

                    width: 17
                    height: 1.5
                    radius: 0.75

                    color: root.disliked ? AppTheme.accent : AppTheme.textMuted
                    rotation: -45

                    opacity: root.disliked ? 1 : (dislikeMouse.containsMouse ? 0.6 : 0.35)

                    Behavior on opacity {
                        NumberAnimation { duration: 120 }
                    }
                }

                MouseArea {
                    id: dislikeMouse

                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor

                    onClicked: {
                        if (root.hasController && root.trackId.length > 0) {
                            root.controller.toggleDislike(root.trackId, root.disliked)
                        }
                    }
                }
            }
        }

        MouseArea {
            id: rowMouseArea

            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            z: 0

            onClicked: function(mouse) {
                if (mouse.button === Qt.LeftButton) {
                    root.activated()
                }
            }

            onPressed: function(mouse) {
                if (mouse.button === Qt.RightButton && root.hasController) {
                    contextMenu.popup()
                }
            }
        }
    }
}