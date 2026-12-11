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

    // Делегат Repeater в Bound-режиме не видит id компонента, поэтому все
    // нужные ему значения передаём через модель: собственный parent у
    // делегата — сам Repeater, а не этот Row.
    readonly property var entries: {
        const source = root.artists || []
        const items = []

        for (let i = 0; i < source.length; ++i) {
            const artist = source[i] || {}

            items.push({
                name: String(artist.name || ""),
                entityId: String(artist.id || ""),
                controller: root.controller,
                baseColor: root.baseColor,
                pixelSize: root.pixelSize,
                isLast: i === source.length - 1
            })
        }

        return items
    }

    Repeater {
        model: root.entries

        delegate: Row {
            id: artistRow

            required property var modelData

            width: implicitWidth
            height: implicitHeight
            spacing: 0

            EntityLink {
                text: String(artistRow.modelData.name || "")
                entityId: String(artistRow.modelData.entityId || "")
                entityType: "artist"
                controller: artistRow.modelData.controller
                baseColor: artistRow.modelData.baseColor
                font.pixelSize: artistRow.modelData.pixelSize
            }

            Text {
                // Запятая между артистами, после последнего не нужна.
                visible: !artistRow.modelData.isLast
                text: ", "
                color: artistRow.modelData.baseColor
                font.pixelSize: artistRow.modelData.pixelSize
            }
        }
    }
}
