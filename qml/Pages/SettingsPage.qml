import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import YaMusic 1.0

pragma ComponentBehavior: Bound

Item {
    id: root

    property var controller
    property var authController

    signal crashReportsRequested()

    // Страница занимает всю высоту области просмотра, а не свою контентную.
    readonly property bool fillHeight: true

    width: parent ? parent.width : 0
    height: parent ? parent.height : 700
    implicitWidth: width
    implicitHeight: height

    readonly property var updateController:
        root.controller !== null && root.controller !== undefined &&
        root.controller.updateController !== undefined
            ? root.controller.updateController
            : null

    readonly property bool autoUpdateCheck:
        root.updateController !== null && root.updateController.autoCheckEnabled

    readonly property string updateBadge:
        root.updateController !== null && root.updateController.updateAvailable
            ? "Доступна версия " + root.updateController.latestVersion
            : ""

    readonly property var preloadController:
        root.controller !== null && root.controller !== undefined &&
        root.controller.preloadController !== undefined
            ? root.controller.preloadController
            : null

    readonly property bool preloadEnabled:
        root.preloadController !== null && root.preloadController.enabled

    readonly property string cacheUsage:
        root.preloadController !== null
            ? root.preloadController.usedMb.toFixed(0) + " МБ из " +
              root.preloadController.limitMb + " МБ"
            : ""

    readonly property string preloadReady:
        root.preloadController !== null && root.preloadController.windowCount > 0
            ? "Готово " + root.preloadController.readyCount + " из " +
              root.preloadController.windowCount
            : ""

    readonly property int cacheReserveMb:
        root.preloadController !== null ? root.preloadController.reserveMb : 1024

    function cacheReserveLabel() {
        if (root.cacheReserveMb >= 1024 && root.cacheReserveMb % 1024 === 0) {
            return qsTr("%1 ГБ").arg(root.cacheReserveMb / 1024)
        }
        return qsTr("%1 МБ").arg(root.cacheReserveMb)
    }

    function nextCacheReserveMb() {
        const presets = [256, 512, 1024, 2048, 4096]
        for (let i = 0; i < presets.length; ++i) {
            if (presets[i] > root.cacheReserveMb) {
                return presets[i]
            }
        }
        return presets[0]
    }

    readonly property var crashReporter:
        root.controller !== null && root.controller !== undefined &&
        root.controller.crashReporter !== undefined
            ? root.controller.crashReporter
            : null

    readonly property string crashReportLabel:
        root.crashReporter !== null && root.crashReporter.reportCount > 0
            ? "Отчёты о падениях: " + root.crashReporter.reportCount
            : "Отчёты о падениях"

    readonly property var playbackSettings:
        root.controller !== null && root.controller !== undefined &&
        root.controller.playbackSettingsController !== undefined
            ? root.controller.playbackSettingsController
            : null

    readonly property int crossfadeSeconds:
        root.playbackSettings !== null ? root.playbackSettings.crossfadeSeconds : 0

    readonly property bool gaplessEnabled:
        root.playbackSettings !== null ? root.playbackSettings.gaplessEnabled : true

    readonly property bool autoplayOnStartup:
        root.playbackSettings !== null && root.playbackSettings.autoplayOnStartup

    readonly property string uiLanguage:
        root.controller !== null && root.controller !== undefined &&
        root.controller.uiLanguage !== undefined
            ? root.controller.uiLanguage
            : "ru"

    readonly property var themeController:
        root.controller !== null && root.controller !== undefined &&
        root.controller.themeController !== undefined
            ? root.controller.themeController
            : null

    readonly property string themeMode:
        root.themeController !== null ? root.themeController.themeMode : "system"

    readonly property var networkProxy:
        root.controller !== null && root.controller !== undefined &&
        root.controller.networkProxyController !== undefined
            ? root.controller.networkProxyController
            : null

    readonly property var webRemote:
        root.controller !== null && root.controller !== undefined &&
        root.controller.webRemoteController !== undefined
            ? root.controller.webRemoteController
            : null

    readonly property var systemIntegration:
        root.controller !== null && root.controller !== undefined &&
        root.controller.systemIntegrationController !== undefined
            ? root.controller.systemIntegrationController
            : null

    readonly property var hotkeys:
        root.controller !== null && root.controller !== undefined &&
        root.controller.hotkeysController !== undefined
            ? root.controller.hotkeysController
            : null

    Flickable {
        id: pageFlickable

        anchors.fill: parent

        clip: true
        boundsBehavior: Flickable.StopAtBounds

        contentWidth: width
        contentHeight: settingsColumn.implicitHeight + 40

        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        Column {
            id: settingsColumn

            width: Math.min(760, pageFlickable.width - 48)
            anchors.left: parent.left
            anchors.leftMargin: 24
            anchors.top: parent.top
            anchors.topMargin: 8

            spacing: 8

            Text {
                width: parent.width
                text: qsTr("Настройки")
                color: AppTheme.textPrimary
                font.pixelSize: 24
                font.bold: true
            }

            Rectangle {
                width: parent.width
                height: 1
                color: AppTheme.borderSubtle
            }

            Text {
                width: parent.width
                text: qsTr("Оформление")
                color: AppTheme.textSecondary
                font.pixelSize: 11
                font.bold: true
                anchors.topMargin: 6
            }

            Row {
                property var themeController: root.themeController

                width: parent.width
                spacing: 8

                Repeater {
                    model: [
                        { key: "light", title: qsTr("Светлая") },
                        { key: "dark", title: qsTr("Тёмная") },
                        { key: "system", title: qsTr("Системная") }
                    ]

                    delegate: Rectangle {
                        id: themeButton

                        required property var modelData

                        readonly property var host: parent

                        width: themeLabel.implicitWidth + 24
                        height: 26
                        radius: 6

                        readonly property bool selected:
                            themeButton.host.themeController !== null &&
                            themeButton.host.themeController.themeMode === themeButton.modelData.key

                        color: selected
                               ? AppTheme.accent
                               : (themeMouse.containsMouse ? AppTheme.panelHover : AppTheme.panelSecondary)

                        border.width: 1
                        border.color: AppTheme.borderSubtle

                        Text {
                            id: themeLabel

                            anchors.centerIn: parent

                            text: themeButton.modelData.title
                            color: parent.selected ? AppTheme.accentOn : AppTheme.textPrimary
                            font.pixelSize: 12
                        }

                        MouseArea {
                            id: themeMouse

                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor

                            onClicked: {
                                if (themeButton.host.themeController) {
                                    themeButton.host.themeController.setThemeMode(
                                        themeButton.modelData.key)
                                }
                            }
                        }
                    }
                }
            }

            Text {
                width: parent.width
                visible: root.themeMode === "system"
                text: qsTr("Следует оформлению системы")
                color: AppTheme.textMuted
                font.pixelSize: 10
                wrapMode: Text.Wrap
            }

            Rectangle {
                width: parent.width
                height: 1
                color: AppTheme.borderSubtle
            }

            Row {
                width: parent.width
                height: 26
                spacing: 8

                Text {
                    width: parent.width - 140
                    height: parent.height

                    text: qsTr("Язык интерфейса")
                    color: AppTheme.textPrimary
                    font.pixelSize: 13

                    verticalAlignment: Text.AlignVCenter
                }

                Rectangle {
                    width: 132
                    height: 24
                    radius: 6

                    anchors.verticalCenter: parent.verticalCenter

                    color: interfaceLanguageArea.containsMouse ? AppTheme.panelActive : AppTheme.panelSecondary

                    border.width: 1
                    border.color: AppTheme.borderSubtle

                    Text {
                        anchors.centerIn: parent

                        text: root.uiLanguage === "en" ? "English" : qsTr("Русский")
                        color: AppTheme.textPrimary
                        font.pixelSize: 12
                    }

                    MouseArea {
                        id: interfaceLanguageArea

                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor

                        onClicked: {
                            if (root.controller) {
                                root.controller.uiLanguage = root.uiLanguage === "en" ? "ru" : "en"
                            }
                        }
                    }
                }
            }

            Text {
                width: parent.width

                text: qsTr("Применится после перезапуска приложения")
                color: AppTheme.textMuted
                font.pixelSize: 10
                wrapMode: Text.Wrap
            }

            Rectangle {
                width: parent.width
                height: 1
                color: AppTheme.borderSubtle
            }

            Row {
                width: parent.width
                height: 26
                spacing: 8

                Text {
                    width: parent.width - 28
                    height: parent.height

                    text: qsTr("Сворачивать в трей при закрытии")
                    color: AppTheme.textPrimary
                    font.pixelSize: 12

                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }

                Item {
                    width: 20
                    height: 20

                    anchors.verticalCenter: parent.verticalCenter

                    Rectangle {
                        anchors.fill: parent
                        radius: 4

                        color: root.controller && root.controller.closeToTray
                            ? AppTheme.accent
                            : AppTheme.panelSecondary

                        border.width: 1
                        border.color: AppTheme.border

                        Text {
                            anchors.centerIn: parent

                            text: root.controller && root.controller.closeToTray
                                ? "✓"
                                : ""
                            color: AppTheme.accentOn
                            font.pixelSize: 11
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor

                        onClicked: {
                            if (root.controller) {
                                root.controller.closeToTray = !root.controller.closeToTray
                            }
                        }
                    }
                }
            }

            Text {
                width: parent.width

                text: qsTr("Крестик скрывает окно, музыка продолжает играть; выход — в меню иконки в трее")
                color: AppTheme.textMuted
                font.pixelSize: 10
                wrapMode: Text.Wrap
                visible: root.controller && root.controller.closeToTray
            }

            Row {
                width: parent.width
                height: 26
                spacing: 8

                Text {
                    width: parent.width - 28
                    height: parent.height

                    text: qsTr("Показывать служебные сообщения в плеере")
                    color: AppTheme.textPrimary
                    font.pixelSize: 12

                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }

                Item {
                    width: 20
                    height: 20

                    anchors.verticalCenter: parent.verticalCenter

                    Rectangle {
                        anchors.fill: parent
                        radius: 4

                        color: root.controller && root.controller.showStatusMessages
                            ? AppTheme.accent
                            : AppTheme.panelSecondary

                        border.width: 1
                        border.color: AppTheme.border

                        Text {
                            anchors.centerIn: parent

                            text: root.controller && root.controller.showStatusMessages
                                ? "✓"
                                : ""
                            color: AppTheme.accentOn
                            font.pixelSize: 11
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor

                        onClicked: {
                            if (root.controller) {
                                root.controller.showStatusMessages =
                                    !root.controller.showStatusMessages
                            }
                        }
                    }
                }
            }

            Text {
                width: parent.width

                text: qsTr("Воспроизведение, загрузка и ошибки показываются в нижней панели плеера")
                color: AppTheme.textMuted
                font.pixelSize: 10
                wrapMode: Text.Wrap
            }

            Rectangle {
                width: parent.width
                height: 1
                color: AppTheme.borderSubtle
            }

            SettingsSystemSection {
                width: parent.width

                systemIntegration: root.systemIntegration
            }

            Rectangle {
                width: parent.width
                height: 1
                color: AppTheme.borderSubtle
            }

            SettingsHotkeysSection {
                width: parent.width

                hotkeys: root.hotkeys
            }

            Rectangle {
                width: parent.width
                height: 1
                color: AppTheme.borderSubtle
            }

            SettingsProxySection {
                width: parent.width

                proxy: root.networkProxy
            }

            Rectangle {
                width: parent.width
                height: 1
                color: AppTheme.borderSubtle
            }

            SettingsRemoteSection {
                width: parent.width

                remote: root.webRemote
            }

            Rectangle {
                width: parent.width
                height: 1
                color: AppTheme.borderSubtle
            }

            SettingsQualitySection {
                width: parent.width

                audioQuality: root.controller !== null && root.controller !== undefined &&
                              root.controller.audioQualityController !== undefined
                                  ? root.controller.audioQualityController
                                  : null
            }

            SettingsAudioOutputSection {
                width: parent.width

                playbackSettings: root.playbackSettings
            }

            Rectangle {
                width: parent.width
                height: 1
                color: AppTheme.borderSubtle
            }

            SettingsDownloadsSection {
                width: parent.width

                downloadService: root.controller !== null && root.controller !== undefined &&
                                 root.controller.downloadService !== undefined
                                     ? root.controller.downloadService
                                     : null
            }

            Row {
                width: parent.width
                height: 26
                spacing: 8

                Text {
                    width: parent.width - 28
                    height: parent.height

                    text: qsTr("Треки без цензуры")
                    color: AppTheme.textPrimary
                    font.pixelSize: 12

                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }

                Item {
                    width: 20
                    height: 20

                    anchors.verticalCenter: parent.verticalCenter

                    Rectangle {
                        anchors.fill: parent
                        radius: 4

                        color: root.controller &&
                            root.controller.audioQualityController &&
                            root.controller.audioQualityController.censorBypass
                            ? AppTheme.accent
                            : AppTheme.panelSecondary

                        border.width: 1
                        border.color: AppTheme.border

                        Text {
                            anchors.centerIn: parent

                            text: root.controller &&
                                root.controller.audioQualityController &&
                                root.controller.audioQualityController.censorBypass
                                ? "✓"
                                : ""
                            color: AppTheme.accentOn
                            font.pixelSize: 11
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor

                        onClicked: {
                            if (root.controller &&
                                root.controller.audioQualityController) {
                                root.controller.audioQualityController.setCensorBypass(
                                    !root.controller.audioQualityController.censorBypass)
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

            Row {
                width: parent.width
                height: 26
                spacing: 8

                Text {
                    width: parent.width - 28
                    height: parent.height

                    text: qsTr("Скрывать AI-треки")
                    color: AppTheme.textPrimary
                    font.pixelSize: 12

                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }

                Item {
                    width: 20
                    height: 20

                    anchors.verticalCenter: parent.verticalCenter

                    Rectangle {
                        anchors.fill: parent
                        radius: 4

                        color: root.controller && root.controller.hideAiTracks
                            ? AppTheme.accent
                            : AppTheme.panelSecondary

                        border.width: 1
                        border.color: AppTheme.border

                        Text {
                            anchors.centerIn: parent

                            text: root.controller && root.controller.hideAiTracks
                                ? "✓"
                                : ""
                            color: AppTheme.accentOn
                            font.pixelSize: 11
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor

                        onClicked: {
                            if (root.controller) {
                                root.controller.hideAiTracks = !root.controller.hideAiTracks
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

            Row {
                width: parent.width
                height: 26
                spacing: 8

                Text {
                    width: parent.width - 28
                    height: parent.height

                    text: qsTr("Меньше ИИ в рекомендациях")
                    color: AppTheme.textPrimary
                    font.pixelSize: 12

                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }

                Item {
                    width: 20
                    height: 20

                    anchors.verticalCenter: parent.verticalCenter

                    Rectangle {
                        anchors.fill: parent
                        radius: 4

                        color: root.controller && root.controller.lessAi
                            ? AppTheme.accent
                            : AppTheme.panelSecondary

                        border.width: 1
                        border.color: AppTheme.border

                        Text {
                            anchors.centerIn: parent

                            text: root.controller && root.controller.lessAi
                                ? "✓"
                                : ""
                            color: AppTheme.accentOn
                            font.pixelSize: 11
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor

                        onClicked: {
                            if (root.controller) {
                                root.controller.lessAi = !root.controller.lessAi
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

            Row {
                width: parent.width
                height: 26
                spacing: 8

                Text {
                    width: parent.width - 28
                    height: parent.height

                    text: qsTr("Автодизлайк AI-треков")
                    color: AppTheme.textPrimary
                    font.pixelSize: 12

                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }

                Item {
                    width: 20
                    height: 20

                    anchors.verticalCenter: parent.verticalCenter

                    Rectangle {
                        anchors.fill: parent
                        radius: 4

                        color: root.controller && root.controller.autoDislikeAiTracks
                            ? AppTheme.accent
                            : AppTheme.panelSecondary

                        border.width: 1
                        border.color: AppTheme.border

                        Text {
                            anchors.centerIn: parent

                            text: root.controller && root.controller.autoDislikeAiTracks
                                ? "✓"
                                : ""
                            color: AppTheme.accentOn
                            font.pixelSize: 11
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor

                        onClicked: {
                            if (root.controller) {
                                root.controller.autoDislikeAiTracks =
                                    !root.controller.autoDislikeAiTracks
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

            Row {
                width: parent.width
                height: 26
                spacing: 8

                Text {
                    width: parent.width - 28
                    height: parent.height

                    text: qsTr("Пропускать AI-треки")
                    color: AppTheme.textPrimary
                    font.pixelSize: 12

                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }

                Item {
                    width: 20
                    height: 20

                    anchors.verticalCenter: parent.verticalCenter

                    Rectangle {
                        anchors.fill: parent
                        radius: 4

                        color: root.controller && root.controller.skipAiTracks
                            ? AppTheme.accent
                            : AppTheme.panelSecondary

                        border.width: 1
                        border.color: AppTheme.border

                        Text {
                            anchors.centerIn: parent

                            text: root.controller && root.controller.skipAiTracks
                                ? "✓"
                                : ""
                            color: AppTheme.accentOn
                            font.pixelSize: 11
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor

                        onClicked: {
                            if (root.controller) {
                                root.controller.skipAiTracks =
                                    !root.controller.skipAiTracks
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

            SettingsUpdatesSection {
                width: parent.width

                updateController: root.updateController
                autoCheckEnabled: root.autoUpdateCheck
                updateBadge: root.updateBadge

                onCheckRequested: {
                    if (!root.updateController) {
                        return
                    }

                    root.updateController.checkForUpdates()
                    updateDialog.open()
                }
            }

            Row {
                width: parent.width
                height: 26
                spacing: 8

                Text {
                    width: parent.width - 28
                    height: parent.height

                    text: qsTr("Продолжать воспроизведение при запуске")
                    color: AppTheme.textPrimary
                    font.pixelSize: 12

                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }

                Item {
                    width: 20
                    height: 20

                    anchors.verticalCenter: parent.verticalCenter

                    Rectangle {
                        anchors.fill: parent
                        radius: 4

                        color: root.autoplayOnStartup
                            ? AppTheme.accent
                            : AppTheme.panelSecondary

                        border.width: 1
                        border.color: AppTheme.border

                        Text {
                            anchors.centerIn: parent

                            text: root.autoplayOnStartup ? "✓" : ""
                            color: AppTheme.accentOn
                            font.pixelSize: 11
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor

                        onClicked: {
                            if (root.playbackSettings) {
                                root.playbackSettings.autoplayOnStartup =
                                    !root.autoplayOnStartup
                            }
                        }
                    }
                }
            }

            Text {
                width: parent.width

                text: qsTr("Последний трек, очередь и позиция восстанавливаются всегда; звук включается только с этой настройкой")
                color: AppTheme.textMuted
                font.pixelSize: 10
                wrapMode: Text.Wrap
                maximumLineCount: 2
            }

            Text {
                width: parent.width
                text: qsTr("Перекрёстное затухание")
                color: AppTheme.textSecondary
                font.pixelSize: 11
                font.bold: true

                horizontalAlignment: Text.AlignHCenter
                anchors.topMargin: 6
            }

            Row {
                width: parent.width
                height: 26
                spacing: 8

                Text {
                    width: parent.width - 84
                    height: parent.height

                    text: root.crossfadeSeconds > 0
                        ? root.crossfadeSeconds + qsTr(" с")
                        : qsTr("Выключено")
                    color: AppTheme.textPrimary
                    font.pixelSize: 12

                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }

                Slider {
                    width: 72
                    height: parent.height

                    anchors.verticalCenter: parent.verticalCenter

                    from: 0
                    to: 12
                    stepSize: 1
                    value: root.crossfadeSeconds

                    onMoved: {
                        if (root.playbackSettings) {
                            root.playbackSettings.crossfadeSeconds = Math.round(value)
                        }
                    }
                }
            }

            Text {
                width: parent.width

                text: qsTr("Следующий трек заводится до конца текущего: поток запрашивается заранее, играет с диска или из сети")
                color: AppTheme.textMuted
                font.pixelSize: 10
                wrapMode: Text.Wrap
                maximumLineCount: 2
            }

            Row {
                width: parent.width
                height: 24
                spacing: 8

                Text {
                    width: parent.width - 28
                    height: parent.height

                    text: qsTr("Бесшовный переход")
                    color: AppTheme.textPrimary
                    font.pixelSize: 12

                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }

                Item {
                    width: 20
                    height: 20

                    anchors.verticalCenter: parent.verticalCenter

                    Rectangle {
                        anchors.fill: parent
                        radius: 4

                        color: root.gaplessEnabled ? AppTheme.accent : AppTheme.panelSecondary

                        border.width: 1
                        border.color: AppTheme.border

                        Text {
                            anchors.centerIn: parent

                            text: root.gaplessEnabled ? "✓" : ""
                            color: AppTheme.accentOn
                            font.pixelSize: 11
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor

                        onClicked: {
                            if (root.playbackSettings) {
                                root.playbackSettings.gaplessEnabled = !root.gaplessEnabled
                            }
                        }
                    }
                }
            }

            Text {
                width: parent.width

                text: qsTr("Когда затухание выключено, следующий трек готовится заранее и стартует без паузы на загрузку")
                color: AppTheme.textMuted
                font.pixelSize: 10
                wrapMode: Text.Wrap
                maximumLineCount: 2
            }

            Rectangle {
                width: parent.width
                height: 1
                color: AppTheme.borderSubtle
            }

            SettingsWaveSection {
                width: parent.width

                waveSettings: root.controller !== null && root.controller !== undefined &&
                              root.controller.waveSettingsController !== undefined
                                  ? root.controller.waveSettingsController
                                  : null
                wavePlaying: root.controller !== null && root.controller !== undefined &&
                             root.controller.playbackSourceType === "myWave"

                onRestartRequested: {
                    if (root.controller) {
                        root.controller.loadMyWave()
                    }
                }
            }

            Text {
                width: parent.width
                text: qsTr("Предзагрузка")
                color: AppTheme.textSecondary
                font.pixelSize: 11
                font.bold: true

                horizontalAlignment: Text.AlignHCenter
                anchors.topMargin: 6
            }

            Row {
                width: parent.width
                height: 24
                spacing: 8

                Text {
                    width: parent.width - 28
                    height: parent.height

                    text: qsTr("Скачивать треки заранее")
                    color: AppTheme.textPrimary
                    font.pixelSize: 12

                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }

                Item {
                    width: 20
                    height: 20

                    anchors.verticalCenter: parent.verticalCenter

                    Rectangle {
                        anchors.fill: parent
                        radius: 4

                        color: root.preloadEnabled ? AppTheme.accent : AppTheme.panelSecondary

                        border.width: 1
                        border.color: AppTheme.border

                        Text {
                            anchors.centerIn: parent

                            text: root.preloadEnabled ? "✓" : ""
                            color: AppTheme.accentOn
                            font.pixelSize: 11
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor

                        onClicked: {
                            if (root.preloadController) {
                                root.preloadController.enabled = !root.preloadEnabled
                            }
                        }
                    }
                }
            }

            Text {
                width: parent.width

                text: root.preloadEnabled
                    ? [root.preloadReady, root.cacheUsage].filter(function(part) {
                        return part.length > 0
                    }).join(" · ")
                    : "Кэш скачанных треков не пополняется"

                color: AppTheme.textMuted
                font.pixelSize: 11
                wrapMode: Text.Wrap
                elide: Text.ElideRight
                maximumLineCount: 2
            }

            Row {
                visible: root.preloadController !== null && root.preloadEnabled

                width: parent.width
                height: 26
                spacing: 8

                Text {
                    width: parent.width - 140
                    height: parent.height

                    text: qsTr("Свободно на диске оставлять")
                    color: AppTheme.textPrimary
                    font.pixelSize: 12

                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }

                Rectangle {
                    width: 132
                    height: 24
                    radius: 6

                    anchors.verticalCenter: parent.verticalCenter

                    color: reserveArea.containsMouse
                        ? AppTheme.panelActive
                        : AppTheme.panelSecondary

                    border.width: 1
                    border.color: AppTheme.borderSubtle

                    Text {
                        anchors.centerIn: parent
                        text: root.cacheReserveLabel()
                        color: AppTheme.textPrimary
                        font.pixelSize: 12
                    }

                    MouseArea {
                        id: reserveArea

                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor

                        onClicked: {
                            if (root.preloadController) {
                                root.preloadController.reserveMb = root.nextCacheReserveMb()
                            }
                        }
                    }
                }
            }

            Rectangle {
                width: parent.width
                height: 30
                radius: 8

                visible: root.preloadController !== null && root.preloadController.usedMb > 0

                color: clearCacheArea.containsMouse ? AppTheme.panelActive : AppTheme.panelSecondary

                border.width: 1
                border.color: AppTheme.borderSubtle

                Text {
                    anchors.centerIn: parent

                    text: qsTr("Очистить кэш")
                    color: clearCacheArea.containsMouse ? AppTheme.accent : AppTheme.textPrimary
                    font.pixelSize: 12
                }

                MouseArea {
                    id: clearCacheArea

                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor

                    onClicked: {
                        if (root.preloadController) {
                            root.preloadController.clearCache()
                        }
                    }
                }
            }

            Rectangle {
                width: parent.width
                height: 1
                color: AppTheme.borderSubtle
            }

            Rectangle {
                width: parent.width
                height: 30
                radius: 8

                color: crashArea.containsMouse ? AppTheme.panelActive : AppTheme.panelSecondary

                border.width: 1
                border.color: AppTheme.borderSubtle

                Text {
                    anchors.centerIn: parent

                    text: root.crashReportLabel
                    color: crashArea.containsMouse ? AppTheme.accent : AppTheme.textPrimary
                    font.pixelSize: 12
                }

                MouseArea {
                    id: crashArea

                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor

                    onClicked: {
                        root.crashReportsRequested()
                    }
                }
            }

            Rectangle {
                width: parent.width
                height: 34
                radius: 8

                color: logoutArea.containsMouse ? AppTheme.panelActive : AppTheme.panelSecondary

                border.width: 1
                border.color: AppTheme.borderSubtle

                Text {
                    anchors.centerIn: parent

                    text: qsTr("Выйти из аккаунта")
                    color: logoutArea.containsMouse ? AppTheme.error : AppTheme.textPrimary
                    font.pixelSize: 13
                    font.weight: Font.Medium
                }

                MouseArea {
                    id: logoutArea

                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor

                    onClicked: {
                        if (root.authController) {
                            root.authController.logout()
                        }
                    }
                }
            }
        }
    }

    UpdateDialog {
        id: updateDialog

        controller: root.controller

        visible: false
    }
}