import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 命令面板（Ctrl+K / Ctrl+Shift+P）：统一执行宿主内置操作与插件通过 ctx.commands 注册的命令。
Dialog {
    id: dlg
    parent: Overlay.overlay
    property var theme
    property var items: []
    property int selectedIndex: 0

    signal actionRequested(string actionId)
    signal commandExecuted(string message, bool error)

    modal: true
    anchors.centerIn: parent
    width: Math.min(600, parent ? parent.width - 48 : 600)
    height: Math.min(480, parent ? parent.height - 60 : 480)
    padding: 0
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    function builtinList() {
        return [
            { id: "nav:home", title: "跳转到：首页", description: "选择账号与实例一键启动", icon: "home", source: "builtin", action: "nav:home" },
            { id: "nav:instances", title: "跳转到：实例", description: "管理游戏实例与 Mod", icon: "cube", source: "builtin", action: "nav:instances" },
            { id: "nav:downloads", title: "跳转到：下载游戏", description: "下载版本与整合包内容", icon: "download", source: "builtin", action: "nav:downloads" },
            { id: "nav:multiplayer", title: "跳转到：多人联机", description: "陶瓦联机创建或加入房间", icon: "wifi", source: "builtin", action: "nav:multiplayer" },
            { id: "nav:market", title: "跳转到：插件市场", description: "发现与安装官方及社区插件", icon: "package", source: "builtin", action: "nav:market" },
            { id: "nav:plugins", title: "跳转到：插件管理", description: "启停、配置与卸载插件", icon: "plug", source: "builtin", action: "nav:plugins" },
            { id: "nav:settings", title: "跳转到：设置", description: "下载、启动与外观偏好", icon: "settings", source: "builtin", action: "nav:settings" },
            { id: "plugins:openFolder", title: "打开插件目录", description: "在文件管理器中打开插件安装目录，方便开发调试", icon: "folder", source: "builtin", action: "plugins:openFolder" },
            { id: "plugins:refreshMarket", title: "刷新官方插件市场清单", description: "重新拉取并校验官方 plugins.json", icon: "refresh", source: "builtin", action: "plugins:refreshMarket" },
            { id: "plugins:reloadAll", title: "重新加载全部已启用插件", description: "重启全部插件后台 JS 运行时并刷新插件页面", icon: "bolt", source: "builtin", action: "plugins:reloadAll" }
        ]
    }

    function rebuildItems() {
        const q = searchField.text.trim().toLowerCase()
        const all = builtinList()
        const pluginCmds = backend.pluginManager.commandHub ? backend.pluginManager.commandHub.commands : []
        for (let i = 0; i < pluginCmds.length; ++i) {
            const c = pluginCmds[i]
            all.push({
                id: c.id,
                title: c.title || c.id,
                description: c.description || ("来自插件 " + c.pluginId),
                pluginLabel: c.pluginId,
                icon: "plug",
                source: "plugin"
            })
        }
        const filtered = []
        for (let i = 0; i < all.length; ++i) {
            const it = all[i]
            const hay = (it.id + " " + it.title + " " + (it.description || "") + " " + (it.pluginLabel || "")).toLowerCase()
            if (!q || hay.indexOf(q) !== -1) filtered.push(it)
        }
        items = filtered
        selectedIndex = 0
    }

    function openPalette() {
        searchField.text = ""
        rebuildItems()
        open()
        Qt.callLater(function () { searchField.forceActiveFocus() })
    }

    function executeCurrent() {
        if (selectedIndex < 0 || selectedIndex >= items.length) return
        executeItem(items[selectedIndex])
    }

    function executeItem(it) {
        if (!it) return
        close()
        if (it.source === "builtin") {
            dlg.actionRequested(it.action || it.id)
            return
        }
        const res = backend.pluginManager.commandHub.executeCommandDetailed(it.id, [])
        if (!res.ok) {
            dlg.commandExecuted("执行命令失败：" + (res.error || "未知错误"), true)
            return
        }
        if (typeof res.result === "string" && res.result.length > 0)
            dlg.commandExecuted(res.result.slice(0, 160), false)
    }

    onOpened: rebuildItems()

    background: Rectangle {
        radius: 14
        color: dlg.theme ? dlg.theme.surface : "#ffffff"
        border.width: 1
        border.color: dlg.theme ? dlg.theme.border : "#dddddd"
    }

    contentItem: ColumnLayout {
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 12
            Layout.topMargin: 14
            spacing: 10

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 40
                implicitHeight: 40
                radius: 9
                color: dlg.theme ? dlg.theme.field : "#f2f4f8"
                border.width: 1
                border.color: searchField.activeFocus
                    ? (dlg.theme ? dlg.theme.accent : "#2f6bed")
                    : (dlg.theme ? dlg.theme.border : "#d5d9e2")

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 8
                    Icon {
                        size: 17
                        name: "terminal"
                        color: dlg.theme ? dlg.theme.mutedText : "#666666"
                    }
                    TextField {
                        id: searchField
                        Layout.fillWidth: true
                        placeholderText: "输入命令名称、说明或插件 ID…"
                        color: dlg.theme ? dlg.theme.text : "#222222"
                        placeholderTextColor: dlg.theme ? dlg.theme.mutedText : "#888888"
                        background: Item {}
                        selectByMouse: true
                        onTextChanged: dlg.rebuildItems()
                        Keys.onDownPressed: {
                            if (dlg.selectedIndex < dlg.items.length - 1) dlg.selectedIndex++
                        }
                        Keys.onUpPressed: {
                            if (dlg.selectedIndex > 0) dlg.selectedIndex--
                        }
                        Keys.onReturnPressed: dlg.executeCurrent()
                        Keys.onEnterPressed: dlg.executeCurrent()
                    }
                    Text {
                        text: "Enter 执行"
                        color: dlg.theme ? dlg.theme.mutedText : "#888888"
                        font.pixelSize: 11
                    }
                }
            }

            AppButton {
                palette: dlg.theme
                compact: true
                variant: "ghost"
                iconName: "close"
                onClicked: dlg.close()
            }
        }

        ListView {
            id: listView
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            Layout.bottomMargin: 4
            clip: true
            model: dlg.items
            currentIndex: dlg.selectedIndex
            spacing: 4
            onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)

            delegate: Rectangle {
                required property var modelData
                required property int index
                width: listView.width
                height: 50
                radius: 8
                color: index === dlg.selectedIndex
                    ? (dlg.theme ? dlg.theme.accentSoft : "#e8f0ff")
                    : (rowHover.hovered && dlg.theme ? dlg.theme.field : "transparent")

                HoverHandler { id: rowHover }
                TapHandler { onTapped: dlg.executeItem(modelData) }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 10
                    Icon {
                        size: 17
                        name: modelData.icon || "terminal"
                        color: dlg.theme ? dlg.theme.accent : "#2f6bed"
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1
                        Text {
                            Layout.fillWidth: true
                            text: modelData.title
                            color: dlg.theme ? dlg.theme.text : "#222222"
                            font.pixelSize: 13
                            font.weight: Font.Medium
                            elide: Text.ElideRight
                        }
                        Text {
                            Layout.fillWidth: true
                            text: modelData.description || ""
                            color: dlg.theme ? dlg.theme.mutedText : "#666666"
                            font.pixelSize: 11
                            elide: Text.ElideRight
                            visible: text.length > 0
                        }
                    }
                    Text {
                        text: modelData.source === "plugin" ? ("插件 · " + modelData.pluginLabel) : "内置"
                        color: dlg.theme ? dlg.theme.mutedText : "#888888"
                        font.pixelSize: 11
                    }
                }
            }

            Text {
                anchors.centerIn: parent
                visible: dlg.items.length === 0
                text: "没有匹配的命令"
                color: dlg.theme ? dlg.theme.mutedText : "#888888"
                font.pixelSize: 13
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            Layout.bottomMargin: 10
            Text {
                Layout.fillWidth: true
                text: "快捷键 Ctrl+K / Ctrl+Shift+P · Esc 或点击外部关闭"
                color: dlg.theme ? dlg.theme.mutedText : "#888888"
                font.pixelSize: 11
            }
        }
    }
}
