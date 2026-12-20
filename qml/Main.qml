import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "components"
import "pages"

ApplicationWindow {
    id: window
    visible: true
    width: 1200
    height: 780
    minimumWidth: 1000
    minimumHeight: 660
    title: "itsl3 · 我的世界启动器"
    color: theme.background
    property string selectedVersion: ""
    property int pageIndex: 0

    readonly property var pageTitles: ["首页", "实例", "下载", "账号", "诊断", "提问题", "设置"]
    readonly property var pageSubtitles: [
        "选择账号与实例，一键启动游戏",
        "收藏、重命名、复制、删除实例，一键校验并修复缺失文件",
        "下载游戏版本与加载器，搜索 Modrinth 上的 Mod",
        "管理离线账号与皮肤站外置登录",
        "离线分析崩溃日志与启动错误",
        "整理信息并生成 GitHub Issue 草稿",
        "下载、启动与外观偏好"
    ]

    QtObject {
        id: theme
        property bool dark: false
        property bool reduceMotion: false
        property bool highContrast: false
        property color accent: "#2f6bed"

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

    function showNotice(message, error) {
        toastText.text = message
        toast.error = error
        toast.opacity = 1
        toastTimer.restart()
    }

    Component.onCompleted: {
        reloadTheme()
        backend.repository.refreshInstalled()
        backend.repository.refreshVersions()
    }

    Connections {
        target: backend
        function onSettingsChanged() { window.reloadTheme() }
        function onNotice(message, error) { window.showNotice(message, error) }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // 左侧导航栏：独立白色面板 + 右侧发丝描边，与灰色内容区形成第一层分区
        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: 204
            color: theme.sidebar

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
                    model: [
                        {title: "首页", icon: "home"},
                        {title: "实例", icon: "cube"},
                        {title: "下载", icon: "download"}
                    ]
                    NavButton {
                        Layout.fillWidth: true
                        palette: theme
                        text: modelData.title
                        iconName: modelData.icon
                        selected: window.pageIndex === index
                        onClicked: window.pageIndex = index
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
                    model: [
                        {title: "账号", icon: "user"},
                        {title: "诊断", icon: "pulse"},
                        {title: "提问题", icon: "message"}
                    ]
                    NavButton {
                        Layout.fillWidth: true
                        palette: theme
                        text: modelData.title
                        iconName: modelData.icon
                        selected: window.pageIndex === 3 + index
                        onClicked: window.pageIndex = 3 + index
                    }
                }

                Item { Layout.fillHeight: true }

                NavButton {
                    Layout.fillWidth: true
                    palette: theme
                    text: "设置"
                    iconName: "settings"
                    selected: window.pageIndex === 6
                    onClicked: window.pageIndex = 6
                }

                Text {
                    text: "v0.2.0-beta"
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

            // 顶栏：标题 + 副标题，账号胶囊收在右上角
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 68

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 28
                    anchors.rightMargin: 28
                    spacing: 12
                    ColumnLayout {
                        spacing: 3
                        Text {
                            text: window.pageTitles[window.pageIndex]
                            color: theme.text
                            font.pixelSize: 21
                            font.weight: Font.Bold
                        }
                        Text {
                            text: window.pageSubtitles[window.pageIndex]
                            color: theme.mutedText
                            font.pixelSize: 12
                        }
                    }
                    Item { Layout.fillWidth: true }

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
                            onClicked: window.pageIndex = 3
                        }
                    }
                }
            }

            // 页面区
            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: window.pageIndex
                HomePage {
                    theme: theme
                    repository: backend.repository
                    selectedVersion: window.selectedVersion
                    onVersionSelected: function(id) { window.selectedVersion = id }
                    onNavigateRequested: function(index) { window.pageIndex = index }
                }
                InstancesPage {
                    theme: theme
                    repository: backend.repository
                    selectedVersion: window.selectedVersion
                    onVersionSelected: function(id) { window.selectedVersion = id }
                    onNavigateRequested: function(index) { window.pageIndex = index }
                }
                DownloadsPage { theme: theme; repository: backend.repository; selectedVersion: window.selectedVersion }
                AccountsPage { theme: theme }
                DiagnosePage { theme: theme }
                FeedbackPage { theme: theme }
                SettingsPage { theme: theme }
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
        opacity: 0
        visible: opacity > 0
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 44
        width: Math.min(parent.width - 96, 520)
        height: 44
        radius: 10
        color: theme.surface
        border.width: 1
        border.color: toast.error ? Qt.alpha(theme.danger, 0.35) : theme.border
        scale: visible ? 1 : 0.97
        z: 30

        Behavior on opacity { NumberAnimation { duration: theme.reduceMotion ? 0 : 150 } }
        Behavior on scale { NumberAnimation { duration: theme.reduceMotion ? 0 : 150; easing.type: Easing.OutCubic } }

        RowLayout {
            Layout.maximumWidth: 100000
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 16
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
                elide: Text.ElideRight
                color: theme.text
                font.pixelSize: 14
                verticalAlignment: Text.AlignVCenter
            }
        }
        MouseArea { anchors.fill: parent; onClicked: toast.opacity = 0 }
        Timer { id: toastTimer; interval: 4200; onTriggered: toast.opacity = 0 }
    }
}
