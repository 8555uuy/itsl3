import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import "components"
import "pages"

ApplicationWindow {
    id: window
    visible: true
    // 无边框窗口：去掉系统标题栏，窗口控制按钮自绘在右上角
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"
    width: 1200
    height: 780
    minimumWidth: 1000
    minimumHeight: 660
    title: "itsl3 · 我的世界启动器"
    property string selectedVersion: ""
    // 字符串页面路由：内置页用固定 id，插件声明式页面用 "pui:<id>"
    property string currentPageId: "home"
    property var lastCrashReport: ({})
    property bool closing: false
    property bool allowClose: false
    readonly property bool maximized: visibility === Window.Maximized

    function toggleMaximize() {
        if (visibility === Window.Maximized || visibility === Window.FullScreen) showNormal()
        else showMaximized()
    }

    function beginClose() {
        if (closing) return
        closing = true
        const point = closeButton.mapToItem(window.contentItem, closeButton.width / 2, closeButton.height / 2)
        shatter.play(point)
    }

    onClosing: function(close) {
        if (allowClose) return
        close.accepted = false
        if (!closing) beginClose()
    }

    function levelTone(level) {
        if (level === "important" || level === "warning") return "amber"
        if (level === "success") return "green"
        return "accent"
    }

    function levelLabel(level) {
        if (level === "important") return "重要"
        if (level === "warning") return "注意"
        if (level === "success") return "公告"
        return "公告"
    }

    function formatBytes(bytes) {
        const value = Number(bytes) || 0
        if (value >= 1024 * 1024 * 1024) return (value / 1073741824).toFixed(2) + " GB"
        if (value >= 1024 * 1024) return (value / 1048576).toFixed(1) + " MB"
        if (value >= 1024) return (value / 1024).toFixed(0) + " KB"
        return value + " B"
    }

    function formatDate(value) {
        return (value || "").toString().slice(0, 16).replace("T", " ")
    }

    function updatePillText() {
        if (backend.updateReady) return "重启安装 v" + backend.updateInfo.version
        if (backend.updateDownloading) return "下载更新 " + backend.updateProgress + "%"
        return "发现新版本 v" + backend.updateInfo.version
    }

    property bool pendingUpdateDialog: false

    function requestUpdateDialog() {
        // 两个弹窗不叠加：公告弹窗开着时先排队，等它关闭后再弹更新
        if (announcementDialog.opened) {
            window.pendingUpdateDialog = true
            return
        }
        updateDialog.open()
    }

    function maybeShowAnnouncements() {
        if (!backend.hasUnreadAnnouncements) return
        if (updateDialog.opened || announcementDialog.opened) return
        announcementDialog.open()
    }

    // 单一页面注册表：同时驱动侧边栏分组、顶栏标题/副标题与 StackLayout 定位
    readonly property var builtinPages: [
        { id: "home",        title: "首页",     subtitle: "选择账号与实例，一键启动游戏",                         icon: "home",     group: "game" },
        { id: "instances",   title: "实例",     subtitle: "收藏、重命名、复制、删除实例，一键校验并修复缺失文件", icon: "cube",     group: "game" },
        { id: "downloads",   title: "下载",     subtitle: "下载游戏版本与加载器，搜索 Modrinth / CurseForge 上的内容", icon: "download", group: "game" },
        { id: "multiplayer", title: "联机",     subtitle: "陶瓦联机：创建或加入房间，和好友一起玩",               icon: "wifi",     group: "game" },
        { id: "accounts",    title: "账号",     subtitle: "管理离线账号与皮肤站外置登录",                         icon: "user",     group: "support" },
        { id: "diagnose",    title: "诊断",     subtitle: "离线分析崩溃日志与启动错误",                           icon: "pulse",    group: "support" },
        { id: "feedback",    title: "提问题",   subtitle: "整理信息并生成 GitHub Issue 草稿",                     icon: "message",  group: "support" },
        { id: "tasks",       title: "任务中心", subtitle: "所有下载、修复、备份任务的进度与失败原因",             icon: "download", group: "support" },
        { id: "market",      title: "插件市场", subtitle: "浏览、搜索与一键安装社区和官方插件",                     icon: "package",  group: "support" },
        { id: "plugins",     title: "插件管理", subtitle: "启停、配置与卸载已安装的扩展插件",                       icon: "plug",     group: "support" },
        { id: "settings",    title: "设置",     subtitle: "下载、启动与外观偏好",                                 icon: "settings", group: "footer" }
    ]
    readonly property var currentPage: pageInfo(currentPageId) || builtinPages[0]
    readonly property var themePalette: theme
    // 声明式插件侧边栏页面（group == "plugins"）
    readonly property var sidebarPluginPages: {
        const out = []
        const list = backend.pluginManager.uiHub.navPages || []
        for (let i = 0; i < list.length; ++i)
            if (list[i].group === "plugins")
                out.push({ id: list[i].routeId, routeId: list[i].routeId, title: list[i].title, icon: list[i].icon })
        return out
    }

    function pageInfo(id) {
        for (let i = 0; i < builtinPages.length; ++i)
            if (builtinPages[i].id === id) return builtinPages[i]
        if (id && id.indexOf("pui:") === 0) {
            const navList = backend.pluginManager.uiHub.navPages || []
            for (let i = 0; i < navList.length; ++i) {
                if (navList[i].routeId === id) {
                    return {
                        id: id,
                        title: navList[i].title,
                        subtitle: navList[i].subtitle || "插件声明式页面",
                        icon: navList[i].icon || "plug",
                        group: navList[i].group || "plugins"
                    }
                }
            }
            return null
        }
        return null
    }

    function pageListForGroup(group) {
        const list = []
        for (let i = 0; i < builtinPages.length; ++i)
            if (builtinPages[i].group === group) list.push(builtinPages[i])
        const navList = backend.pluginManager.uiHub.navPages || []
        for (let j = 0; j < navList.length; ++j)
            if (navList[j].group === group) list.push({ id: navList[j].routeId, title: navList[j].title, icon: navList[j].icon || "plug", group: group })
        return list
    }

    function navigateTo(pageId) {
        const id = (pageId || "").toString()
        currentPageId = pageInfo(id) ? id : "home"
    }

    function pageStackIndex(id) {
        const total = pageStack.count
        for (let i = total - 1; i >= 0; --i) {
            const item = pageStack.itemAt(i)
            if (item && item.pageId === id) return i
        }
        return -1
    }

    // 命令式同步页面栈索引：StackLayout 增删子项会自行改写 currentIndex，
    // 直接绑定 currentIndex 会形成 binding loop 并在打破循环后永久失效。
    function syncPageStackIndex() {
        const idx = window.pageStackIndex(window.currentPageId)
        if (idx >= 0 && pageStack.currentIndex !== idx)
            pageStack.currentIndex = idx
    }

    QtObject {
        id: theme
        property bool dark: false
        property bool reduceMotion: false
        property bool highContrast: false
        property color accent: "#2f6bed"
        property string wallpaper: ""
        property real wallpaperTint: 0.45

        readonly property string monoFamily: Qt.platform.os === "windows" ? "Consolas" : "Noto Sans Mono CJK SC"
        // 三层底色：侧栏纯白 / 页面浅灰 / 卡片纯白，靠色差与发丝描边分层
        readonly property color background: dark ? "#0f1115" : "#f4f5f7"
        readonly property color sidebar: dark ? "#14171c" : "#ffffff"
        readonly property color surface: dark ? "#171a20" : "#ffffff"
        readonly property color surfaceAlt: dark ? "#1e222a" : "#f1f3f6"
        readonly property color hover: dark ? "#262b36" : "#e8ebf1"
        readonly property color field: dark ? "#1e222a" : "#f1f3f6"
        readonly property color text: highContrast
                                        ? (dark ? "#ffffff" : "#080c14")
                                        : (dark ? "#eef1f6" : "#161a22")
        readonly property color secondaryText: dark
                                               ? (highContrast ? "#cbd4e4" : "#a5adbb")
                                               : (highContrast ? "#2c3547" : "#4d5563")
        readonly property color mutedText: dark ? "#78808f" : "#7b8392"
        readonly property color border: highContrast
                                        ? (dark ? "#55617a" : "#9aa6bd")
                                        : (dark ? "#272c36" : "#e4e7ee")
        readonly property color accentSoft: Qt.alpha(accent, dark ? 0.18 : 0.09)
        readonly property color accentText: dark ? Qt.lighter(accent, 1.35) : accent
        readonly property color danger: "#dc3d43"
        readonly property color success: "#16a34a"
        readonly property color warning: "#d97706"
        readonly property color shadow: dark ? Qt.rgba(0, 0, 0, 0.36) : Qt.rgba(0.07, 0.1, 0.18, 0.05)

        function blend(base, tint, t) {
            return Qt.rgba(base.r + (tint.r - base.r) * t,
                           base.g + (tint.g - base.g) * t,
                           base.b + (tint.b - base.b) * t,
                           1)
        }
    }

    function reloadTheme() {
        theme.dark = backend.setting("ui/dark", false)
        theme.reduceMotion = backend.setting("ui/reduceMotion", false)
        theme.highContrast = backend.setting("ui/highContrast", false)
        theme.accent = backend.setting("ui/accent", "#2f6bed")
        theme.wallpaper = (backend.setting("ui/wallpaper", "") || "").toString()
        theme.wallpaperTint = Number(backend.setting("ui/wallpaperTint", 0.45)) || 0.45
    }

    function currentAccount() {
        const list = backend.accounts || []
        for (let i = 0; i < list.length; ++i) {
            if (list[i].id === backend.currentAccountId) return list[i]
        }
        return null
    }

    function currentAccountName() {
        const account = currentAccount()
        return account ? account.name : ""
    }

    function currentAccountAvatarFile() {
        const account = currentAccount()
        return account && account.avatarFile ? account.avatarFile : ""
    }

    Shortcut {
        sequences: ["Ctrl+K", "Ctrl+Shift+P"]
        context: Qt.WindowShortcut
        onActivated: commandPalette.openPalette()
    }

    function showNotice(message, error) {
        showActionNotice(message, error, [])
    }

    function showActionNotice(message, error, actions) {
        toastText.text = message
        toast.error = error
        toast.actions = actions || []
        toastText.elide = toast.actions.length > 0 ? Text.ElideRight : Text.ElideMiddle
        toast.opacity = 1
        toastTimer.interval = (error && toast.actions.length > 0) ? 10000 : (error ? 8000 : 4200)
        toastTimer.restart()
    }

    Component.onCompleted: {
        reloadTheme()
        backend.repository.refreshInstalled()
        backend.repository.refreshVersions()
        Qt.callLater(window.maybeShowAnnouncements)
    }

    Connections {
        target: backend
        function onSettingsChanged() { window.reloadTheme() }
        function onNotice(message, error) { window.showNotice(message, error) }
        function onActionNotice(message, error, actions) { window.showActionNotice(message, error, actions) }
        function onUpdateDialogRequested() { window.requestUpdateDialog() }
        function onAnnouncementDialogRequested() { announcementDialog.open() }
        function onAnnouncementsChanged() { window.maybeShowAnnouncements() }
        function onMinimizeWindowRequested() { window.showMinimized() }
        function onGameCrashReported(report) {
            window.lastCrashReport = report || ({})
            crashDialog.open()
        }
    }

    Connections {
        target: backend.pluginManager
        function onNoticeRequested(message, error) { window.showNotice(message, error) }
        function onNavigateRequested(pageId) { window.navigateTo(pageId) }
    }

    onCurrentPageIdChanged: Qt.callLater(window.syncPageStackIndex)

    Connections {
        target: backend.pluginManager.uiHub
        function onNavPagesChanged() {
            if (window.currentPageId.indexOf("pui:") === 0 && !window.pageInfo(window.currentPageId))
                window.navigateTo("plugins")
            else
                Qt.callLater(window.syncPageStackIndex)
        }
        function onOverridePagesChanged() { Qt.callLater(window.syncPageStackIndex) }
    }

    // 应用界面整体容器：窗口为透明无边框，背景在这里绘制；
    // 关闭碎裂动画开始时整块隐藏，只留下碎片快照飞散
    Item {
        id: appRoot
        anchors.fill: parent

        Rectangle {
            anchors.fill: parent
            color: theme.background
        }

    // 自定义背景：铺在整窗最底层，内容卡片保持不透明保证可读性
    Image {
        anchors.fill: parent
        visible: theme.wallpaper.length > 0
        source: visible ? "file://" + theme.wallpaper : ""
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
    }
    Rectangle {
        anchors.fill: parent
        visible: theme.wallpaper.length > 0
        color: theme.background
        opacity: theme.wallpaperTint
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // 左侧导航栏：独立白色面板 + 右侧发丝描边，与灰色内容区形成第一层分区
        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: 204
            color: theme.wallpaper.length > 0 ? Qt.alpha(theme.sidebar, 0.86) : theme.sidebar

            Rectangle {
                width: 1
                color: theme.border
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                spacing: 2

                RowLayout {
                    Layout.leftMargin: 10
                    Layout.rightMargin: 4
                    Layout.topMargin: 18
                    Layout.bottomMargin: 18
                    spacing: 10
                    BrandMark {
                        implicitWidth: 26
                        implicitHeight: 26
                        Layout.preferredWidth: 26
                        Layout.preferredHeight: 26
                        color: theme.accent
                        cutColor: theme.sidebar
                    }
                    Text {
                        text: "itsl3"
                        color: theme.text
                        font.pixelSize: 17
                        font.weight: Font.Bold
                        Layout.alignment: Qt.AlignVCenter
                    }
                }

                Text {
                    text: "游戏"
                    color: theme.mutedText
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.6
                    Layout.leftMargin: 10
                    Layout.topMargin: 2
                    Layout.bottomMargin: 6
                }
                Repeater {
                    model: window.pageListForGroup("game")
                    NavButton {
                        Layout.fillWidth: true
                        palette: theme
                        text: modelData.title
                        iconName: modelData.icon
                        selected: window.currentPageId === modelData.id
                        onClicked: window.navigateTo(modelData.id)
                    }
                }

                Text {
                    text: "账号与支持"
                    color: theme.mutedText
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.6
                    Layout.leftMargin: 10
                    Layout.topMargin: 16
                    Layout.bottomMargin: 6
                }
                Repeater {
                    model: window.pageListForGroup("support")
                    NavButton {
                        Layout.fillWidth: true
                        palette: theme
                        text: {
                            if (modelData.id !== "tasks") return modelData.title
                            let running = 0
                            for (let i = 0; i < backend.tasksCenter.length; ++i)
                                if (!backend.tasksCenter[i].failed) ++running
                            return running > 0 ? "任务中心（" + running + "）" : "任务中心"
                        }
                        iconName: modelData.icon
                        selected: window.currentPageId === modelData.id
                        onClicked: window.navigateTo(modelData.id)
                    }
                }

                Text {
                    visible: sidebarPluginPages.length > 0
                    text: "扩展插件"
                    color: theme.mutedText
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.6
                    Layout.leftMargin: 10
                    Layout.topMargin: 14
                    Layout.bottomMargin: 6
                }

                ScrollView {
                    visible: sidebarPluginPages.length > 0
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(pluginNavColumn.implicitHeight, 170)
                    clip: true
                    contentWidth: availableWidth
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                    Column {
                        id: pluginNavColumn
                        width: parent.width
                        spacing: 2
                        Repeater {
                            model: sidebarPluginPages
                            NavButton {
                                width: pluginNavColumn.width
                                palette: theme
                                text: modelData.title
                                iconName: modelData.icon || "plug"
                                selected: window.currentPageId === modelData.id
                                onClicked: window.navigateTo(modelData.id)
                            }
                        }
                    }
                }

                Item { Layout.fillHeight: true }

                NavButton {
                    Layout.fillWidth: true
                    palette: theme
                    text: "设置"
                    iconName: "settings"
                    selected: window.currentPageId === "settings"
                    onClicked: window.navigateTo("settings")
                }

                Text {
                    text: "v" + backend.appVersion
                    color: theme.mutedText
                    font.pixelSize: 12
                    Layout.leftMargin: 10
                    Layout.topMargin: 10
                    Layout.bottomMargin: 14
                }
            }
        }

        // 右侧内容区
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.maximumWidth: 100000
            spacing: 0

            // 顶栏：标题 + 副标题，右侧依次是更新提示、账号胶囊与自绘窗口控制按钮；
            // 空白处可拖动窗口，双击最大化/还原
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 68

                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton
                    property real lastPressTime: 0
                    onPressed: function(mouse) {
                        const now = Date.now()
                        if (now - lastPressTime < 320) {
                            lastPressTime = 0
                            window.toggleMaximize()
                            return
                        }
                        lastPressTime = now
                        window.startSystemMove()
                    }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 28
                    anchors.rightMargin: 20
                    spacing: 10
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.maximumWidth: 100000
                        spacing: 3
                        Text {
                            Layout.fillWidth: true
                            text: window.currentPage.title
                            color: theme.text
                            font.pixelSize: 21
                            font.weight: Font.Bold
                            elide: Text.ElideRight
                        }
                        Text {
                            Layout.fillWidth: true
                            text: window.currentPage.subtitle
                            color: theme.mutedText
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                    }


                    Rectangle {
                        implicitHeight: 34
                        implicitWidth: cmdPillRow.implicitWidth + 20
                        radius: 9
                        color: cmdPillArea.containsMouse ? Qt.alpha(theme.accent, theme.dark ? 0.2 : 0.1) : theme.field
                        border.width: 1
                        border.color: theme.border
                        RowLayout {
                            id: cmdPillRow
                            anchors.centerIn: parent
                            spacing: 6
                            Icon { size: 15; name: "terminal"; color: theme.mutedText }
                            Text { text: "命令"; color: theme.text; font.pixelSize: 12; font.weight: Font.DemiBold }
                            Text { text: "Ctrl+K"; color: theme.mutedText; font.pixelSize: 10 }
                        }
                        MouseArea {
                            id: cmdPillArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: commandPalette.openPalette()
                        }
                        ToolTip.visible: cmdPillArea.containsMouse
                        ToolTip.text: "打开命令面板（Ctrl+K），执行内置操作与插件命令"
                    }

                    Rectangle {
                        id: updatePill
                        visible: backend.updateAvailable || backend.updateDownloading || backend.updateReady
                        implicitHeight: 34
                        implicitWidth: updatePillRow.implicitWidth + 20
                        radius: 9
                        color: updatePillHover.hovered ? Qt.alpha(theme.accent, theme.dark ? 0.26 : 0.15)
                                                       : theme.accentSoft
                        border.width: 1
                        border.color: Qt.alpha(theme.accent, 0.45)
                        Behavior on color { ColorAnimation { duration: theme.reduceMotion ? 0 : 110 } }

                        RowLayout {
                            id: updatePillRow
                            anchors.centerIn: parent
                            spacing: 7
                            Icon {
                                name: backend.updateReady ? "check" : "download"
                                size: 14
                                color: theme.accentText
                            }
                            Text {
                                text: window.updatePillText()
                                color: theme.accentText
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                                Layout.maximumWidth: 190
                            }
                        }
                        HoverHandler { id: updatePillHover }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: window.requestUpdateDialog()
                        }
                    }

                    Rectangle {
                        id: accountChip
                        visible: window.currentAccountName().length > 0
                        implicitHeight: 34
                        implicitWidth: chipRow.implicitWidth + 20
                        radius: 9
                        color: chipHover.hovered ? theme.surfaceAlt : theme.surface
                        border.width: 1
                        border.color: chipHover.hovered ? theme.border : theme.border
                        Behavior on color { ColorAnimation { duration: theme.reduceMotion ? 0 : 110 } }

                        RowLayout {
                            id: chipRow
                            anchors.centerIn: parent
                            spacing: 8
                            AccountAvatar {
                                palette: theme
                                name: window.currentAccountName()
                                avatarFile: window.currentAccountAvatarFile()
                                size: 22
                                Layout.preferredWidth: 22
                                Layout.preferredHeight: 22
                            }
                            Text {
                                text: window.currentAccountName()
                                color: theme.text
                                font.pixelSize: 13
                                font.weight: Font.Medium
                                elide: Text.ElideRight
                                Layout.maximumWidth: 120
                            }
                            Icon { name: "chevronDown"; size: 13; color: theme.mutedText }
                        }
                        HoverHandler { id: chipHover }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: window.navigateTo("accounts")
                        }
                    }

                    Rectangle {
                        Layout.preferredWidth: 1
                        Layout.preferredHeight: 18
                        Layout.leftMargin: 4
                        Layout.rightMargin: 2
                        color: theme.border
                    }

                    // 自绘窗口控制：最小化 / 最大化·还原 / 关闭
                    RowLayout {
                        spacing: 4
                        WindowButton {
                            palette: theme
                            iconName: "minus"
                            onClicked: window.showMinimized()
                        }
                        WindowButton {
                            palette: theme
                            iconName: window.maximized ? "winRestore" : "winMaximize"
                            onClicked: window.toggleMaximize()
                        }
                        WindowButton {
                            id: closeButton
                            palette: theme
                            danger: true
                            iconName: "close"
                            onClicked: window.beginClose()
                        }
                    }
                }
            }

            // 页面区：按 pageId 与 StackLayout 子项匹配，后续插件页追加子项即可
            StackLayout {
                id: pageStack
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.fillHeight: true
                currentIndex: 0
                onChildrenChanged: Qt.callLater(window.syncPageStackIndex)
                Component.onCompleted: Qt.callLater(window.syncPageStackIndex)
                HomePage {
                    readonly property string pageId: "home"
                    theme: theme
                    repository: backend.repository
                    selectedVersion: window.selectedVersion
                    onVersionSelected: function(id) { window.selectedVersion = id }
                    onNavigateRequested: function(pageId) { window.navigateTo(pageId) }
                }
                InstancesPage {
                    readonly property string pageId: "instances"
                    theme: theme
                    repository: backend.repository
                    selectedVersion: window.selectedVersion
                    onVersionSelected: function(id) { window.selectedVersion = id }
                    onNavigateRequested: function(pageId) { window.navigateTo(pageId) }
                }
                DownloadsPage { readonly property string pageId: "downloads"; theme: theme; repository: backend.repository; selectedVersion: window.selectedVersion }
                AccountsPage { readonly property string pageId: "accounts"; theme: theme }
                DiagnosePage { id: diagnosePage; readonly property string pageId: "diagnose"; theme: theme }
                FeedbackPage { readonly property string pageId: "feedback"; theme: theme }
                SettingsPage { readonly property string pageId: "settings"; theme: theme }
                TasksPage {
                    readonly property string pageId: "tasks"
                    theme: theme
                    onNavigateRequested: function(pageId) { window.navigateTo(pageId) }
                }
                MultiplayerPage { readonly property string pageId: "multiplayer"; theme: theme }
                PluginMarketPage {
                    readonly property string pageId: "market"
                    theme: theme
                    onNavigateRequested: function(pageId) { window.navigateTo(pageId) }
                }
                PluginsPage {
                    readonly property string pageId: "plugins"
                    theme: theme
                    onNavigateRequested: function(pageId) { window.navigateTo(pageId) }
                }
                Repeater {
                    model: backend.pluginManager.uiHub.navPages
                    PluginUiPage {
                        required property var modelData
                        pageId: modelData.routeId
                        viewHandle: modelData.viewHandle
                        theme: window.themePalette
                        uiHub: backend.pluginManager.uiHub
                        isOverride: false
                    }
                }
                // 放在最后且 pageStackIndex 倒序查找：override 视图优先于内置页面显示，恢复后立即回退内置页
                Repeater {
                    model: backend.pluginManager.uiHub.overridePages
                    PluginUiPage {
                        required property var modelData
                        pageId: modelData.routeId
                        viewHandle: modelData.viewHandle
                        theme: window.themePalette
                        uiHub: backend.pluginManager.uiHub
                        isOverride: true
                    }
                }
            }

            // 状态栏（弱化）
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 30
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 28
                    anchors.rightMargin: 28
                    spacing: 8
                    Rectangle {
                        implicitWidth: 6
                        implicitHeight: 6
                        Layout.preferredWidth: 6
                        Layout.preferredHeight: 6
                        radius: 3
                        color: backend.repository.busy ? theme.warning : theme.success
                    }
                    Text {
                        text: backend.status
                        color: theme.mutedText
                        font.pixelSize: 12
                        elide: Text.ElideRight
                        Layout.maximumWidth: 520
                    }
                    Item { Layout.fillWidth: true }
                    Text {
                        visible: backend.repository.busy
                        text: "下载中 " + backend.repository.progress + "% · " + backend.repository.speed
                        color: theme.mutedText
                        font.pixelSize: 12
                    }
                }
            }
        }
    }

    // 底部轻提示
    Rectangle {
        id: toast
        property bool error: false
        property var actions: []
        opacity: 0
        visible: opacity > 0
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 44
        width: Math.min(parent.width - 96, 520)
        height: toast.actions.length > 0 ? toastContent.implicitHeight + 22 : 44
        radius: 10
        color: theme.surface
        border.width: 1
        border.color: toast.error ? Qt.alpha(theme.danger, 0.35) : theme.border
        scale: visible ? 1 : 0.97
        z: 30

        Behavior on opacity { NumberAnimation { duration: theme.reduceMotion ? 0 : 150 } }
        Behavior on scale { NumberAnimation { duration: theme.reduceMotion ? 0 : 150; easing.type: Easing.OutCubic } }

        ColumnLayout {
            id: toastContent
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: 14
            anchors.rightMargin: 16
            spacing: 8

            RowLayout {
                Layout.maximumWidth: 100000
                Layout.fillWidth: true
                spacing: 10
                Rectangle {
                    Layout.preferredWidth: 22
                    Layout.preferredHeight: 22
                    radius: 11
                    color: toast.error ? Qt.alpha(theme.danger, 0.12) : theme.accentSoft
                    Icon {
                        anchors.centerIn: parent
                        name: toast.error ? "info" : "check"
                        size: 13
                        color: toast.error ? theme.danger : theme.accentText
                    }
                }
                Text {
                    id: toastText
                    Layout.fillWidth: true
                    elide: toast.actions.length > 0 ? Text.ElideRight : Text.ElideMiddle
                    wrapMode: toast.actions.length > 0 ? Text.Wrap : Text.NoWrap
                    maximumLineCount: 2
                    color: theme.text
                    font.pixelSize: 14
                    verticalAlignment: Text.AlignVCenter
                }
            }

            RowLayout {
                visible: toast.actions.length > 0
                Layout.fillWidth: true
                Layout.leftMargin: 32
                spacing: 8
                Repeater {
                    model: toast.actions
                    delegate: AppButton {
                        palette: theme
                        compact: true
                        variant: index === 0 ? "primary" : "ghost"
                        text: modelData.label
                        onClicked: {
                            backend.runNoticeAction(modelData.id)
                            toast.opacity = 0
                        }
                    }
                }
            }
        }
        MouseArea { anchors.fill: parent; onClicked: toast.opacity = 0 }
        Timer { id: toastTimer; interval: 4200; onTriggered: toast.opacity = 0 }
    }
    }

    // 无边框窗口的边缘缩放热区（最大化时不可用）
    Item {
        id: resizeHandles
        anchors.fill: parent
        visible: !window.maximized && !window.closing
        z: 50
        readonly property int edgeWidth: 5
        readonly property int cornerSize: 12

        MouseArea { // 上
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: resizeHandles.cornerSize
            anchors.rightMargin: resizeHandles.cornerSize
            height: resizeHandles.edgeWidth
            cursorShape: Qt.SizeVerCursor
            onPressed: window.startSystemResize(Qt.TopEdge)
        }
        MouseArea { // 下
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: resizeHandles.cornerSize
            anchors.rightMargin: resizeHandles.cornerSize
            height: resizeHandles.edgeWidth
            cursorShape: Qt.SizeVerCursor
            onPressed: window.startSystemResize(Qt.BottomEdge)
        }
        MouseArea { // 左
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.topMargin: resizeHandles.cornerSize
            anchors.bottomMargin: resizeHandles.cornerSize
            width: resizeHandles.edgeWidth
            cursorShape: Qt.SizeHorCursor
            onPressed: window.startSystemResize(Qt.LeftEdge)
        }
        MouseArea { // 右
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.topMargin: resizeHandles.cornerSize
            anchors.bottomMargin: resizeHandles.cornerSize
            width: resizeHandles.edgeWidth
            cursorShape: Qt.SizeHorCursor
            onPressed: window.startSystemResize(Qt.RightEdge)
        }
        MouseArea { // 左上
            anchors.top: parent.top
            anchors.left: parent.left
            width: resizeHandles.cornerSize
            height: resizeHandles.cornerSize
            cursorShape: Qt.SizeFDiagCursor
            onPressed: window.startSystemResize(Qt.TopEdge | Qt.LeftEdge)
        }
        MouseArea { // 右上
            anchors.top: parent.top
            anchors.right: parent.right
            width: resizeHandles.cornerSize
            height: resizeHandles.cornerSize
            cursorShape: Qt.SizeBDiagCursor
            onPressed: window.startSystemResize(Qt.TopEdge | Qt.RightEdge)
        }
        MouseArea { // 左下
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            width: resizeHandles.cornerSize
            height: resizeHandles.cornerSize
            cursorShape: Qt.SizeBDiagCursor
            onPressed: window.startSystemResize(Qt.BottomEdge | Qt.LeftEdge)
        }
        MouseArea { // 右下
            anchors.bottom: parent.bottom
            anchors.right: parent.right
            width: resizeHandles.cornerSize
            height: resizeHandles.cornerSize
            cursorShape: Qt.SizeFDiagCursor
            onPressed: window.startSystemResize(Qt.BottomEdge | Qt.RightEdge)
        }
    }

    // 关闭窗口：玻璃碎裂动画，结束后退出
    GlassShatter {
        id: shatter
        anchors.fill: parent
        z: 300
        appWindow: window
        hideTarget: appRoot
        onFinished: {
            window.allowClose = true
            window.close()
        }
    }

    PluginUiDialog {
        id: pluginUiDialog
        parent: window.contentItem
        theme: window.themePalette
        uiHub: backend.pluginManager.uiHub
    }

    PluginInstallDialog {
        id: globalPluginInstallDialog
        theme: window.themePalette
    }

    Connections {
        target: backend.pluginManager
        function onPluginInstallPreviewReady(preview) { globalPluginInstallDialog.openPreview(preview) }
    }

    CommandPaletteDialog {
        id: commandPalette
        theme: window.themePalette
        onActionRequested: function (actionId) {
            if (actionId.indexOf("nav:") === 0) {
                window.navigateTo(actionId.slice(4))
            } else if (actionId === "plugins:openFolder") {
                backend.pluginManager.openPluginsFolder()
            } else if (actionId === "plugins:refreshMarket") {
                backend.pluginManager.refreshOfficialRegistry()
                window.showNotice("正在刷新官方插件市场清单…", false)
            } else if (actionId === "plugins:reloadAll") {
                const list = backend.pluginManager.plugins || []
                let count = 0
                for (let i = 0; i < list.length; ++i) {
                    if (list[i].enabled) {
                        backend.pluginManager.reloadPlugin(list[i].id)
                        count++
                    }
                }
                window.showNotice(count > 0 ? ("已重新加载 " + count + " 个已启用插件") : "当前没有已启用的插件", false)
            }
        }
        onCommandExecuted: function (message, error) { window.showNotice(message, error) }
    }

    AiConfirmDialog {
        id: aiConfirmDialog
        parent: window.contentItem
        theme: window.themePalette
        aiHub: backend.pluginManager.aiHub
    }

    // 游戏异常退出 / 崩溃自动诊断弹窗
    Dialog {
        id: crashDialog
        modal: true
        anchors.centerIn: parent
        width: Math.min(680, window.width - 60)
        padding: 20
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        parent: window.contentItem

        background: Rectangle {
            radius: 12
            color: theme.surface
            border.width: 1
            border.color: theme.border
        }

        contentItem: ColumnLayout {
            spacing: 12
            RowLayout {
                spacing: 10
                Layout.fillWidth: true
                Rectangle {
                    width: 36; height: 36; radius: 10
                    color: theme.accentSoft
                    Icon { anchors.centerIn: parent; name: "circleAlert"; size: 19; color: theme.danger }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text { text: "游戏异常退出诊断"; color: theme.text; font.pixelSize: 16; font.weight: Font.Bold }
                    Text {
                        text: (window.lastCrashReport.instanceId || "") + " · 退出码 " + (window.lastCrashReport.exitCode !== undefined ? window.lastCrashReport.exitCode : "?")
                        color: theme.mutedText; font.pixelSize: 12
                    }
                }
                Item { Layout.fillWidth: true }
                AppButton {
                    palette: theme
                    compact: true
                    variant: "ghost"
                    iconName: "close"
                    onClicked: crashDialog.close()
                }
                }
            Callout {
                palette: theme
                Layout.fillWidth: true
                text: window.lastCrashReport.summary || "游戏异常退出"
            }
            Repeater {
                model: (window.lastCrashReport.findings || []).slice(0, 3)
                delegate: AppCard {
                    required property var modelData
                    palette: theme
                    Layout.fillWidth: true
                    padding: 10
                    ColumnLayout {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        spacing: 3
                        Text { text: modelData.summary || ""; color: theme.text; font.pixelSize: 13; font.weight: Font.DemiBold; wrapMode: Text.Wrap; Layout.fillWidth: true }
                        Text { text: modelData.suggestions || ""; color: theme.secondaryText; font.pixelSize: 12; wrapMode: Text.Wrap; Layout.fillWidth: true }
                    }
                }
            }
            Repeater {
                model: (window.lastCrashReport.pluginAnalyses || []).slice(0, 4)
                delegate: AppCard {
                    required property var modelData
                    palette: theme
                    Layout.fillWidth: true
                    padding: 10
                    ColumnLayout {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        spacing: 4
                        RowLayout {
                            spacing: 6
                            Badge { palette: theme; text: "插件扩展分析"; tone: "violet" }
                            Text { text: modelData.title || ""; color: theme.text; font.pixelSize: 13; font.weight: Font.DemiBold }
                        }
                        Text { text: modelData.summary || ""; color: theme.text; font.pixelSize: 12; wrapMode: Text.Wrap; Layout.fillWidth: true }
                        Text {
                            text: Array.isArray(modelData.suggestions) ? modelData.suggestions.join("\n") : String(modelData.suggestions || "")
                            color: theme.secondaryText
                            font.pixelSize: 12
                            wrapMode: Text.Wrap
                            Layout.fillWidth: true
                        }
                    }
                }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 150
                radius: 8
                color: theme.field
                clip: true
                ScrollView {
                    anchors.fill: parent
                    anchors.margins: 4
                    TextArea {
                        readOnly: true
                        text: window.lastCrashReport.logTail || ""
                        color: theme.text
                        font.family: theme.monoFamily
                        font.pixelSize: 11
                        wrapMode: TextArea.Wrap
                    }
                }
            }
            Text { text: "完整日志：" + (window.lastCrashReport.logPath || ""); color: theme.mutedText; font.pixelSize: 11; elide: Text.ElideMiddle; Layout.fillWidth: true }
        }

        footer: Item {
            implicitHeight: 40
            RowLayout {
                anchors.right: parent.right
                spacing: 8
                AppButton {
                    palette: theme
                    compact: true
                    iconName: "fileText"
                    text: "打开完整日志"
                    onClicked: backend.openLocalFile(window.lastCrashReport.logPath || "")
                }
                AppButton {
                    palette: theme
                    compact: true
                    iconName: "wrench"
                    text: "校验并修复文件"
                    enabled: !backend.repairRunning
                    onClicked: {
                        backend.repairInstance(window.lastCrashReport.instanceId || "")
                        crashDialog.close()
                    }
                }
                AppButton {
                    palette: theme
                    compact: true
                    iconName: "pulse"
                    text: "在诊断页分析"
                    onClicked: {
                        const tail = window.lastCrashReport.logTail || ""
                        crashDialog.close()
                        window.navigateTo("diagnose")
                        diagnosePage.loadExternal(tail)
                    }
                }
                AppButton {
                    palette: theme
                    compact: true
                    variant: "primary"
                    text: "知道了"
                    onClicked: crashDialog.close()
                }
            }
        }
    }

    // 公告弹窗
    Dialog {
        id: announcementDialog
        modal: true
        anchors.centerIn: parent
        width: Math.min(660, window.width - 100)
        padding: 0
        closePolicy: Popup.CloseOnEscape
        onClosed: {
            backend.markAnnouncementsSeen()
            if (window.pendingUpdateDialog) {
                window.pendingUpdateDialog = false
                Qt.callLater(updateDialog.open)
            }
        }

        background: Rectangle {
            radius: 16
            color: theme.surface
            border.width: 1
            border.color: theme.border
        }

        contentItem: ColumnLayout {
            spacing: 0

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 22
                Layout.rightMargin: 14
                Layout.topMargin: 18
                Layout.bottomMargin: 14
                spacing: 11

                Rectangle {
                    implicitWidth: 38
                    implicitHeight: 38
                    Layout.preferredWidth: 38
                    Layout.preferredHeight: 38
                    radius: 10
                    color: theme.accentSoft
                    Icon { anchors.centerIn: parent; name: "message"; size: 19; color: theme.accentText }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.maximumWidth: 100000
                    spacing: 2
                    RowLayout {
                        spacing: 8
                        Text { text: "公告"; color: theme.text; font.pixelSize: 18; font.weight: Font.Bold }
                        Badge {
                            palette: theme
                            visible: backend.announcements.length > 0
                            text: String(backend.announcements.length)
                            tone: "accent"
                        }
                        Text {
                            visible: backend.announcementsBusy
                            text: "获取中…"
                            color: theme.mutedText
                            font.pixelSize: 12
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        text: backend.announcementsStatus.length > 0 ? backend.announcementsStatus : "来自 GitHub 的最新公告"
                        color: theme.mutedText
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }
                }
                AppButton {
                    palette: theme
                    compact: true
                    variant: "ghost"
                    iconName: "close"
                    onClicked: announcementDialog.close()
                }
            }

            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: theme.border }

            ScrollView {
                id: annScroll
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(420, Math.max(annContent.implicitHeight + 36, 96))
                clip: true
                contentWidth: availableWidth
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                // 外层 Item 用 anchors 留左右边距：子项不再用 Layout 边距，避免 Windows 下
                // 滚动条占位后内容溢出出现横向滚动条
                Item {
                    width: annScroll.availableWidth
                    implicitHeight: annContent.implicitHeight + 36

                    ColumnLayout {
                        id: annContent
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.leftMargin: 18
                        anchors.rightMargin: 18
                        anchors.topMargin: 14
                        spacing: 0

                    ColumnLayout {
                        visible: backend.announcements.length === 0
                        Layout.fillWidth: true
                        Layout.topMargin: 30
                        Layout.bottomMargin: 30
                        spacing: 7
                        Icon {
                            Layout.alignment: Qt.AlignHCenter
                            name: backend.announcementsBusy ? "refresh" : "message"
                            size: 26
                            color: theme.mutedText
                        }
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: backend.announcementsBusy ? "正在获取公告…" : "暂时没有公告"
                            color: theme.text
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }
                        Text {
                            visible: !backend.announcementsBusy
                            Layout.alignment: Qt.AlignHCenter
                            Layout.maximumWidth: 440
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.Wrap
                            text: backend.announcementsStatus.length > 0 && backend.announcementsStatus !== "暂无公告"
                                  ? backend.announcementsStatus
                                  : "有新动态时会显示在这里"
                            color: theme.mutedText
                            font.pixelSize: 12
                        }
                    }

                    Repeater {
                        id: announcementRepeater
                        model: backend.announcements
                        delegate: Rectangle {
                            id: annCard
                            required property var modelData
                            required property int index
                            Layout.fillWidth: true
                            Layout.topMargin: annCard.index === 0 ? 0 : 8
                            Layout.bottomMargin: annCard.index === announcementRepeater.count - 1 ? 14 : 0
                            implicitHeight: annCardCol.implicitHeight + 28
                            radius: 11
                            color: theme.dark ? "#1e222a" : "#f7f8fb"
                            border.width: 1
                            border.color: theme.border

                            ColumnLayout {
                                id: annCardCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 14
                                spacing: 7

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8
                                    Badge {
                                        palette: theme
                                        text: window.levelLabel(annCard.modelData.level)
                                        tone: window.levelTone(annCard.modelData.level)
                                        Layout.alignment: Qt.AlignTop
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: annCard.modelData.title
                                        color: theme.text
                                        font.pixelSize: 15
                                        font.weight: Font.DemiBold
                                        wrapMode: Text.Wrap
                                    }
                                    Text {
                                        text: annCard.modelData.date || ""
                                        color: theme.mutedText
                                        font.pixelSize: 12
                                        Layout.alignment: Qt.AlignTop
                                        Layout.topMargin: 2
                                    }
                                }
                                Text {
                                    visible: (annCard.modelData.content || "").length > 0
                                    Layout.fillWidth: true
                                    text: annCard.modelData.content || ""
                                    color: theme.secondaryText
                                    font.pixelSize: 13
                                    lineHeight: 1.45
                                    wrapMode: Text.Wrap
                                }
                                RowLayout {
                                    visible: (annCard.modelData.link || "").length > 0
                                    spacing: 8
                                    Layout.topMargin: 2
                                    AppButton {
                                        palette: theme
                                        compact: true
                                        variant: "ghost"
                                        iconName: "external"
                                        text: annCard.modelData.linkText || "查看详情"
                                        onClicked: backend.openUrl(annCard.modelData.link)
                                    }
                                }
                            }
                        }
                    }
                    }
                }
            }

            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: theme.border }

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 20
                Layout.rightMargin: 16
                Layout.topMargin: 12
                Layout.bottomMargin: 14
                spacing: 8
                Text {
                    Layout.fillWidth: true
                    text: "公告来自 GitHub 仓库 announcements.json"
                    color: theme.mutedText
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }
                AppButton {
                    palette: theme
                    compact: true
                    variant: "ghost"
                    iconName: "refresh"
                    text: "刷新"
                    enabled: !backend.announcementsBusy
                    onClicked: backend.checkAnnouncements(true, false)
                }
                AppButton {
                    palette: theme
                    variant: "primary"
                    text: "我知道了"
                    onClicked: announcementDialog.close()
                }
            }
        }
    }

    // 更新弹窗
    Dialog {
        id: updateDialog
        modal: true
        anchors.centerIn: parent
        width: Math.min(600, window.width - 100)
        padding: 0
        closePolicy: Popup.CloseOnEscape
        onClosed: window.maybeShowAnnouncements()

        background: Rectangle {
            radius: 16
            color: theme.surface
            border.width: 1
            border.color: theme.border
        }

        contentItem: ColumnLayout {
            spacing: 0

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 22
                Layout.rightMargin: 14
                Layout.topMargin: 18
                Layout.bottomMargin: 14
                spacing: 11
                Rectangle {
                    implicitWidth: 38
                    implicitHeight: 38
                    Layout.preferredWidth: 38
                    Layout.preferredHeight: 38
                    radius: 10
                    color: backend.updateReady ? Qt.alpha(theme.success, theme.dark ? 0.2 : 0.12) : theme.accentSoft
                    Icon {
                        anchors.centerIn: parent
                        name: backend.updateReady ? "check" : "download"
                        size: 19
                        color: backend.updateReady ? theme.success : theme.accentText
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.maximumWidth: 100000
                    spacing: 2
                    Text {
                        text: backend.updateReady
                              ? "更新已准备好"
                              : (backend.updateDownloading
                                 ? "正在下载更新"
                                 : "发现新版本 v" + (backend.updateInfo.version || ""))
                        color: theme.text
                        font.pixelSize: 18
                        font.weight: Font.Bold
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "当前版本 v" + backend.appVersion + "  →  最新版本 v" + (backend.updateInfo.version || "")
                        color: theme.mutedText
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }
                }
                AppButton {
                    palette: theme
                    compact: true
                    variant: "ghost"
                    iconName: "close"
                    onClicked: updateDialog.close()
                }
            }

            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: theme.border }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 22
                Layout.rightMargin: 22
                Layout.topMargin: 14
                Layout.bottomMargin: 16
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Badge {
                        palette: theme
                        tone: "accent"
                        text: "v" + (backend.updateInfo.version || "")
                    }
                    Text {
                        text: (backend.updateInfo.publishedAt || "").length > 0
                              ? "发布于 " + window.formatDate(backend.updateInfo.publishedAt) : ""
                        color: theme.mutedText
                        font.pixelSize: 12
                    }
                    Item { Layout.fillWidth: true }
                    Text {
                        text: {
                            const s = Number(backend.updateInfo.packageSize || backend.updateInfo.size || 0)
                            return s > 0 ? "安装包 " + window.formatBytes(s) : ""
                        }
                        color: theme.mutedText
                        font.pixelSize: 12
                    }
                }

                Callout {
                    visible: backend.updateInfo.mandatory === true
                    Layout.fillWidth: true
                    palette: theme
                    icon: "info"
                    text: "这是重要更新，建议尽快安装。"
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 2
                    spacing: 6
                    Icon { name: "fileText"; size: 14; color: theme.mutedText }
                    Text { text: "更新内容"; color: theme.text; font.pixelSize: 14; font.weight: Font.DemiBold }
                }

                ScrollView {
                    id: updScroll
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(230, Math.max(56, updNotes.implicitHeight))
                    clip: true
                    contentWidth: availableWidth
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                        TextEdit {
                        id: updNotes
                        width: updScroll.availableWidth
                        readOnly: true
                        selectByMouse: true
                        textFormat: TextEdit.PlainText
                        wrapMode: TextEdit.Wrap
                        text: (backend.updateInfo.notes || "").length > 0 ? backend.updateInfo.notes : "暂无更新说明"
                        color: theme.secondaryText
                        font.pixelSize: 13
                        selectionColor: theme.accentSoft
                        selectedTextColor: theme.text
                    }
                }

                Callout {
                    visible: backend.updateInfo.manualOnly === true && !backend.updateReady
                    Layout.fillWidth: true
                    palette: theme
                    icon: "info"
                    text: "该版本未提供自动更新所需的校验信息，请前往发布页手动下载安装。"
                }

                Rectangle {
                    visible: backend.updateDownloading || backend.updateReady
                    Layout.fillWidth: true
                    implicitHeight: progressCol.implicitHeight + 20
                    radius: 9
                    color: theme.field

                    ColumnLayout {
                        id: progressCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 10
                        spacing: 7

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Text {
                                Layout.fillWidth: true
                                text: backend.updateStatus
                                elide: Text.ElideRight
                                color: backend.updateReady ? theme.success : theme.secondaryText
                                font.pixelSize: 12
                            }
                            Text {
                                visible: backend.updateDownloading
                                text: backend.updateProgress + "%"
                                color: theme.secondaryText
                                font.pixelSize: 12
                                font.family: theme.monoFamily
                            }
                        }
                        AppProgress {
                            Layout.fillWidth: true
                            value: backend.updateReady ? 100 : backend.updateProgress
                            running: backend.updateDownloading && backend.updateProgress <= 0
                        }
                    }
                }
            }

            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: theme.border }

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                Layout.topMargin: 12
                Layout.bottomMargin: 14
                spacing: 8

                AppButton {
                    visible: !backend.updateReady && !backend.updateDownloading && backend.updateInfo.mandatory !== true
                    palette: theme
                    variant: "ghost"
                    text: "不更新"
                    onClicked: {
                        backend.dismissUpdate()
                        updateDialog.close()
                    }
                }
                AppButton {
                    visible: !backend.updateReady && !backend.updateDownloading && backend.updateInfo.manualOnly !== true
                    palette: theme
                    variant: "ghost"
                    iconName: "external"
                    text: "打开发布页"
                    onClicked: backend.openReleasePage()
                }
                Item { Layout.fillWidth: true }
                AppButton {
                    visible: backend.updateDownloading
                    palette: theme
                    variant: "secondary"
                    text: "取消下载"
                    onClicked: backend.cancelUpdateDownload()
                }
                AppButton {
                    visible: backend.updateReady
                    palette: theme
                    variant: "primary"
                    iconName: backend.installSupported ? "refresh" : "external"
                    text: backend.installSupported ? "重启并安装" : "打开发布页"
                    onClicked: {
                        if (backend.installSupported) backend.installUpdate()
                        else backend.openReleasePage()
                    }
                }
                AppButton {
                    visible: !backend.updateReady && !backend.updateDownloading
                    palette: theme
                    variant: "primary"
                    iconName: backend.updateInfo.manualOnly === true ? "external" : "download"
                    text: backend.updateInfo.manualOnly === true ? "打开发布页" : "更新"
                    onClicked: {
                        if (backend.updateInfo.manualOnly === true) {
                            backend.openReleasePage()
                            updateDialog.close()
                        } else {
                            backend.downloadUpdate()
                        }
                    }
                }
            }
        }
    }
}
