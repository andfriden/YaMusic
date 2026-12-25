import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import YaMusic 1.0

pragma ComponentBehavior: Bound

// Очередь загрузок и очередь отложенных операций (outbox).
Item {
    id: root

    property var controller

    readonly property bool fillHeight: true

    readonly property var downloads:
        root.controller !== null && root.controller !== undefined &&
        root.controller.downloadService !== undefined
            ? root.controller.downloadService
            : null

    readonly property var outbox:
        root.controller !== null && root.controller !== undefined &&
        root.controller.outbox !== undefined
            ? root.controller.outbox
            : null

    readonly property var connectivity:
        root.controller !== null && root.controller !== undefined &&
        root.controller.connectivity !== undefined
            ? root.controller.connectivity
            : null

    readonly property var downloadItems:
        root.downloads !== null ? root.downloads.items : []

    readonly property int downloadCount:
        root.downloads !== null ? Number(root.downloads.count) : 0

    readonly property bool hasFinishedDownloads: {
        const items = root.downloadItems
        for (let i = 0; i < items.length; ++i) {
            const key = String(items[i].statusKey || "")
            if (key === "done" || key === "error" || key === "cancelled") {
                return true
            }
        }
        return false
    }

    readonly property bool offline:
        root.connectivity !== null && root.connectivity.online === false

    function downloadStatusLabel(item) {
        const key = String(item.statusKey || "")
        const error = String(item.error || "")
        if (key === "queued") {
            return error.length > 0 ? error : qsTr("В очереди")
        }
        if (key === "resolving") {
            return qsTr("Получение ссылки…")
        }
        if (key === "downloading") {
            return qsTr("Скачивание… %1%").arg(Math.round(Number(item.progress || 0) * 100))
        }
        if (key === "processing") {
            return qsTr("Обработка…")
        }
        if (key === "done") {
            return qsTr("Готово")
        }
        if (key === "error") {
            return error.length > 0 ? error : qsTr("Ошибка")
        }
        if (key === "cancelled") {
            return qsTr("Отменено")
        }
        return ""
    }

    function operationLabel(type) {
        switch (String(type || "")) {
        case "like_track": return qsTr("Лайк трека")
        case "dislike_track": return qsTr("Дизлайк трека")
        case "like_album": return qsTr("Лайк альбома")
        case "like_artist": return qsTr("Лайк исполнителя")
        case "play_report": return qsTr("Отчёт о прослушивании")
        case "playlist_create": return qsTr("Создание плейлиста")
        case "playlist_rename": return qsTr("Переименование плейлиста")
        case "playlist_delete": return qsTr("Удаление плейлиста")
        case "playlist_add_track": return qsTr("Добавление трека в плейлист")
        case "playlist_remove_track": return qsTr("Удаление трека из плейлиста")
        default: return String(type || "")
        }
    }

    width: parent ? parent.width : 0
    height: parent ? parent.height : 700
    implicitWidth: width
    implicitHeight: height

    component ActionButton: Rectangle {
        id: button

        property string label: ""
        property bool danger: false

        signal clicked()

        implicitWidth: buttonLabel.implicitWidth + 24
        implicitHeight: 30

        radius: 7
        color: buttonMouse.containsMouse ? AppTheme.panelHover : AppTheme.panel
        border.width: 1
        border.color: button.danger ? AppTheme.error : AppTheme.borderSubtle

        Label {
            id: buttonLabel
            anchors.centerIn: parent
            text: button.label
            color: button.danger ? AppTheme.error : AppTheme.textPrimary
            font.pixelSize: 12
        }

        MouseArea {
            id: buttonMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: button.clicked()
        }
    }

    Rectangle {
        anchors.fill: parent
        color: AppTheme.backgroundPrimary
    }

    Flickable {
        id: pageFlickable

        anchors.fill: parent

        clip: true
        boundsBehavior: Flickable.StopAtBounds

        contentWidth: width
        contentHeight: contentColumn.implicitHeight + 40

        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        Column {
            id: contentColumn

            property var downloadService: root.downloads
            property var outboxService: root.outbox
            property var downloadItems: root.downloadItems

            width: pageFlickable.width - 40
            anchors.left: parent.left
            anchors.leftMargin: 20
            anchors.top: parent.top
            anchors.topMargin: 20

            spacing: 16

            RowLayout {
                width: parent.width
                spacing: 10

                Label {
                    Layout.fillWidth: true

                    text: qsTr("Загрузки")
                    color: AppTheme.textPrimary
                    font.pixelSize: 28
                    font.bold: true
                }

                ActionButton {
                    visible: root.hasFinishedDownloads
                    label: qsTr("Очистить завершённые")

                    onClicked: {
                        if (root.downloads !== null) root.downloads.clearFinished()
                    }
                }
            }

            Label {
                width: parent.width
                visible: root.downloadCount === 0

                text: qsTr("Очередь загрузок пуста. Скачивайте треки, альбомы и плейлисты из меню и со страниц.")
                color: AppTheme.textSecondary
                font.pixelSize: 13
                wrapMode: Text.WordWrap
            }

            Repeater {
                model: root.downloadCount > 0 ? contentColumn.downloadItems : null

                delegate: Rectangle {
                    id: downloadRow

                    required property var modelData

                    readonly property var host: parent
                    readonly property string statusKey: String(downloadRow.modelData.statusKey || "")
                    readonly property bool canCancel: Boolean(downloadRow.modelData.canCancel)
                    readonly property bool canRetry: Boolean(downloadRow.modelData.canRetry)
                    readonly property real rowProgress: Number(downloadRow.modelData.progress || 0)

                    width: downloadRow.host ? downloadRow.host.width : 0
                    height: 78

                    radius: 10
                    color: AppTheme.panelSecondary
                    border.width: 1
                    border.color: AppTheme.borderSubtle

                    Column {
                        anchors.left: parent.left
                        anchors.leftMargin: 14
                        anchors.right: rowButtons.left
                        anchors.rightMargin: 12
                        anchors.verticalCenter: parent.verticalCenter

                        spacing: 4

                        Label {
                            width: parent.width

                            text: {
                                const item = downloadRow.modelData
                                const artist = String(item.artist || "")
                                const title = String(item.title || "")
                                return artist.length > 0 ? artist + " — " + title : title
                            }

                            color: AppTheme.textPrimary
                            font.pixelSize: 13
                            font.bold: true
                            elide: Text.ElideRight
                        }

                        Label {
                            width: parent.width

                            text: root.downloadStatusLabel(downloadRow.modelData)
                            color: downloadRow.statusKey === "error"
                                ? AppTheme.error
                                : (downloadRow.statusKey === "done" ? AppTheme.accent : AppTheme.textSecondary)
                            font.pixelSize: 11
                            elide: Text.ElideRight
                        }

                        Rectangle {
                            width: parent.width
                            height: 4
                            radius: 2
                            color: AppTheme.borderSubtle

                            Rectangle {
                                width: parent.width * Math.max(0, Math.min(1, downloadRow.rowProgress))
                                height: parent.height
                                radius: 2
                                color: downloadRow.statusKey === "error" ? AppTheme.error : AppTheme.accent
                            }
                        }

                        Label {
                            width: parent.width
                            visible: String(downloadRow.modelData.filePath || "").length > 0

                            text: String(downloadRow.modelData.filePath || "")
                            color: AppTheme.textMuted
                            font.pixelSize: 10
                            elide: Text.ElideMiddle
                        }
                    }

                    RowLayout {
                        id: rowButtons

                        anchors.right: parent.right
                        anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter

                        spacing: 6

                        ActionButton {
                            visible: downloadRow.canCancel
                            label: qsTr("Отменить")

                            onClicked: {
                                if (downloadRow.host && downloadRow.host.downloadService) {
                                    downloadRow.host.downloadService.cancelDownload(
                                        String(downloadRow.modelData.id || ""))
                                }
                            }
                        }

                        ActionButton {
                            visible: downloadRow.canRetry
                            label: qsTr("Повторить")

                            onClicked: {
                                if (downloadRow.host && downloadRow.host.downloadService) {
                                    downloadRow.host.downloadService.retryDownload(
                                        String(downloadRow.modelData.id || ""))
                                }
                            }
                        }

                        ActionButton {
                            label: qsTr("Убрать")

                            onClicked: {
                                if (downloadRow.host && downloadRow.host.downloadService) {
                                    downloadRow.host.downloadService.removeDownload(
                                        String(downloadRow.modelData.id || ""))
                                }
                            }
                        }
                    }
                }
            }

            Rectangle {
                width: parent.width
                height: 1
                color: AppTheme.borderSubtle
            }

            RowLayout {
                width: parent.width
                spacing: 10

                Label {
                    Layout.fillWidth: true

                    text: qsTr("Очередь отправки")
                    color: AppTheme.textPrimary
                    font.pixelSize: 18
                    font.bold: true
                }

                Label {
                    visible: root.offline

                    text: qsTr("Нет сети — операции ждут подключения")
                    color: AppTheme.warning
                    font.pixelSize: 12
                }
            }

            Label {
                width: parent.width
                visible: root.outbox === null || Number(root.outbox.count) === 0

                text: qsTr("Все действия отправлены.")
                color: AppTheme.textSecondary
                font.pixelSize: 13
            }

            RowLayout {
                width: parent.width
                visible: root.outbox !== null && Number(root.outbox.count) > 0
                spacing: 10

                Label {
                    Layout.fillWidth: true

                    text: root.outbox !== null
                        ? qsTr("Ожидают: %1, с ошибкой: %2")
                            .arg(root.outbox.pendingCount)
                            .arg(root.outbox.failedCount)
                        : ""

                    color: AppTheme.textSecondary
                    font.pixelSize: 12
                }

                ActionButton {
                    label: qsTr("Повторить")

                    onClicked: {
                        if (root.outbox !== null) root.outbox.retry()
                    }
                }

                ActionButton {
                    label: qsTr("Очистить")
                    danger: true

                    onClicked: {
                        if (root.outbox !== null) root.outbox.clear()
                    }
                }
            }

            Label {
                width: parent.width
                visible: root.outbox !== null && String(root.outbox.lastError || "").length > 0

                text: root.outbox !== null ? String(root.outbox.lastError || "") : ""
                color: AppTheme.error
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }

            Repeater {
                model: root.outbox !== null && Number(root.outbox.count) > 0
                    ? contentColumn.outboxService.items
                    : null

                delegate: Rectangle {
                    id: outboxRow

                    required property var modelData

                    readonly property var host: parent

                    width: outboxRow.host ? outboxRow.host.width : 0
                    height: 36

                    radius: 8
                    color: AppTheme.panelSecondary
                    border.width: 1
                    border.color: Boolean(outboxRow.modelData.failed) ? AppTheme.error : AppTheme.borderSubtle

                    Label {
                        anchors.left: parent.left
                        anchors.leftMargin: 12
                        anchors.verticalCenter: parent.verticalCenter

                        text: root.operationLabel(String(outboxRow.modelData.type || ""))
                        color: AppTheme.textPrimary
                        font.pixelSize: 12
                    }

                    Label {
                        anchors.right: parent.right
                        anchors.rightMargin: 12
                        anchors.verticalCenter: parent.verticalCenter

                        text: {
                            const item = outboxRow.modelData
                            const error = String(item.error || "")
                            if (error.length > 0) return error
                            return qsTr("Попыток: %1").arg(Number(item.attempts || 0))
                        }
                        color: Boolean(outboxRow.modelData.failed) ? AppTheme.error : AppTheme.textMuted
                        font.pixelSize: 11
                        elide: Text.ElideRight
                        width: Math.min(implicitWidth, parent.width * 0.6)
                    }
                }
            }
        }
    }
}
