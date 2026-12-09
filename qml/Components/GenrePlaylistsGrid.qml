import QtQuick
import QtQuick.Controls.Basic
import YaMusic 1.0

// Сетка плейлистов тега (жанр, спорт) и её состояния загрузки/пустоты.
// Раньше блок был дословно скопирован в GenrePage и SportPage.
Item {
    id: root

    property var controller: null
    property var genreController: null

    property int columns: 6
    property int spacing: 12

    // Ширина из реальной ширины сетки, чтобы карточки заполняли ряд
    readonly property real cardWidth:
        Math.floor((width - root.spacing * (root.columns - 1)) / root.columns)

    implicitHeight: contentColumn.implicitHeight

    Column {
        id: contentColumn

        width: parent.width
        spacing: 28

        Grid {
            width: parent.width
            columns: root.columns

            columnSpacing: root.spacing
            rowSpacing: 16

            Repeater {
                model: root.genreController !== null
                    ? root.genreController.genrePlaylists
                    : []

                delegate: PlaylistCard {
                    required property var modelData

                    cardWidth: root.cardWidth
                    coverUri: String(modelData.coverUri || "")
                    title: String(modelData.title || "")
                    trackCount: Number(modelData.trackCount || 0)

                    onActivated: {
                        if (root.controller === null || root.controller === undefined) {
                            return
                        }

                        root.controller.openPersonalPlaylist(
                            String(modelData.id || ""),
                            String(modelData.uid || ""),
                            Number(modelData.kind || 0))
                    }
                }
            }
        }

        Label {
            visible: root.genreController !== null &&
                !root.genreController.genreLoading &&
                (!root.genreController.genrePlaylists ||
                 root.genreController.genrePlaylists.length === 0)

            width: parent.width

            text: qsTr("Плейлисты не найдены")
            color: AppTheme.textSecondary
            font.pixelSize: 16

            horizontalAlignment: Text.AlignHCenter
        }

        Label {
            visible: root.genreController !== null && root.genreController.genreLoading

            width: parent.width

            text: qsTr("Загрузка плейлистов...")
            color: AppTheme.textSecondary
            font.pixelSize: 16

            horizontalAlignment: Text.AlignHCenter
        }
    }
}
