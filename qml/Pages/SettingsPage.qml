import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import YaMusic 1.0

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

    readonly property string uiLanguage:
        root.controller !== null && root.controller !== undefined &&
        root.controller.uiLanguage !== undefined
            ? root.controller.uiLanguage
            : "ru"

    readonly property var networkProxy:
        root.controller !== null && root.controller !== undefined &&
        root.controller.networkProxyController !== undefined
            ? root.controller.networkProxyController
            : null

    readonly property var waveSettings:
        root.controller !== null && root.controller !== undefined &&
        root.controller.waveSettingsController !== undefined
            ? root.controller.waveSettingsController
            : null

    readonly property bool waveIsPlaying:
        root.controller !== null && root.controller !== undefined &&
        root.controller.playbackSourceType === "myWave"

    // Подпись текущего значения и следующее значение при клике по плашке:
    // списки вариантов приходят из контроллера.
    function waveOptionLabel(options, value) {
        if (!options) {
            return ""
        }

        for (let i = 0; i < options.length; ++i) {
            if (options[i].value === value) {
                return options[i].name
            }
        }

        return ""
    }

    function nextWaveOption(options, value) {
        if (!options || options.length === 0) {
            return value
        }

        for (let i = 0; i < options.length; ++i) {
            if (options[i].value === value) {
                return options[(i + 1) % options.length].value
            }
        }

        return options[0].value
    }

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

            Row {
                width: parent.width
                height: 30
                spacing: 8

                Text {
                    text: qsTr("Тёмная тема")
                    color: AppTheme.textPrimary
                    font.pixelSize: 13

                    anchors.verticalCenter: parent.verticalCenter
                }

                Item {
                    width: 20
                    height: 20

                    anchors.verticalCenter: parent.verticalCenter

                    Rectangle {
                        anchors.fill: parent
                        radius: 4

                        color: AppTheme.dark ? AppTheme.accent : AppTheme.panelSecondary

                        border.width: 1
                        border.color: AppTheme.border

                        Text {
                            anchors.centerIn: parent

                            text: AppTheme.dark ? "✓" : ""
                            color: AppTheme.accentOn
                            font.pixelSize: 12
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor

                            onClicked: {
                                if (root.controller) {
                                    root.controller.themeController.setDarkTheme(!AppTheme.dark)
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

            Rectangle {
                width: parent.width
                height: 1
                color: AppTheme.borderSubtle
            }

            Text {
                width: parent.width
                text: qsTr("Прокси")
                color: AppTheme.textSecondary
                font.pixelSize: 11
                font.bold: true
            }

            Text {
                width: parent.width

                text: qsTr("Через прокси идут все сетевые запросы приложения: учётная запись, каталог, обложки, обновления. Изменения применяются сразу.")
                color: AppTheme.textMuted
                font.pixelSize: 10
                wrapMode: Text.Wrap
            }

            Row {
                width: parent.width
                spacing: 8

                Repeater {
                    model: [
                        { key: "system", title: qsTr("Системный") },
                        { key: "direct", title: qsTr("Напрямую") },
                        { key: "manual", title: qsTr("Вручную") }
                    ]

                    delegate: Rectangle {
                        required property var modelData

                        width: modeLabel.implicitWidth + 24
                        height: 26
                        radius: 6

                        readonly property bool selected:
                            root.networkProxy !== null &&
                            root.networkProxy.mode === modelData.key

                        color: selected
                               ? AppTheme.accent
                               : (modeMouse.containsMouse ? AppTheme.panelHover : AppTheme.panelSecondary)

                        border.width: 1
                        border.color: AppTheme.borderSubtle

                        Text {
                            id: modeLabel

                            anchors.centerIn: parent

                            text: modelData.title
                            color: parent.selected ? AppTheme.accentOn : AppTheme.textPrimary
                            font.pixelSize: 12
                        }

                        MouseArea {
                            id: modeMouse

                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor

                            onClicked: {
                                if (root.networkProxy) {
                                    root.networkProxy.setMode(modelData.key)
                                }
                            }
                        }
                    }
                }
            }

            Column {
                width: parent.width
                spacing: 8

                visible: root.networkProxy !== null && root.networkProxy.mode === "manual"

                Row {
                    width: parent.width
                    spacing: 8

                    Repeater {
                        model: [
                            { key: "http", title: "HTTP" },
                            { key: "socks5", title: "SOCKS5" }
                        ]

                        delegate: Rectangle {
                            required property var modelData

                            width: typeLabel.implicitWidth + 24
                            height: 26
                            radius: 6

                            readonly property bool selected:
                                root.networkProxy !== null &&
                                root.networkProxy.type === modelData.key

                            color: selected
                                   ? AppTheme.accent
                                   : (typeMouse.containsMouse ? AppTheme.panelHover : AppTheme.panelSecondary)

                            border.width: 1
                            border.color: AppTheme.borderSubtle

                            Text {
                                id: typeLabel

                                anchors.centerIn: parent

                                text: modelData.title
                                color: parent.selected ? AppTheme.accentOn : AppTheme.textPrimary
                                font.pixelSize: 12
                            }

                            MouseArea {
                                id: typeMouse

                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor

                                onClicked: {
                                    if (root.networkProxy) {
                                        root.networkProxy.setType(modelData.key)
                                    }
                                }
                            }
                        }
                    }
                }

                Row {
                    width: parent.width
                    height: 30
                    spacing: 8

                    Text {
                        width: 140
                        height: parent.height

                        text: qsTr("Адрес")
                        color: AppTheme.textPrimary
                        font.pixelSize: 12

                        verticalAlignment: Text.AlignVCenter
                    }

                    TextField {
                        width: parent.width - 148

                        text: root.networkProxy ? root.networkProxy.host : ""
                        placeholderText: qsTr("proxy.example.com")
                        selectByMouse: true

                        onTextEdited: if (root.networkProxy) {
                            root.networkProxy.setHost(text)
                        }
                    }
                }

                Row {
                    width: parent.width
                    height: 30
                    spacing: 8

                    Text {
                        width: 140
                        height: parent.height

                        text: qsTr("Порт")
                        color: AppTheme.textPrimary
                        font.pixelSize: 12

                        verticalAlignment: Text.AlignVCenter
                    }

                    TextField {
                        width: 100

                        text: root.networkProxy ? root.networkProxy.port : ""

                        inputMethodHints: Qt.ImhDigitsOnly
                        validator: IntValidator { bottom: 1; top: 65535 }

                        onTextEdited: if (root.networkProxy && text.length > 0) {
                            root.networkProxy.setPort(parseInt(text))
                        }
                    }
                }

                Row {
                    width: parent.width
                    height: 30
                    spacing: 8

                    Text {
                        width: 140
                        height: parent.height

                        text: qsTr("Пользователь")
                        color: AppTheme.textPrimary
                        font.pixelSize: 12

                        verticalAlignment: Text.AlignVCenter
                    }

                    TextField {
                        width: parent.width - 148

                        text: root.networkProxy ? root.networkProxy.user : ""
                        selectByMouse: true

                        onTextEdited: if (root.networkProxy) {
                            root.networkProxy.setUser(text)
                        }
                    }
                }

                Row {
                    width: parent.width
                    height: 30
                    spacing: 8

                    Text {
                        width: 140
                        height: parent.height

                        text: qsTr("Пароль")
                        color: AppTheme.textPrimary
                        font.pixelSize: 12

                        verticalAlignment: Text.AlignVCenter
                    }

                    TextField {
                        width: parent.width - 148

                        text: root.networkProxy ? root.networkProxy.password : ""
                        echoMode: TextInput.Password
                        selectByMouse: true

                        onTextEdited: if (root.networkProxy) {
                            root.networkProxy.setPassword(text)
                        }
                    }
                }
            }

            Text {
                width: parent.width
                text: qsTr("Качество аудио")
                color: AppTheme.textSecondary
                font.pixelSize: 11
                font.bold: true

                horizontalAlignment: Text.AlignHCenter
                anchors.topMargin: 6
            }

            Repeater {
                model: [
                    { key: "low", title: qsTr("Низкое") },
                    { key: "normal", title: qsTr("Среднее") },
                    { key: "high", title: qsTr("Высокое") },
                    { key: "lossless", title: "Lossless" }
                ]

                delegate: Row {
                    id: qualityRow

                    required property var modelData

                    width: parent.width
                    height: 24
                    spacing: 8

                    function isCurrent() {
                        return root.controller &&
                            root.controller.audioQualityController &&
                            root.controller.audioQualityController.quality === modelData.key
                    }

                    Text {
                        width: parent.width - 28
                        height: parent.height

                        text: modelData.title
                        color: AppTheme.textPrimary
                        font.pixelSize: 12

                        verticalAlignment: Text.AlignVCenter
                    }

                    Item {
                        width: 20
                        height: 20

                        anchors.verticalCenter: parent.verticalCenter

                        Rectangle {
                            anchors.fill: parent
                            radius: width / 2

                            color: qualityRow.isCurrent()
                                ? AppTheme.accent
                                : AppTheme.panelSecondary

                            border.width: 1
                            border.color: AppTheme.border

                            Text {
                                anchors.centerIn: parent

                                text: qualityRow.isCurrent() ? "✓" : ""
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
                                    root.controller.audioQualityController.setQuality(
                                        modelData.key)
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

            Text {
                width: parent.width
                text: qsTr("Обновления")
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

                    text: qsTr("Проверять при запуске")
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

                        color: root.autoUpdateCheck ? AppTheme.accent : AppTheme.panelSecondary

                        border.width: 1
                        border.color: AppTheme.border

                        Text {
                            anchors.centerIn: parent

                            text: root.autoUpdateCheck ? "✓" : ""
                            color: AppTheme.accentOn
                            font.pixelSize: 11
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor

                        onClicked: {
                            if (root.updateController) {
                                root.updateController.autoCheckEnabled = !root.autoUpdateCheck
                            }
                        }
                    }
                }
            }

            Rectangle {
                width: parent.width
                height: 34
                radius: 8

                color: updateArea.containsMouse ? AppTheme.panelActive : AppTheme.panelSecondary

                border.width: 1
                border.color: AppTheme.borderSubtle

                Text {
                    anchors.centerIn: parent

                    text: root.updateBadge.length > 0
                        ? root.updateBadge
                        : qsTr("Проверить обновления")
                    color: updateArea.containsMouse ? AppTheme.accent : AppTheme.textPrimary
                    font.pixelSize: 13
                    font.weight: Font.Medium
                }

                MouseArea {
                    id: updateArea

                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor

                    onClicked: {
                        if (!root.updateController) {
                            return
                        }

                        root.updateController.checkForUpdates()
                        updateDialog.open()
                    }
                }
            }

            Rectangle {
                width: parent.width
                height: 1
                color: AppTheme.borderSubtle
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

            Text {
                width: parent.width
                text: qsTr("Моя волна")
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
                    width: parent.width - 140
                    height: parent.height

                    text: qsTr("Язык")
                    color: AppTheme.textPrimary
                    font.pixelSize: 12

                    verticalAlignment: Text.AlignVCenter
                }

                Rectangle {
                    width: 132
                    height: 24
                    radius: 6

                    anchors.verticalCenter: parent.verticalCenter

                    color: languageArea.containsMouse ? AppTheme.panelActive : AppTheme.panelSecondary

                    border.width: 1
                    border.color: AppTheme.borderSubtle

                    Text {
                        anchors.centerIn: parent

                        text: root.waveSettings
                            ? root.waveOptionLabel(root.waveSettings.languageOptions,
                                                   root.waveSettings.language)
                            : ""
                        color: AppTheme.textPrimary
                        font.pixelSize: 12
                    }

                    MouseArea {
                        id: languageArea

                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor

                        onClicked: {
                            if (!root.waveSettings) {
                                return
                            }

                            root.waveSettings.language =
                                root.nextWaveOption(root.waveSettings.languageOptions,
                                                    root.waveSettings.language)
                        }
                    }
                }
            }

            Row {
                width: parent.width
                height: 26
                spacing: 8

                Text {
                    width: parent.width - 140
                    height: parent.height

                    text: qsTr("Характер")
                    color: AppTheme.textPrimary
                    font.pixelSize: 12

                    verticalAlignment: Text.AlignVCenter
                }

                Rectangle {
                    width: 132
                    height: 24
                    radius: 6

                    anchors.verticalCenter: parent.verticalCenter

                    color: diversityArea.containsMouse ? AppTheme.panelActive : AppTheme.panelSecondary

                    border.width: 1
                    border.color: AppTheme.borderSubtle

                    Text {
                        anchors.centerIn: parent

                        text: root.waveSettings
                            ? root.waveOptionLabel(root.waveSettings.diversityOptions,
                                                   root.waveSettings.diversity)
                            : ""
                        color: AppTheme.textPrimary
                        font.pixelSize: 12
                    }

                    MouseArea {
                        id: diversityArea

                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor

                        onClicked: {
                            if (!root.waveSettings) {
                                return
                            }

                            root.waveSettings.diversity =
                                root.nextWaveOption(root.waveSettings.diversityOptions,
                                                    root.waveSettings.diversity)
                        }
                    }
                }
            }

            Row {
                width: parent.width
                height: 26
                spacing: 8

                Text {
                    width: parent.width - 140
                    height: parent.height

                    text: qsTr("Настроение")
                    color: AppTheme.textPrimary
                    font.pixelSize: 12

                    verticalAlignment: Text.AlignVCenter
                }

                Rectangle {
                    width: 132
                    height: 24
                    radius: 6

                    anchors.verticalCenter: parent.verticalCenter

                    color: moodEnergyArea.containsMouse ? AppTheme.panelActive : AppTheme.panelSecondary

                    border.width: 1
                    border.color: AppTheme.borderSubtle

                    Text {
                        anchors.centerIn: parent

                        text: root.waveSettings
                            ? root.waveOptionLabel(root.waveSettings.moodEnergyOptions,
                                                   root.waveSettings.moodEnergy)
                            : ""
                        color: AppTheme.textPrimary
                        font.pixelSize: 12
                    }

                    MouseArea {
                        id: moodEnergyArea

                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor

                        onClicked: {
                            if (!root.waveSettings) {
                                return
                            }

                            root.waveSettings.moodEnergy =
                                root.nextWaveOption(root.waveSettings.moodEnergyOptions,
                                                    root.waveSettings.moodEnergy)
                        }
                    }
                }
            }

            Text {
                width: parent.width

                text: qsTr("Настройки применятся при следующем запуске «Моей волны»")
                color: AppTheme.textMuted
                font.pixelSize: 10
                wrapMode: Text.Wrap
                maximumLineCount: 2
            }

            Rectangle {
                width: parent.width
                height: 30
                radius: 8
                visible: root.waveIsPlaying

                color: restartWaveArea.containsMouse ? AppTheme.panelActive : AppTheme.panelSecondary

                border.width: 1
                border.color: AppTheme.borderSubtle

                Text {
                    anchors.centerIn: parent

                    text: qsTr("Перезапустить «Мою волну» с новыми настройками")
                    color: restartWaveArea.containsMouse ? AppTheme.accent : AppTheme.textPrimary
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }

                MouseArea {
                    id: restartWaveArea

                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor

                    onClicked: {
                        if (root.controller) {
                            root.controller.loadMyWave()
                        }
                    }
                }
            }

            Rectangle {
                width: parent.width
                height: 1
                color: AppTheme.borderSubtle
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