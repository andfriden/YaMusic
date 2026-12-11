import QtQuick
import QtQuick.Controls.Basic
import YaMusic 1.0

pragma ComponentBehavior: Bound

// Импорт плейлиста Spotify, Apple Music или YouTube Music в Яндекс Музыку.
// Все шаги (загрузка страницы, поиск треков, создание плейлиста) идут
// в контроллере; диалог только показывает состояние и даёт кнопки.
Popup {
    id: root

    property var controller

    // Значения PlaylistImportController::State.
    readonly property int stateIdle: 0
    readonly property int stateFetching: 1
    readonly property int stateReady: 2
    readonly property int stateMatching: 3
    readonly property int stateCreating: 4
    readonly property int stateAdding: 5
    readonly property int stateCompleted: 6
    readonly property int stateFailed: 7

    readonly property int state: controller ? controller.state : stateIdle
    readonly property bool busy: controller ? controller.busy : false

    anchors.centerIn: Overlay.overlay

    width: Math.min(560, Overlay.overlay ? Overlay.overlay.width * 0.9 : 560)
    height: contentColumn.implicitHeight + 40

    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape

    background: Rectangle {
        color: AppTheme.panel
        radius: 12
        border.width: 1
        border.color: AppTheme.border
    }

    onOpened: {
        if (root.controller) {
            root.controller.reset()
        }

        linkField.text = ""
        linkField.forceActiveFocus()
    }

    function submitLink() {
        if (!root.controller) {
            return
        }

        if (linkField.text.trim().length === 0) {
            return
        }

        root.controller.begin(linkField.text)
    }

    Column {
        id: contentColumn

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 20

        spacing: 12

        Label {
            width: parent.width

            text: qsTr("Импорт плейлиста")
            color: AppTheme.textPrimary
            font.pixelSize: 18
            font.bold: true
        }

        // Шаг 1. Ссылка на внешний плейлист.
        Column {
            width: parent.width
            spacing: 8

            visible: root.state === root.stateIdle || (root.state === root.stateFailed
                                                       && linkField.text.length > 0
                                                       && !root.controller
                                                       || (root.state === root.stateFailed
                                                           && root.controller
                                                           && root.controller.totalTracks === 0))

            Label {
                width: parent.width

                text: qsTr("Подойдёт ссылка на плейлист: open.spotify.com/playlist/…, music.apple.com/…/playlist/… или music.youtube.com/playlist?list=…")
                color: AppTheme.textSecondary
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }

            TextField {
                id: linkField

                width: parent.width

                placeholderText: qsTr("https://open.spotify.com/playlist/…")
                selectByMouse: true

                enabled: !root.busy

                onAccepted: root.submitLink()
            }

            Row {
                width: parent.width
                spacing: 8
                layoutDirection: Qt.RightToLeft

                Rectangle {
                    width: continueLabel.implicitWidth + 28
                    height: 30
                    radius: 8

                    color: continueMouse.containsMouse ? AppTheme.accentHover : AppTheme.accent

                    Label {
                        id: continueLabel

                        anchors.centerIn: parent

                        text: qsTr("Продолжить")
                        color: AppTheme.accentOn
                        font.pixelSize: 12
                        font.bold: true
                    }

                    MouseArea {
                        id: continueMouse

                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor

                        onClicked: root.submitLink()
                    }
                }
            }
        }

        // Шаг 2. Плейлист прочитан: название можно поправить.
        Column {
            width: parent.width
            spacing: 8

            visible: root.state === root.stateReady

            Label {
                width: parent.width

                text: qsTr("Найдено треков: %1. Источник: %2").arg(
                          root.controller ? root.controller.totalTracks : 0).arg(
                          root.controller ? root.controller.sourceName : "")
                color: AppTheme.textSecondary
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }

            TextField {
                width: parent.width

                text: root.controller ? root.controller.title : ""

                placeholderText: qsTr("Название плейлиста в Яндекс Музыке")

                selectByMouse: true

                onTextEdited: if (root.controller) {
                    root.controller.title = text
                }
            }

            Row {
                width: parent.width
                spacing: 8
                layoutDirection: Qt.RightToLeft

                Rectangle {
                    width: importLabel.implicitWidth + 28
                    height: 30
                    radius: 8

                    color: importMouse.containsMouse ? AppTheme.accentHover : AppTheme.accent

                    Label {
                        id: importLabel

                        anchors.centerIn: parent

                        text: qsTr("Импортировать")
                        color: AppTheme.accentOn
                        font.pixelSize: 12
                        font.bold: true
                    }

                    MouseArea {
                        id: importMouse

                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor

                        onClicked: if (root.controller) {
                            root.controller.startImport()
                        }
                    }
                }

                Rectangle {
                    width: cancelReadyLabel.implicitWidth + 28
                    height: 30
                    radius: 8

                    color: cancelReadyMouse.containsMouse ? AppTheme.panelHover : AppTheme.panelSecondary
                    border.width: 1
                    border.color: AppTheme.borderSubtle

                    Label {
                        id: cancelReadyLabel

                        anchors.centerIn: parent

                        text: qsTr("Отмена")
                        color: AppTheme.textPrimary
                        font.pixelSize: 12
                    }

                    MouseArea {
                        id: cancelReadyMouse

                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor

                        onClicked: root.close()
                    }
                }
            }
        }

        // Загрузка страницы и поиск треков.
        Column {
            width: parent.width
            spacing: 8

            visible: root.state === root.stateFetching || root.state === root.stateMatching
                     || root.state === root.stateCreating || root.state === root.stateAdding

            Label {
                width: parent.width

                text: root.state === root.stateFetching
                      ? qsTr("Читаем плейлист…")
                      : root.state === root.stateMatching
                        ? qsTr("Ищем треки в Яндекс Музыке: %1 из %2").arg(
                              root.controller ? root.controller.progressDone : 0).arg(
                              root.controller ? root.controller.progressTotal : 0)
                        : root.state === root.stateCreating
                          ? qsTr("Создаём плейлист…")
                          : qsTr("Добавляем треки…")

                color: AppTheme.textPrimary
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }

            Rectangle {
                width: parent.width
                height: 6
                radius: 3

                color: AppTheme.panelSecondary

                Rectangle {
                    height: parent.height
                    radius: parent.radius

                    color: AppTheme.accent

                    width: {
                        if (!root.controller || root.controller.progressTotal <= 0) {
                            return 0
                        }

                        const ratio = root.controller.progressDone / root.controller.progressTotal
                        return parent.width * Math.max(0, Math.min(1, ratio))
                    }

                    visible: root.state === root.stateMatching
                }
            }

            Label {
                width: parent.width

                visible: root.state === root.stateMatching

                text: qsTr("Найдено: %1").arg(root.controller ? root.controller.matchedTracks : 0)
                color: AppTheme.textSecondary
                font.pixelSize: 12
            }

            Row {
                width: parent.width
                spacing: 8
                layoutDirection: Qt.RightToLeft

                visible: root.state === root.stateFetching || root.state === root.stateMatching

                Rectangle {
                    width: cancelBusyLabel.implicitWidth + 28
                    height: 30
                    radius: 8

                    color: cancelBusyMouse.containsMouse ? AppTheme.panelHover : AppTheme.panelSecondary
                    border.width: 1
                    border.color: AppTheme.borderSubtle

                    Label {
                        id: cancelBusyLabel

                        anchors.centerIn: parent

                        text: qsTr("Отмена")
                        color: AppTheme.textPrimary
                        font.pixelSize: 12
                    }

                    MouseArea {
                        id: cancelBusyMouse

                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor

                        onClicked: if (root.controller) {
                            root.controller.cancel()
                        }
                    }
                }
            }
        }

        // Итог импорта.
        Column {
            width: parent.width
            spacing: 8

            visible: root.state === root.stateCompleted

            Label {
                width: parent.width

                text: root.controller ? root.controller.summary : ""
                color: AppTheme.textPrimary
                font.pixelSize: 13
                wrapMode: Text.Wrap
            }

            Label {
                width: parent.width

                text: qsTr("Не найдено: %1").arg(
                          root.controller ? root.controller.unmatchedTracks.length : 0)
                color: AppTheme.textSecondary
                font.pixelSize: 12

                visible: root.controller && root.controller.unmatchedTracks.length > 0
            }

            ListView {
                width: parent.width
                height: Math.min(160, contentHeight)
                clip: true

                model: root.controller ? root.controller.unmatchedTracks : []
                visible: count > 0

                delegate: Column {
                    id: importRow

                    required property var modelData

                    width: ListView.view ? ListView.view.width : 0
                    spacing: 2

                    Label {
                        width: parent.width

                        text: importRow.modelData.title
                        color: AppTheme.textPrimary
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }

                    Label {
                        width: parent.width

                        text: importRow.modelData.artist
                        color: AppTheme.textSecondary
                        font.pixelSize: 11
                        elide: Text.ElideRight
                    }
                }
            }

            Rectangle {
                width: doneLabel.implicitWidth + 28
                height: 30
                radius: 8

                color: doneMouse.containsMouse ? AppTheme.accentHover : AppTheme.accent

                Label {
                    id: doneLabel

                    anchors.centerIn: parent

                    text: qsTr("Готово")
                    color: AppTheme.accentOn
                    font.pixelSize: 12
                    font.bold: true
                }

                MouseArea {
                    id: doneMouse

                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor

                    onClicked: root.close()
                }
            }
        }

        // Ошибка.
        Column {
            width: parent.width
            spacing: 8

            visible: root.state === root.stateFailed

            Label {
                width: parent.width

                text: root.controller ? root.controller.errorText : ""
                color: AppTheme.error
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }

            Row {
                spacing: 8

                Rectangle {
                    width: retryLabel.implicitWidth + 28
                    height: 30
                    radius: 8

                    color: retryMouse.containsMouse ? AppTheme.panelHover : AppTheme.panelSecondary
                    border.width: 1
                    border.color: AppTheme.borderSubtle

                    Label {
                        id: retryLabel

                        anchors.centerIn: parent

                        text: qsTr("Другая ссылка")
                        color: AppTheme.textPrimary
                        font.pixelSize: 12
                    }

                    MouseArea {
                        id: retryMouse

                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor

                        onClicked: if (root.controller) {
                            root.controller.reset()
                            linkField.text = ""
                            linkField.forceActiveFocus()
                        }
                    }
                }

                Rectangle {
                    width: closeFailedLabel.implicitWidth + 28
                    height: 30
                    radius: 8

                    color: closeFailedMouse.containsMouse ? AppTheme.accentHover : AppTheme.accent

                    Label {
                        id: closeFailedLabel

                        anchors.centerIn: parent

                        text: qsTr("Закрыть")
                        color: AppTheme.accentOn
                        font.pixelSize: 12
                        font.bold: true
                    }

                    MouseArea {
                        id: closeFailedMouse

                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor

                        onClicked: root.close()
                    }
                }
            }
        }
    }
}
