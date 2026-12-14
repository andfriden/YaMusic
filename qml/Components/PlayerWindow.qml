import QtQuick
import QtQuick.Window
import YaMusic 1.0

pragma ComponentBehavior: Bound

// Расширенный плеер в отдельном окне поверх основного. Делит с основным
// окном один QQmlEngine, поэтому AppTheme, appController и image-провайдер
// "yandex" доступны здесь так же, как в любом загружаемом QML. Окно
// непрозрачное и большое по умолчанию; внутренний плеер сам растягивается
// и повторяет фон и акцент основного окна.
Window {
    id: root

    property var controller

    width: 1440
    height: 900
    minimumWidth: 1100
    minimumHeight: 720

    flags: Qt.Window | Qt.WindowSystemMenuHint | Qt.WindowTitleHint |
        Qt.WindowCloseButtonHint

    title: qsTr("YaMusic — плеер")
    color: AppTheme.background
    visible: false
    // Окно верхнеуровневое: не транзиент основного, иначе скрывается вместе с ним.
    transientParent: null

    // Закрытие окна плеера (кнопкой «Свернуть» или крестиком окна):
    // основное окно должно вернуться на экран.
    signal closeRequested()

    function showPlayer() {
        root.visible = true
        root.raise()
        root.requestActivate()
    }

    function hidePlayer() {
        root.visible = false
    }

    onClosing: {
        root.closeRequested()
    }

    ExpandedNowPlaying {
        id: player

        anchors.fill: parent

        controller: root.controller

        onClosed: {
            root.hidePlayer()
            root.closeRequested()
        }
    }
}
