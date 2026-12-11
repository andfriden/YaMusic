import QtQuick
import QtQuick.Controls.Basic
import YaMusic 1.0

pragma ComponentBehavior: Bound

Item {
    id: root

    property var controller

    readonly property var genreController:
        root.controller && root.controller.genreController
            ? root.controller.genreController
            : null

    readonly property var genreModel:
        root.genreController ? root.genreController.model : null

    readonly property int margin: 24
    readonly property int spacing: 16
    readonly property int columns: 5
    readonly property int cardHeight: 180

    readonly property int cardWidth:
        Math.floor(
            (root.width - root.margin * 2 - root.spacing * (root.columns - 1)) /
            root.columns
        )

    width: parent ? parent.width : 0
    implicitWidth: width
    implicitHeight: contentColumn.implicitHeight + root.margin * 2
    height: implicitHeight

    // Навигацию выполняет MainLayout, страница её не знает
    signal genreRequested(string genreId, string title, string image, string color, var subGenres)

    Rectangle {
        anchors.fill: parent
        color: AppTheme.backgroundPrimary
    }

    Column {
        id: contentColumn

        x: root.margin
        y: root.margin

        width: Math.max(0, root.width - root.margin * 2)
        spacing: 20

        Label {
            width: parent.width

            text: qsTr("Жанры")
            color: AppTheme.textPrimary
            font.pixelSize: 28
            font.bold: true
            elide: Text.ElideRight
        }

        Label {
            width: parent.width

            visible: genreRepeater.count === 0

            text: root.genreController !== null && root.genreController !== undefined &&
                root.genreController.loading
                ? "Загрузка жанров..."
                : "Жанры недоступны"

            color: AppTheme.textSecondary
            font.pixelSize: 16

            horizontalAlignment: Text.AlignHCenter
        }

        Grid {
            id: genreGrid

            visible: genreRepeater.count > 0

            property real cardWidth: root.cardWidth
            property real cardHeight: root.cardHeight
            property var host: root

            width: parent.width
            columns: root.columns

            rowSpacing: root.spacing
            columnSpacing: root.spacing

            Repeater {
                id: genreRepeater

                model: root.genreModel

                delegate: Item {
                    id: genreCard

                    required property string title
                    required property string genreId
                    required property string image300
                    required property string color
                    required property var subGenres

                    readonly property var host: parent
                    width: genreCard.host.cardWidth
                    height: genreCard.host.cardHeight

                    Rectangle {
                        anchors.fill: parent
                        radius: 14
                        clip: true
                        color: genreCard.color && genreCard.color.length > 0
                            ? genreCard.color
                            : AppTheme.panelSecondary

                        Image {
                            anchors.fill: parent

                            source: genreCard.image300 && genreCard.image300.length > 0
                                ? "image://yandex/" + genreCard.image300
                                : ""

                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                            cache: true
                        }

                        // Затемнение, чтобы белый текст читался
                        Rectangle {
                            anchors.fill: parent
                            color: "#40000000"
                        }

                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom

                            height: 90

                            gradient: Gradient {
                                GradientStop { position: 0.0; color: "transparent" }
                                GradientStop { position: 1.0; color: "#CC000000" }
                            }
                        }

                        Label {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            anchors.margins: 14

                            text: genreCard.title || ""
                            color: "white"
                            font.pixelSize: 18
                            font.bold: true

                            elide: Text.ElideRight
                            maximumLineCount: 2
                            wrapMode: Text.Wrap
                        }

                        MouseArea {
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor

                            onClicked: {
                                const id = String(genreCard.genreId || "").trim()

                                if (id.length === 0) {
                                    return
                                }

                                genreCard.host.host.genreRequested(
                                    id,
                                    genreCard.title || "",
                                    genreCard.image300 || "",
                                    genreCard.color || "",
                                    genreCard.subGenres || []
                                )
                            }

                            onEntered: parent.opacity = 0.85
                            onExited: parent.opacity = 1.0
                        }
                
                    }
                }
            }
        }
    }

    Component.onCompleted: {
        if (root.genreController !== null && root.genreController !== undefined) {
            root.genreController.loadGenres()
        }
    }
}