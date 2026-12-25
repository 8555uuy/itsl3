import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

Item {
    id: root
    property var theme
    property var repository
    property string selectedVersion
    property string logText: ""
    signal versionSelected(string id)
    signal navigateRequested(string pageId)

    readonly property bool hasInstances: repository.installed.length > 0
    readonly property string currentId: selectedVersion.length > 0 ? selectedVersion : (hasInstances ? repository.installed[0].id : "")
    readonly property string currentIcon: {
        const items = repository.installed || []
        for (let i = 0; i < items.length; ++i) {
            if (items[i].id === currentId) return items[i].icon
        }
        return "qrc:/assets/blocks/grass.png"
    }
    readonly property var announcement: backend.announcements.length > 0 ? backend.announcements[0] : ({})

    function announcementColor(level) {
        if (level === "important" || level === "warning") return theme.warning
        if (level === "success") return theme.success
        return theme.accent
    }

    function announcementBadgeTone(level) {
        if (level === "important" || level === "warning") return "amber"
        if (level === "success") return "green"
        return "accent"
    }

    function announcementLabel(level) {
        if (level === "important") return "重要"
        if (level === "warning") return "注意"
        return "公告"
    }

    function typeLabel(type) {
        if (type === "release") return "正式版"
        if (type === "snapshot") return "快照"
        if (type === "old_alpha") return "远古版"
        return type || "未知"
    }

    function currentTypeLabel() {
        for (let i = 0; i < repository.installed.length; ++i) {
            if (repository.installed[i].id === currentId) return typeLabel(repository.installed[i].type)
        }
        return ""
    }

    function refreshLog() {
        logText = backend.readLatestLog()
    }

    function ensureSelection() {
        if (!hasInstances) return
        let found = false
        for (let i = 0; i < repository.installed.length; ++i) {
            if (repository.installed[i].id === selectedVersion) found = true
        }
        if (!found) versionSelected(repository.installed[0].id)
    }

    function launchInfo() {
        if (!currentId.length) return "尚未安装游戏版本"
        const major = backend.recommendedJava(currentId)
        return "推荐 Java " + major + " · 内存 " + backend.setting("launch/memoryMb", 4096) + " MB"
    }

    Component.onCompleted: {
        ensureSelection()
        refreshLog()
    }

    Connections {
        target: root.repository
        function onInstalledChanged() { root.ensureSelection() }
        function onBusyChanged() { root.refreshLog() }
    }

    Connections {
        target: backend
        function onAccountsChanged() {
            const idx = accountCombo.model.findIndex(function(a) { return a.id === backend.currentAccountId })
            accountCombo.currentIndex = idx
        }
        function onStatusChanged() { root.refreshLog() }
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 28
        anchors.rightMargin: 28
        anchors.topMargin: 2
        anchors.bottomMargin: 20
        spacing: 18

        // 左列：启动面板（次大）+ 最近日志（填充剩余高度，不再留空档）
        ColumnLayout {
            Layout.preferredWidth: 328
            Layout.minimumWidth: 328
            Layout.maximumWidth: 328
            Layout.fillHeight: true
            spacing: 18

            AppCard {
                Layout.fillWidth: true
                palette: root.theme
                padding: 20

                ColumnLayout {
                    Layout.maximumWidth: 100000
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    spacing: 0

                    // 当前实例摘要
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 13
                        Rectangle {
                            implicitWidth: 48
                            implicitHeight: 48
                            Layout.preferredWidth: 48
                            Layout.preferredHeight: 48
                            radius: 10
                            color: root.theme.surfaceAlt
                            Image {
                                anchors.centerIn: parent
                                width: 34
                                height: 34
                                source: root.currentIcon.length > 0 ? root.currentIcon : "qrc:/assets/blocks/grass.png"
                                sourceSize.width: 64
                                sourceSize.height: 64
                                fillMode: Image.PreserveAspectFit
                                smooth: false
                            }
                        }
                        ColumnLayout {
                            Layout.maximumWidth: 100000
                            Layout.fillWidth: true
                            spacing: 3
                            Text {
                                text: root.currentId.length > 0 ? root.currentId : "尚未安装版本"
                                color: root.theme.text
                                font.pixelSize: 17
                                font.weight: Font.Bold
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            Text {
                                text: root.currentId.length > 0
                                      ? root.currentTypeLabel() + " · " + root.launchInfo()
                                      : "前往下载中心安装一个版本"
                                color: root.theme.mutedText
                                font.pixelSize: 12
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                        }
                    }

                    Text {
                        text: "账号"
                        color: root.theme.secondaryText
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        Layout.topMargin: 20
                        Layout.bottomMargin: 6
                    }
                    AppComboBox {
                        id: accountCombo
                        palette: root.theme
                        Layout.fillWidth: true
                        model: backend.accounts
                        textRole: "name"
                        enabled: count > 0
                        displayText: count > 0
                                     ? (currentIndex >= 0 ? currentText : "请选择账号")
                                     : "尚未创建账号"
                        onActivated: backend.selectAccount(model[index].id)
                        Component.onCompleted: {
                            const idx = model.findIndex(function(a) { return a.id === backend.currentAccountId })
                            if (idx >= 0) currentIndex = idx
                        }
                    }

                    Text {
                        text: "游戏实例"
                        color: root.theme.secondaryText
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        Layout.topMargin: 14
                        Layout.bottomMargin: 6
                    }
                    AppComboBox {
                        id: instanceCombo
                        palette: root.theme
                        Layout.fillWidth: true
                        model: root.repository.installed
                        textRole: "id"
                        enabled: count > 0
                        displayText: count > 0
                                     ? (currentIndex >= 0 ? model[currentIndex].id : root.currentId)
                                     : "尚未安装版本"
                        onActivated: root.versionSelected(model[index].id)
                        Component.onCompleted: {
                            const idx = model.findIndex(function(v) { return v.id === root.selectedVersion })
                            if (idx >= 0) currentIndex = idx
                            else if (count > 0) currentIndex = 0
                        }
                        Connections {
                            target: root
                            function onSelectedVersionChanged() {
                                const idx = instanceCombo.model.findIndex(function(v) { return v.id === root.selectedVersion })
                                if (idx >= 0) instanceCombo.currentIndex = idx
                            }
                        }
                    }

                    AppButton {
                        Layout.fillWidth: true
                        Layout.topMargin: 20
                        palette: root.theme
                        variant: "primary"
                        large: true
                        iconName: "play"
                        text: "启动游戏"
                        enabled: root.currentId.length > 0 && !root.repository.busy
                        onClicked: backend.launch(root.currentId)
                    }

                    // 后台下载任务
                    Rectangle {
                        visible: root.repository.busy
                        Layout.fillWidth: true
                        Layout.topMargin: 16
                        implicitHeight: taskContent.implicitHeight + 22
                        radius: 10
                        color: root.theme.field

                        ColumnLayout {
                            id: taskContent
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 11
                            spacing: 7

                            RowLayout {
                                Layout.fillWidth: true
                                Layout.maximumWidth: 100000
                                spacing: 8
                                Text {
                                    text: root.repository.status
                                    color: root.theme.text
                                    font.pixelSize: 12
                                    font.weight: Font.Medium
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                                Text {
                                    text: root.repository.progress + "%"
                                    color: root.theme.accentText
                                    font.pixelSize: 12
                                    font.weight: Font.DemiBold
                                }
                            }
                            AppProgress {
                                palette: root.theme
                                Layout.fillWidth: true
                                value: root.repository.progress
                                running: root.repository.busy
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                Layout.maximumWidth: 100000
                                spacing: 8
                                Text {
                                    text: root.repository.speed
                                    color: root.theme.mutedText
                                    font.pixelSize: 12
                                }
                                Item { Layout.fillWidth: true }
                                AppButton {
                                    palette: root.theme
                                    compact: true
                                    text: "取消"
                                    variant: "danger"
                                    onClicked: root.repository.cancel()
                                }
                            }
                        }
                    }
                }
            }

            // 最近日志（辅助信息，填充左列剩余高度）
            AppCard {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 150
                palette: root.theme
                padding: 16

                ColumnLayout {
                    Layout.maximumWidth: 100000
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Icon { name: "terminal"; size: 16; color: root.theme.mutedText }
                        Text {
                            text: "最近日志"
                            color: root.theme.text
                            font.pixelSize: 14
                            font.weight: Font.Bold
                            Layout.fillWidth: true
                        }
                        AppButton {
                            palette: root.theme
                            compact: true
                            variant: "ghost"
                            iconName: "refresh"
                            onClicked: root.refreshLog()
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: 9
                        color: root.theme.field
                        clip: true

                        Flickable {
                            id: logFlick
                            anchors.fill: parent
                            clip: true
                            contentWidth: width
                            contentHeight: logView.height + 18
                            boundsBehavior: Flickable.StopAtBounds
                            ScrollIndicator.vertical: ScrollIndicator { }

                            TextEdit {
                                id: logView
                                x: 10
                                y: 9
                                width: logFlick.width - 20
                                height: contentHeight
                                readOnly: true
                                selectByMouse: true
                                textFormat: TextEdit.PlainText
                                wrapMode: TextEdit.WrapAnywhere
                                text: root.logText.length > 0
                                      ? root.logText
                                      : "暂无启动日志。\n启动游戏后，最新日志会显示在这里。"
                                color: root.logText.length > 0 ? root.theme.secondaryText : root.theme.mutedText
                                font.family: root.theme.monoFamily
                                font.pixelSize: 12
                                selectionColor: root.theme.accentSoft
                                selectedTextColor: root.theme.text
                            }
                        }
                    }
                }
            }
        }

        // 右列：已安装实例（最大、核心区域）
        AppCard {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.maximumWidth: 100000
            palette: root.theme
            padding: 16

            ColumnLayout {
                Layout.maximumWidth: 100000
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                spacing: 12

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    Text {
                        text: "已安装实例"
                        color: root.theme.text
                        font.pixelSize: 16
                        font.weight: Font.Bold
                    }
                    Badge {
                        palette: root.theme
                        text: String(root.repository.installed.length)
                        tone: "neutral"
                    }
                    Item { Layout.fillWidth: true }
                    AppButton {
                        palette: root.theme
                        compact: true
                        variant: "ghost"
                        iconName: "refresh"
                        text: "刷新"
                        onClicked: {
                            root.repository.refreshInstalled()
                            root.refreshLog()
                        }
                    }
                    AppButton {
                        palette: root.theme
                        compact: true
                        variant: "secondary"
                        iconName: "download"
                        text: "下载新版本"
                        onClicked: root.navigateRequested("downloads")
                    }
                }

                Rectangle {
                    id: announcementBanner
                    visible: backend.announcements.length > 0
                    Layout.fillWidth: true
                    implicitHeight: bannerRow.implicitHeight + 22
                    radius: 10
                    color: root.theme.dark
                           ? Qt.alpha(root.announcementColor(root.announcement.level), 0.14)
                           : Qt.alpha(root.announcementColor(root.announcement.level), 0.075)
                    border.width: 1
                    border.color: Qt.alpha(root.announcementColor(root.announcement.level), 0.3)
                    clip: true

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: backend.showAnnouncements()
                    }

                    RowLayout {
                        id: bannerRow
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 11
                        spacing: 11

                        Rectangle {
                            implicitWidth: 32
                            implicitHeight: 32
                            Layout.preferredWidth: 32
                            Layout.preferredHeight: 32
                            Layout.alignment: Qt.AlignTop
                            radius: 9
                            color: Qt.alpha(root.announcementColor(root.announcement.level), 0.16)
                            Icon {
                                anchors.centerIn: parent
                                name: (root.announcement.level === "important" || root.announcement.level === "warning")
                                      ? "circleAlert" : "message"
                                size: 16
                                color: root.announcementColor(root.announcement.level)
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.maximumWidth: 100000
                            spacing: 3

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 7
                                Badge {
                                    palette: root.theme
                                    text: root.announcementLabel(root.announcement.level)
                                    tone: root.announcementBadgeTone(root.announcement.level)
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: root.announcement.title || ""
                                    color: root.theme.text
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                }
                                Text {
                                    // 不用 visible 切换：容器由不可见变可见时，RowLayout 不会重排后加入的子项
                                    text: root.announcement.date || ""
                                    color: root.theme.mutedText
                                    font.pixelSize: 12
                                }
                            }
                            Text {
                                Layout.fillWidth: true
                                visible: (root.announcement.content || "").length > 0
                                text: root.announcement.content || ""
                                color: root.theme.secondaryText
                                font.pixelSize: 12
                                wrapMode: Text.Wrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                                lineHeight: 1.3
                            }
                            RowLayout {
                                visible: (root.announcement.link || "").length > 0 || backend.announcements.length > 1
                                spacing: 6
                                Layout.topMargin: 1
                                AppButton {
                                    visible: (root.announcement.link || "").length > 0
                                    palette: root.theme
                                    compact: true
                                    variant: "ghost"
                                    iconName: "external"
                                    text: root.announcement.linkText || "查看详情"
                                    onClicked: backend.openUrl(root.announcement.link)
                                }
                                Text {
                                    visible: backend.announcements.length > 1
                                    text: "还有 " + (backend.announcements.length - 1) + " 条公告"
                                    color: root.theme.mutedText
                                    font.pixelSize: 12
                                }
                            }
                        }
                        AppButton {
                            palette: root.theme
                            compact: true
                            variant: "ghost"
                            iconName: "close"
                            Layout.alignment: Qt.AlignTop
                            onClicked: backend.hideAnnouncement(root.announcement.id || "")
                        }
                    }
                }

                ListView {
                    id: instanceList
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 4
                    model: root.repository.installed

                    delegate: Rectangle {
                        id: row
                        required property var modelData
                        width: ListView.view.width
                        height: 60
                        radius: 10
                        color: root.currentId === modelData.id
                               ? root.theme.accentSoft
                               : (rowHover.hovered ? root.theme.surfaceAlt : "transparent")
                        Behavior on color { ColorAnimation { duration: root.theme.reduceMotion ? 0 : 110 } }
                        HoverHandler { id: rowHover }

                        MouseArea {
                            anchors.fill: parent
                            onClicked: root.versionSelected(modelData.id)
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 8
                            spacing: 13

                            Rectangle {
                                implicitWidth: 40
                                implicitHeight: 40
                                Layout.preferredWidth: 40
                                Layout.preferredHeight: 40
                                radius: 9
                                color: root.theme.surface
                                border.width: 1
                                border.color: root.theme.border
                                Image {
                                    anchors.centerIn: parent
                                    width: 28
                                    height: 28
                                    source: modelData.icon && modelData.icon.length > 0 ? modelData.icon : "qrc:/assets/blocks/grass.png"
                                    sourceSize.width: 64
                                    sourceSize.height: 64
                                    fillMode: Image.PreserveAspectFit
                                    smooth: false
                                }
                            }

                            ColumnLayout {
                                Layout.maximumWidth: 100000
                                Layout.fillWidth: true
                                spacing: 2
                                Text {
                                    text: modelData.name || modelData.id
                                    color: root.theme.text
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                                Text {
                                    text: root.typeLabel(modelData.type)
                                          + (modelData.inheritsFrom ? " · 继承 " + modelData.inheritsFrom : "")
                                    color: root.theme.mutedText
                                    font.pixelSize: 12
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                            }

                            Badge {
                                visible: backend.runningInstanceIds.indexOf(modelData.id) >= 0
                                palette: root.theme
                                text: "运行中"
                                tone: "green"
                            }
                            AppButton {
                                palette: root.theme
                                compact: true
                                variant: backend.runningInstanceIds.indexOf(modelData.id) >= 0 ? "secondary" : "ghost"
                                iconName: backend.runningInstanceIds.indexOf(modelData.id) >= 0 ? "square" : "play"
                                text: backend.runningInstanceIds.indexOf(modelData.id) >= 0 ? "终止" : "启动"
                                enabled: !root.repository.busy
                                onClicked: {
                                    root.versionSelected(modelData.id)
                                    if (backend.runningInstanceIds.indexOf(modelData.id) >= 0) backend.terminateInstance(modelData.id)
                                    else backend.launch(modelData.id)
                                }
                            }
                        }
                    }

                    Column {
                        anchors.centerIn: parent
                        visible: instanceList.count === 0
                        spacing: 10
                        Rectangle {
                            width: 60
                            height: 60
                            radius: 12
                            color: root.theme.surfaceAlt
                            anchors.horizontalCenter: parent.horizontalCenter
                            Icon { anchors.centerIn: parent; name: "package"; size: 28; color: root.theme.mutedText }
                        }
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: "还没有安装任何版本"
                            color: root.theme.text
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                        }
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: "到下载中心选择一个版本即可安装"
                            color: root.theme.mutedText
                            font.pixelSize: 13
                        }
                        AppButton {
                            anchors.horizontalCenter: parent.horizontalCenter
                            palette: root.theme
                            variant: "secondary"
                            iconName: "download"
                            text: "前往下载中心"
                            onClicked: root.navigateRequested("downloads")
                        }
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: "点击实例即可设为当前启动目标；版本隔离让每个实例拥有独立的存档、Mod 与配置目录。"
                    color: root.theme.mutedText
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }
            }
        }
    }
}
