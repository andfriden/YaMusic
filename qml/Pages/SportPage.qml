import QtQuick
import QtQuick.Controls.Basic
import YaMusic 1.0

pragma ComponentBehavior: Bound

Item {
    id: root

    property var controller: null

    readonly property var genreController:
        root.controller !== null && root.controller !== undefined &&
        root.controller.genreController !== null && root.controller.genreController !== undefined
            ? root.controller.genreController
            : null

    readonly property int margin: 20

    width: parent ? parent.width : 0
    implicitWidth: width
    implicitHeight: contentColumn.implicitHeight + 40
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

        Column {
            width: parent.width
            spacing: 6

            Label {
                width: parent.width

                text: qsTr("Спорт")
                color: AppTheme.textPrimary
                font.pixelSize: 32
                font.bold: true
                elide: Text.ElideRight
            }

            Label {
                width: parent.width

                text: root.genreController && root.genreController.genreLoading
                    ? "Загрузка плейлистов..."
                    : root.genreController && root.genreController.genrePlaylists
                        ? root.genreController.genrePlaylists.length + " плейлистов"
                        : ""

                color: AppTheme.textSecondary
                font.pixelSize: 15
            }
        }

        Label {
            width: parent.width

            text: qsTr("Плейлисты для спорта")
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

    Component.onCompleted: {
        if (root.genreController !== null) {
            root.genreController.loadTagPlaylists("sport")
        }
    }
}