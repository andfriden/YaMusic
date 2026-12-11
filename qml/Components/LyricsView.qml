import QtQuick
import QtQuick.Controls.Basic
import YaMusic 1.0

pragma ComponentBehavior: Bound

Item {
    id: root

    property var controller

    signal closed()

    anchors.fill: parent

    readonly property bool hasController:
        root.controller !== null && root.controller !== undefined

    readonly property var lyricsController:
        root.hasController ? root.controller.lyricsController : null

    readonly property bool hasLyrics:
        root.lyricsController !== null && root.lyricsController !== undefined &&
        root.lyricsController.lyricsAvailable

    readonly property bool hasTrack:
        root.hasController &&
        String(root.controller.currentTrackTitle || "").length > 0

    readonly property string coverUri:
        root.hasTrack ? String(root.controller.currentTrackCoverUri || "") : ""

    readonly property string subtitle: {
        if (!root.hasTrack) {
            return ""
        }

        const artist = String(root.controller.currentTrackArtist || "")
        const album = String(root.controller.currentTrackAlbumTitle || "")

        if (artist.length > 0 && album.length > 0) {
            return artist + " • " + album
        }
        return artist.length > 0 ? artist : album
    }

    readonly property bool hasPlayerAccent:
        root.hasTrack &&
        root.hasController &&
        root.controller.accentController.playerAccent !== undefined &&
        root.controller.accentController.playerAccent !== null &&
        root.controller.accentController.playerAccent.valid

    readonly property color playerAccent:
        root.hasPlayerAccent
            ? root.controller.accentController.playerAccent
            : AppTheme.accent

    readonly property bool currentTrackLiked:
        root.hasController && root.controller.currentTrackLiked

    // Пересчитываем бейджи по ревизиям: базы AI и цензуры догружаются
    // после открытия экрана.
    readonly property bool currentTrackAi: {
        if (!root.hasController) {
            return false
        }

        root.controller.currentTrackId
        root.controller.aiRevision

        return root.controller.currentTrackIsAi()
    }

    readonly property bool currentTrackUncensored: {
        if (!root.hasController) {
            return false
        }

        const id = String(root.controller.currentTrackId || "")
        if (id.length === 0) {
            return false
        }

        root.controller.censorRevision
        return root.controller.isTrackUncensored(id)
    }

    readonly property bool hasTimedLines:
        root.hasLyrics && root.lyricsController.lyricsLineCount > 0

    readonly property int currentLine:
        root.hasTimedLines ? root.lyricsController.currentLyricLine : -1

    readonly property string plainText:
        root.hasLyrics ? String(root.lyricsController.lyricsText || "") : ""

    property bool followPlayback: true
    property bool retrying: false

    readonly property bool showEmpty:
        root.hasTrack && !root.hasLyrics && !root.retrying && !emptyDelay.running

    readonly property bool showLoading:
        root.hasTrack && !root.hasLyrics && (root.retrying || emptyDelay.running)

    Shortcut {
        sequences: ["Escape"]
        enabled: root.visible
        onActivated: root.closed()
    }

    Timer {
        id: emptyDelay

        interval: 600
        running: root.visible && root.hasTrack && !root.hasLyrics
    }

    Timer {
        id: retryDelay

        interval: 1500
        onTriggered: root.retrying = false
    }

    Rectangle {
        anchors.fill: parent
        color: AppTheme.backgroundSecondary
    }

    // Обложка текущего трека как мягкий фон.
    Image {
        id: backdrop

        anchors.fill: parent

        source: root.coverUri.length > 0 ? "image://yandex/" + root.coverUri : ""
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        cache: true

        opacity: status === Image.Ready ? 0.24 : 0

        Behavior on opacity {
            NumberAnimation { duration: 320 }
        }
    }

    Rectangle {
        anchors.fill: parent
        color: Qt.rgba(AppTheme.background.r, AppTheme.background.g,
                       AppTheme.background.b, 0.82)
    }

    Item {
        id: header

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: 26
        anchors.rightMargin: 26
        anchors.topMargin: 18

        height: 78

        Rectangle {
            id: coverFrame

            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter

            width: 54
            height: 54

            radius: 10
            clip: true
            color: AppTheme.artworkPlaceholder

            Image {
                id: coverImage

                anchors.fill: parent

                source: root.coverUri.length > 0 ? "image://yandex/" + root.coverUri : ""
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                cache: true
            }

            Icon {
                anchors.centerIn: parent

                visible: coverImage.status !== Image.Ready

                glyph: "note"
                color: AppTheme.textMuted
                size: 20
                strokeWidth: 1.7
            }
        }

        Column {
            id: trackInfo

            anchors.left: coverFrame.right
            anchors.right: likeButton.left
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: 14
            anchors.rightMargin: 12

            spacing: 3

            Text {
                width: parent.width

                text: root.hasTrack
                    ? String(root.controller.currentTrackTitle || "")
                    : qsTr("Текст песни")

                color: AppTheme.textPrimary
                font.pixelSize: 21
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }

            Text {
                width: parent.width

                text: root.subtitle
                color: AppTheme.textSecondary
                font.pixelSize: 13
                elide: Text.ElideRight
                visible: text.length > 0
            }

            Row {
                visible: root.currentTrackAi || root.currentTrackUncensored
                spacing: 6

                Badge {
                    visible: root.currentTrackAi
                    text: qsTr("AI")
                    badgeColor: AppTheme.warning
                }

                Badge {
                    visible: root.currentTrackUncensored
                    text: qsTr("Без цензуры")
                    badgeColor: AppTheme.info
                }
            }
        }

        Item {
            id: likeButton

            anchors.right: closeButton.left
            anchors.rightMargin: 4
            anchors.verticalCenter: parent.verticalCenter

            width: 38
            height: 38

            visible: root.hasTrack

            Rectangle {
                anchors.fill: parent
                radius: width / 2

                color: likeMouseArea.containsMouse
                    ? Qt.rgba(AppTheme.textPrimary.r, AppTheme.textPrimary.g,
                              AppTheme.textPrimary.b, 0.10)
                    : "transparent"
            }

            Icon {
                anchors.centerIn: parent

                glyph: root.currentTrackLiked ? "heartFilled" : "heart"
                color: root.currentTrackLiked ? root.playerAccent : AppTheme.textSecondary
                size: 18
                strokeWidth: 1.7
            }

            MouseArea {
                id: likeMouseArea

                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor

                onClicked: {
                    if (!root.hasController) {
                        return
                    }

                    root.controller.toggleLike(String(root.controller.currentTrackId || ""),
                                               root.currentTrackLiked)
                }
            }

            PlayerTip {
                text: root.currentTrackLiked ? qsTr("Убрать из «Мне нравится»")
                                             : qsTr("Мне нравится")
                target: likeMouseArea
            }
        }

        Item {
            id: closeButton

            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter

            width: 38
            height: 38

            Rectangle {
                anchors.fill: parent
                radius: width / 2

                color: closeMouseArea.containsMouse
                    ? Qt.rgba(AppTheme.textPrimary.r, AppTheme.textPrimary.g,
                              AppTheme.textPrimary.b, 0.10)
                    : "transparent"
            }

            Icon {
                anchors.centerIn: parent

                glyph: "close"
                color: AppTheme.textSecondary
                size: 17
                strokeWidth: 1.8
            }

            MouseArea {
                id: closeMouseArea

                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor

                onClicked: root.closed()
            }

            PlayerTip {
                text: qsTr("Закрыть")
                target: closeMouseArea
                alignRight: true
            }
        }
    }

    Item {
        id: contentArea

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: header.bottom
        anchors.bottom: footer.top

        ListView {
            id: linesView

            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.topMargin: 16
            anchors.bottomMargin: 16

            width: Math.max(280, Math.min(root.width - 120, 720))

            clip: true
            spacing: 14

            visible: root.hasTimedLines

            model: root.hasTimedLines
                ? root.lyricsController.lyricsLineCount
                : 0

            currentIndex: root.currentLine >= 0 ? root.currentLine : 0
            highlightRangeMode: root.followPlayback
                ? ListView.StrictlyEnforceRange
                : ListView.NoHighlightRange
            preferredHighlightBegin: height * 0.35
            preferredHighlightEnd: height * 0.58
            highlightMoveDuration: 260

            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            delegate: Text {
                required property int index

                width: linesView.width

                text: root.lyricsController.lyricLineText(index)

                color: index === root.currentLine ? root.playerAccent : AppTheme.textPrimary
                opacity: index === root.currentLine
                    ? 1
                    : (Math.abs(index - root.currentLine) <= 2 ? 0.72 : 0.46)

                font.pixelSize: index === root.currentLine ? 23 : 17
                font.weight: index === root.currentLine ? Font.DemiBold : Font.Normal

                lineHeight: 1.5
                wrapMode: Text.WordWrap

                Behavior on color {
                    ColorAnimation { duration: 180 }
                }

                Behavior on opacity {
                    NumberAnimation { duration: 220 }
                }
            }

            onMovementStarted: {
                root.followPlayback = false
                followTimer.stop()
            }

            onMovementEnded: followTimer.restart()

            Connections {
                target: root.lyricsController

                function onLyricsChanged() {
                    if (root.hasTimedLines) {
                        linesView.positionViewAtIndex(Math.max(root.currentLine, 0), ListView.Center)
                    }

                    root.followPlayback = true
                }
            }
        }

        Timer {
            id: followTimer

            interval: 4000

            onTriggered: {
                root.followPlayback = true

                if (root.hasTimedLines && root.currentLine >= 0) {
                    linesView.positionViewAtIndex(root.currentLine, ListView.Center)
                }
            }
        }

        Item {
            id: plainContainer

            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.topMargin: 16
            anchors.bottomMargin: 16

            width: Math.max(280, Math.min(root.width - 120, 720))

            visible: root.hasLyrics && !root.hasTimedLines

            Rectangle {
                id: syncChip

                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: parent.top

                width: syncLabel.implicitWidth + 18
                height: 24

                radius: height / 2
                color: Qt.rgba(root.playerAccent.r, root.playerAccent.g,
                               root.playerAccent.b, 0.14)

                Text {
                    id: syncLabel

                    anchors.centerIn: parent

                    text: qsTr("Без синхронизации")
                    color: root.playerAccent
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                }
            }

            Flickable {
                id: plainFlickable

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: syncChip.bottom
                anchors.bottom: parent.bottom
                anchors.topMargin: 14

                contentWidth: width
                contentHeight: plainLabel.implicitHeight + 24

                clip: true

                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                Text {
                    id: plainLabel

                    x: 0
                    y: 0

                    width: plainFlickable.width

                    text: root.plainText

                    color: AppTheme.textPrimary
                    font.pixelSize: 17
                    lineHeight: 1.8
                    wrapMode: Text.WordWrap
                }
            }
        }

        Column {
            anchors.centerIn: parent

            visible: root.showEmpty
            spacing: 10

            width: Math.min(root.width - 120, 420)

            Icon {
                anchors.horizontalCenter: parent.horizontalCenter

                glyph: "lyrics"
                color: AppTheme.textMuted
                size: 40
                strokeWidth: 1.5
            }

            Text {
                width: parent.width

                text: qsTr("Текст не найден")
                color: AppTheme.textPrimary
                font.pixelSize: 19
                font.weight: Font.DemiBold
                horizontalAlignment: Text.AlignHCenter
            }

            Text {
                width: parent.width

                text: qsTr("Для этого трека нет текста в доступных источниках.")
                color: AppTheme.textMuted
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
                lineHeight: 1.5
            }

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter

                width: retryLabel.implicitWidth + 28
                height: 34

                radius: 8
                color: retryMouseArea.containsMouse ? AppTheme.panelHover : AppTheme.panelActive

                Text {
                    id: retryLabel

                    anchors.centerIn: parent

                    text: qsTr("Попробовать снова")
                    color: AppTheme.textPrimary
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                }

                MouseArea {
                    id: retryMouseArea

                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor

                    onClicked: {
                        if (root.lyricsController === null || root.lyricsController === undefined) {
                            return
                        }

                        root.retrying = true
                        retryDelay.restart()
                        root.lyricsController.loadLyrics()
                    }
                }
            }
        }

        Text {
            anchors.centerIn: parent

            visible: root.showLoading
            text: qsTr("Загружаем текст…")
            color: AppTheme.textMuted
            font.pixelSize: 13
        }

        // Затемнение у краёв, чтобы строки уходили в фон, а не обрезались.
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top

            height: 34
            z: 2
            enabled: false

            gradient: Gradient {
                GradientStop {
                    position: 0.0
                    color: Qt.rgba(AppTheme.background.r, AppTheme.background.g,
                                   AppTheme.background.b, 0.85)
                }
                GradientStop {
                    position: 1.0
                    color: "transparent"
                }
            }
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom

            height: 34
            z: 2
            enabled: false

            gradient: Gradient {
                GradientStop {
                    position: 0.0
                    color: "transparent"
                }
                GradientStop {
                    position: 1.0
                    color: Qt.rgba(AppTheme.background.r, AppTheme.background.g,
                                   AppTheme.background.b, 0.85)
                }
            }
        }

        Rectangle {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.rightMargin: 28
            anchors.bottomMargin: 18

            z: 3

            visible: !root.followPlayback && root.hasTimedLines && root.currentLine >= 0

            width: followLabel.implicitWidth + 24
            height: 32

            radius: 16
            color: followMouseArea.containsMouse ? AppTheme.panelActive : AppTheme.panel

            Text {
                id: followLabel

                anchors.centerIn: parent

                text: qsTr("К текущей строке")
                color: AppTheme.textPrimary
                font.pixelSize: 12
                font.weight: Font.DemiBold
            }

            MouseArea {
                id: followMouseArea

                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor

                onClicked: {
                    root.followPlayback = true

                    if (root.hasTimedLines && root.currentLine >= 0) {
                        linesView.positionViewAtIndex(root.currentLine, ListView.Center)
                    }
                }
            }
        }
    }

    Rectangle {
        id: footer

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom

        height: 112

        color: Qt.rgba(AppTheme.panel.r, AppTheme.panel.g, AppTheme.panel.b, 0.78)

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top

            height: 1
            color: Qt.rgba(AppTheme.border.r, AppTheme.border.g, AppTheme.border.b, 0.6)
        }

        Row {
            id: progressRow

            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            anchors.topMargin: 12

            height: 28
            spacing: 10

            Text {
                width: 46
                height: parent.height

                text: AppTheme.formatTime(progressSlider.value)
                color: AppTheme.textMuted
                font.pixelSize: 11
                horizontalAlignment: Text.AlignRight
                verticalAlignment: Text.AlignVCenter
            }

            Slider {
                id: progressSlider

                width: Math.max(220, Math.min(root.width - 300, 620))
                height: parent.height

                from: 0
                to: Math.max(1, Number(root.hasController ? root.controller.duration : 0))
                value: Number(root.hasController ? root.controller.position : 0)

                enabled: root.hasTrack && root.hasController && root.controller.duration > 0

                onMoved: {
                    if (root.hasController) {
                        root.controller.seek(Math.round(value))
                    }
                }

                background: Rectangle {
                    x: progressSlider.leftPadding
                    y: progressSlider.topPadding + progressSlider.availableHeight / 2 - height / 2

                    implicitWidth: 200
                    implicitHeight: 4

                    width: progressSlider.availableWidth
                    height: implicitHeight
                    radius: 2

                    color: AppTheme.panelSecondary

                    Rectangle {
                        width: progressSlider.visualPosition * parent.width
                        height: parent.height
                        radius: 2

                        color: root.playerAccent
                    }
                }

                handle: Rectangle {
                    x: progressSlider.leftPadding +
                       progressSlider.visualPosition * (progressSlider.availableWidth - width)
                    y: progressSlider.topPadding + progressSlider.availableHeight / 2 - height / 2

                    implicitWidth: 10
                    implicitHeight: 10

                    radius: 5
                    color: root.playerAccent
                }
            }

            Text {
                width: 46
                height: parent.height

                text: AppTheme.formatTime(progressSlider.to)
                color: AppTheme.textMuted
                font.pixelSize: 11
                verticalAlignment: Text.AlignVCenter
            }
        }

        Row {
            id: controlsRow

            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: progressRow.bottom
            anchors.topMargin: 4

            height: 46
            spacing: 14

            ControlButton {
                anchors.verticalCenter: parent.verticalCenter

                accent: root.playerAccent
                width: 38
                height: 38

                glyph: "prev"
                iconSize: 18
                tip: qsTr("Предыдущий трек")

                enabled: root.hasTrack

                onClicked: {
                    if (root.hasController) {
                        root.controller.previous()
                    }
                }
            }

            Item {
                anchors.verticalCenter: parent.verticalCenter

                width: 46
                height: 46

                Rectangle {
                    anchors.fill: parent
                    radius: width / 2
                    color: root.playerAccent
                }

                Icon {
                    anchors.centerIn: parent

                    glyph: root.hasController && root.controller.playing ? "pause" : "play"
                    color: AppTheme.accentOn
                    size: 20

                    anchors.horizontalCenterOffset: root.hasController &&
                        root.controller.playing ? 0 : 1
                }

                MouseArea {
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor

                    enabled: root.hasTrack && root.hasController

                    onClicked: {
                        if (!root.hasController) {
                            return
                        }

                        if (root.controller.playing) {
                            root.controller.pause()
                        } else {
                            root.controller.play()
                        }
                    }
                }
            }

            ControlButton {
                anchors.verticalCenter: parent.verticalCenter

                accent: root.playerAccent
                width: 38
                height: 38

                glyph: "next"
                iconSize: 18
                tip: qsTr("Следующий трек")

                enabled: root.hasTrack

                onClicked: {
                    if (root.hasController) {
                        root.controller.next()
                    }
                }
            }
        }
    }
}
