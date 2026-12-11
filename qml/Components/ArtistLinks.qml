import QtQuick
import YaMusic 1.0

pragma ComponentBehavior: Bound

// Список исполнителей трека, каждый — отдельная ссылка на свою страницу.
// Используется в плеере, где у трека может быть несколько артистов.
Row {
    id: root

    property var artists: []          // [{"id": ..., "name": ...}]
    property var controller
    property color baseColor: AppTheme.textSecondary
    property int pixelSize: 12

    spacing: 0

    Repeater {
        model: root.artists

        delegate: Row {
            id: artistRow

            required property var modelData
            required property int index

            // Родитель делегата — сам компонент: в Bound-режиме обращаться
            // к его id напрямую нельзя.
            readonly property var host: parent

            width: implicitWidth
            height: implicitHeight
            spacing: 0

            EntityLink {
                text: String(artistRow.modelData.name || "")
                entityId: String(artistRow.modelData.id || "")
                entityType: "artist"
                controller: artistRow.host.controller
                baseColor: artistRow.host.baseColor
                font.pixelSize: artistRow.host.pixelSize
            }

            Text {
                // Запятая между артистами, после последнего не нужна.
                visible: artistRow.index < artistRow.host.artists.length - 1
                text: ", "
                color: artistRow.host.baseColor
                font.pixelSize: artistRow.host.pixelSize
            }
        }
    }
}
