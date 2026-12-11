import QtQuick
import QtQuick.Controls.Basic
import YaMusic 1.0

pragma ComponentBehavior: Bound

Label {
    id: root

    property string message: ""
    property int hideDelay: 3000

    height: 24

    text: message
    textFormat: Text.PlainText
    leftPadding: 12
    rightPadding: 12
    font.pixelSize: 12

    color: AppTheme.textSecondary

    horizontalAlignment: Text.AlignHCenter
    verticalAlignment: Text.AlignVCenter

    elide: Text.ElideRight

    opacity: 0
    visible: enabled && opacity > 0

    onEnabledChanged: {
        if (!enabled) {
            hideTimer.stop()
            root.message = ""
            root.hide()
        }
    }

    Behavior on opacity { NumberAnimation { duration: 200 } }

    function show(text) {
        if (!root.enabled) return
        root.message = text
        root.opacity = 1
        hideTimer.restart()
    }

    function hide() {
        root.opacity = 0
    }

    Timer {
        id: hideTimer
        interval: root.hideDelay
        onTriggered: root.hide()
    }
}
