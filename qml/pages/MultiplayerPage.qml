import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

Item {
    id: root
    property var theme
    readonly property var tc: backend.terracotta
    readonly property string stateName: (tc.state && tc.state.state) ? tc.state.state : "waiting"
    property bool logVisible: false
    property string playerName: ""
    property string defaultPublicNode: "udp://boi.de5.net:11010"
    property string publicNode: defaultPublicNode

    function loadPlayerName() {
        let saved = String(backend.setting("terracotta/player", "") || "").trim()
        if (saved.length === 0) {
            const list = backend.accounts || []
            for (let i = 0; i < list.length; ++i) {
                if (list[i].id === backend.currentAccountId) { saved = (list[i].name || "").toString().trim(); break }
            }
        }
        if (saved.length === 0) saved = "玩家"
        root.playerName = saved
        nameField.text = saved
    }

    function rememberPlayerName() {
        const name = nameField.text.trim()
        if (name.length > 0) {
            root.playerName = name
            backend.setSetting("terracotta/player", name)
        }
    }

    function stateLabel(s) {
        switch (s) {
        case "waiting": return "待机"
        case "host-scanning": return "正在查找局域网世界"
        case "host-starting": return "正在创建房间"
        case "host-ok": return "房间已就绪"
        case "guest-connecting": return "正在连接房主"
        case "guest-starting": return "正在建立连接"
        case "guest-ok": return "已加入房间"
        case "exception": return "连接异常"
        default: return s || "待机"
        }
    }

    function stateTone(s) {
        if (s === "host-ok" || s === "guest-ok") return "green"
        if (s === "exception") return "danger"
        if (s === "waiting") return "neutral"
        return "accent"
    }

    function exceptionText(type) {
        switch (type) {
        case 0: return "无法连接房主：房间可能已关闭，或网络不稳定"
        case 1: return "与房主的连接中断"
        case 2: return "加入方的联机核心崩溃"
        case 3: return "房主的联机核心崩溃"
        case 4: return "房主的 Minecraft 服务器已失联（房主退出了存档，房间已自动关闭）"
        case 5: return "联机核心内部协议错误，请查看日志"
        default: return "联机出现异常，请返回重试"
        }
    }

    function difficultyText(d) {
        switch (d) {
        case "EASIEST": return "极容易"
        case "SIMPLE": return "简单"
        case "MEDIUM": return "中等"
        case "TOUGH": return "较难"
        default: return "未知"
        }
    }

    function memberKind(kind) {
        if (kind === "HOST") return "房主"
        if (kind === "LOCAL") return "本机"
        return "好友"
    }

    Connections {
        target: root.tc
        function onRunningChanged() {
            if (root.tc.running) {
                root.logVisible = false
            } else if (root.logVisible) {
                root.tc.fetchLog()
            }
        }
        function onStateChanged() {
            if (root.tc.running && root.stateName === "exception" && !root.logVisible) {
                root.logVisible = true
                root.tc.fetchLog()
            }
        }
    }

    Component.onCompleted: {
        root.tc.refresh()
        root.loadPlayerName()
        root.publicNode = String(backend.setting("terracotta/publicNode", root.defaultPublicNode) || root.defaultPublicNode)
        publicNodeField.text = root.publicNode
    }

    ScrollView {
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            width: root.width - 56
            x: 28
            spacing: 14

            // 顶部：陶瓦联机核心状态与一键启动
            AppCard {
                Layout.fillWidth: true
                palette: root.theme
                tinted: true
                padding: 18

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 12

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12
                        Rectangle {
                            Layout.preferredWidth: 42
                            Layout.preferredHeight: 42
                            radius: 12
                            color: root.theme.accentSoft
                            Icon { anchors.centerIn: parent; name: "wifi"; size: 21; color: root.theme.accentText }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Text { text: "陶瓦联机"; color: root.theme.text; font.pixelSize: 18; font.weight: Font.Bold }
                            Text {
                                text: "不用端口映射、不用公网 IP：房主创建房间，把房间码发给好友，对方输入房间码就能进你的世界"
                                color: root.theme.secondaryText
                                font.pixelSize: 13
                                wrapMode: Text.Wrap
                                Layout.fillWidth: true
                            }
                        }
                        Badge {
                            palette: root.theme
                            text: root.tc.running ? "运行中"
                                  : root.tc.installing ? "准备中"
                                  : root.tc.coreReady ? "核心已就绪" : "核心未下载"
                            tone: root.tc.running ? "green"
                                  : root.tc.installing ? "accent"
                                  : root.tc.coreReady ? "teal" : "neutral"
                        }
                    }

                    // 未安装且未在下载：一键下载并启动
                    ColumnLayout {
                        visible: !root.tc.coreReady && !root.tc.installing
                        Layout.fillWidth: true
                        spacing: 10
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10
                            AppButton {
                                palette: root.theme
                                variant: "primary"
                                large: true
                                iconName: "download"
                                text: "下载核心并启动"
                                enabled: root.tc.supported
                                onClicked: {
                                    root.rememberPlayerName()
                                    root.tc.ensureAndStart()
                                }
                            }
                            Text {
                                Layout.fillWidth: true
                                text: root.tc.supported
                                      ? "首次使用会自动下载约 10 MB 的陶瓦联机核心（来自官方发布页，自动校验并解压），以后点击直接启动"
                                      : "当前平台暂不支持陶瓦联机（支持 Windows / Linux / macOS 的 x86_64 与 arm64）"
                                color: root.theme.mutedText
                                font.pixelSize: 12
                                wrapMode: Text.Wrap
                            }
                        }
                    }

                    // 下载 / 解压中
                    ColumnLayout {
                        visible: root.tc.installing
                        Layout.fillWidth: true
                        spacing: 8
                        AppProgress {
                            palette: root.theme
                            Layout.fillWidth: true
                            value: root.tc.progress
                            running: root.tc.progress <= 0
                        }
                        Text {
                            text: root.tc.progress > 0 && root.tc.progress < 100
                                  ? root.tc.status + "（" + root.tc.progress + "%）"
                                  : root.tc.status
                            color: root.theme.secondaryText
                            font.pixelSize: 12
                        }
                    }

                    // 核心已下载但未运行
                    RowLayout {
                        visible: root.tc.coreReady && !root.tc.running && !root.tc.installing
                        Layout.fillWidth: true
                        spacing: 10
                        AppButton {
                            palette: root.theme
                            variant: "primary"
                            large: true
                            iconName: "play"
                            text: "启动联机核心"
                            onClicked: {
                                root.rememberPlayerName()
                                root.tc.ensureAndStart()
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            text: "核心 v" + root.tc.coreVersion + " 已就绪，点击启动后即可创建或加入房间"
                            color: root.theme.mutedText
                            font.pixelSize: 12
                            wrapMode: Text.Wrap
                        }
                    }

                    // 核心运行中：显示状态与停止按钮
                    RowLayout {
                        visible: root.tc.running
                        Layout.fillWidth: true
                        spacing: 10
                        Badge {
                            palette: root.theme
                            text: root.stateLabel(root.stateName)
                            tone: root.stateTone(root.stateName)
                        }
                        Text {
                            Layout.fillWidth: true
                            text: "核心 v" + (root.tc.meta.version || root.tc.coreVersion)
                            color: root.theme.mutedText
                            font.pixelSize: 12
                        }
                        AppButton {
                            palette: root.theme
                            compact: true
                            variant: "ghost"
                            iconName: "power"
                            text: "停止核心"
                            onClicked: root.tc.stop()
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Text {
                            text: "联机核心：陶瓦联机 Terracotta（作者 burningtnt，AGPL-3.0）"
                            color: root.theme.mutedText
                            font.pixelSize: 11
                        }
                        AppButton {
                            palette: root.theme
                            compact: true
                            variant: "ghost"
                            iconName: "external"
                            text: "项目主页"
                            onClicked: backend.openUrl("https://github.com/burningtnt/Terracotta")
                        }
                        Item { Layout.fillWidth: true }
                    }
                }
            }

            // 待机：创建 / 加入房间
            AppCard {
                visible: root.tc.running && root.stateName === "waiting"
                Layout.fillWidth: true
                palette: root.theme
                padding: 18

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 14

                    Text { text: "开始联机"; color: root.theme.text; font.pixelSize: 16; font.weight: Font.Bold }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        Text {
                            text: "显示名"
                            color: root.theme.text
                            font.pixelSize: 13
                            Layout.preferredWidth: 64
                        }
                        Field {
                            id: nameField
                            palette: root.theme
                            Layout.preferredWidth: 240
                            placeholderText: "好友看到的名字"
                            onEditingFinished: root.rememberPlayerName()
                        }
                        Text {
                            Layout.fillWidth: true
                            text: "会显示在房间成员列表里，留空则使用默认名"
                            color: root.theme.mutedText
                            font.pixelSize: 12
                            wrapMode: Text.Wrap
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        Text {
                            text: "公共节点"
                            color: root.theme.text
                            font.pixelSize: 13
                            Layout.preferredWidth: 64
                        }
                        Field {
                            id: publicNodeField
                            palette: root.theme
                            Layout.preferredWidth: 240
                            placeholderText: root.defaultPublicNode
                            onEditingFinished: {
                                const v = text.trim() || root.defaultPublicNode
                                text = v
                                root.publicNode = v
                                backend.setSetting("terracotta/publicNode", v)
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            text: "核心内置默认节点已失效，默认使用社区节点。房主与好友须填同一个节点（备用：udp://225284.xyz:11010）"
                            color: root.theme.mutedText
                            font.pixelSize: 12
                            wrapMode: Text.Wrap
                        }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: root.theme.border }

                    // 房主
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        RowLayout {
                            spacing: 8
                            Icon { name: "globe"; size: 15; color: root.theme.accentText }
                            Text { text: "我是房主：创建房间"; color: root.theme.text; font.pixelSize: 14; font.weight: Font.DemiBold }
                        }
                        Text {
                            text: "先在 Minecraft 里进入存档 → 按 Esc 选择「对局域网开放」，再点下面的按钮。陶瓦联机会自动找到你开放的世界并生成房间码。"
                            color: root.theme.secondaryText
                            font.pixelSize: 12
                            wrapMode: Text.Wrap
                            Layout.fillWidth: true
                        }
                        RowLayout {
                            spacing: 10
                            AppButton {
                                palette: root.theme
                                variant: "primary"
                                iconName: "plus"
                                text: "创建房间"
                                onClicked: {
                                    root.rememberPlayerName()
                                    const node = publicNodeField.text.trim() || root.defaultPublicNode
                                    publicNodeField.text = node
                                    root.publicNode = node
                                    backend.setSetting("terracotta/publicNode", node)
                                    root.tc.hostRoom("", nameField.text, node)
                                }
                            }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: root.theme.border }

                    // 加入方
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        RowLayout {
                            spacing: 8
                            Icon { name: "arrowRight"; size: 15; color: root.theme.accentText }
                            Text { text: "加入好友的房间"; color: root.theme.text; font.pixelSize: 14; font.weight: Font.DemiBold }
                        }
                        Text {
                            text: "向房主要房间码（形如 U/XXXX-XXXX-XXXX-XXXX），填在下面后点「加入房间」。加入成功后在游戏「多人游戏」列表双击「陶瓦联机大厅」即可进入。"
                            color: root.theme.secondaryText
                            font.pixelSize: 12
                            wrapMode: Text.Wrap
                            Layout.fillWidth: true
                        }
                        RowLayout {
                            spacing: 10
                            Field {
                                id: roomField
                                palette: root.theme
                                Layout.preferredWidth: 300
                                icon: "lock"
                                placeholderText: "房间码，如 U/XXXX-XXXX-XXXX-XXXX"
                                onAccepted: joinButton.clicked()
                            }
                            AppButton {
                                id: joinButton
                                palette: root.theme
                                variant: "primary"
                                iconName: "arrowRight"
                                text: "加入房间"
                                onClicked: {
                                    root.rememberPlayerName()
                                    const node = publicNodeField.text.trim() || root.defaultPublicNode
                                    publicNodeField.text = node
                                    root.publicNode = node
                                    backend.setSetting("terracotta/publicNode", node)
                                    root.tc.joinRoom(roomField.text, nameField.text, node)
                                }
                            }
                        }
                    }
                }
            }

            // 房主：正在扫描局域网世界
            AppCard {
                visible: root.tc.running && root.stateName === "host-scanning"
                Layout.fillWidth: true
                palette: root.theme
                padding: 18
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    RowLayout {
                        spacing: 10
                        Icon { name: "wifi"; size: 18; color: root.theme.accentText }
                        Text { text: "正在等待你的世界开放局域网…"; color: root.theme.text; font.pixelSize: 15; font.weight: Font.DemiBold }
                    }
                    Text {
                        text: "请打开 Minecraft 并进入存档，按 Esc 选择「对局域网开放」。检测到后会自动创建房间并生成房间码。"
                        color: root.theme.secondaryText
                        font.pixelSize: 13
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }
                    AppButton {
                        palette: root.theme
                        variant: "ghost"
                        text: "取消"
                        onClicked: root.tc.leaveRoom()
                    }
                }
            }

            // 房主：正在创建房间
            AppCard {
                visible: root.tc.running && root.stateName === "host-starting"
                Layout.fillWidth: true
                palette: root.theme
                padding: 18
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    RowLayout {
                        spacing: 10
                        Icon { name: "globe"; size: 18; color: root.theme.accentText }
                        Text { text: "正在创建房间…"; color: root.theme.text; font.pixelSize: 15; font.weight: Font.DemiBold }
                    }
                    Text {
                        visible: (root.tc.state.room || "").length > 0
                        text: "房间码：" + (root.tc.state.room || "")
                        color: root.theme.text
                        font.family: root.theme.monoFamily
                        font.pixelSize: 15
                    }
                    Text {
                        text: "正在与公共节点建立连接，通常几秒内完成，请稍候。"
                        color: root.theme.secondaryText
                        font.pixelSize: 13
                    }
                    AppButton {
                        palette: root.theme
                        variant: "ghost"
                        text: "取消"
                        onClicked: root.tc.leaveRoom()
                    }
                }
            }

            // 房主：房间已就绪
            AppCard {
                visible: root.tc.running && root.stateName === "host-ok"
                Layout.fillWidth: true
                palette: root.theme
                padding: 18
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 12

                    RowLayout {
                        spacing: 8
                        Icon { name: "circleCheck"; size: 17; color: root.theme.success }
                        Text { text: "房间已就绪，等待好友加入"; color: root.theme.text; font.pixelSize: 16; font.weight: Font.Bold }
                    }

                    // 房间码
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 76
                        radius: 12
                        color: root.theme.accentSoft
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 18
                            anchors.rightMargin: 14
                            spacing: 12
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Text { text: "房间码（发给好友）"; color: root.theme.mutedText; font.pixelSize: 12 }
                                Text {
                                    text: root.tc.state.room || ""
                                    color: root.theme.text
                                    font.family: root.theme.monoFamily
                                    font.pixelSize: 22
                                    font.weight: Font.Bold
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                            }
                            AppButton {
                                palette: root.theme
                                variant: "primary"
                                iconName: "copy"
                                text: "复制房间码"
                                onClicked: {
                                    backend.copyText(root.tc.state.room || "")
                                    backend.notify("房间码已复制", false)
                                }
                            }
                        }
                    }

                    Text {
                        text: "好友在你的房间里打开陶瓦联机输入房间码加入，然后进入游戏，在「多人游戏」列表双击「陶瓦联机大厅」即可进入你的世界。请保持存档「对局域网开放」。"
                        color: root.theme.secondaryText
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }

                    ColumnLayout {
                        visible: (root.tc.state.profiles || []).length > 0
                        Layout.fillWidth: true
                        spacing: 6
                        Text { text: "房间成员（" + (root.tc.state.profiles || []).length + "）"; color: root.theme.text; font.pixelSize: 13; font.weight: Font.DemiBold }
                        Repeater {
                            model: root.tc.state.profiles || []
                            delegate: RowLayout {
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: 8
                                Icon { name: "user"; size: 14; color: root.theme.mutedText }
                                Text {
                                    text: modelData.name || "未知玩家"
                                    color: root.theme.text
                                    font.pixelSize: 13
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }
                                Badge {
                                    palette: root.theme
                                    text: root.memberKind(modelData.kind)
                                    tone: modelData.kind === "HOST" ? "accent" : modelData.kind === "GUEST" ? "green" : "neutral"
                                }
                            }
                        }
                    }

                    RowLayout {
                        spacing: 10
                        AppButton {
                            palette: root.theme
                            variant: "ghost"
                            iconName: "close"
                            text: "关闭房间"
                            onClicked: root.tc.leaveRoom()
                        }
                    }
                }
            }

            // 加入方：连接中
            AppCard {
                visible: root.tc.running && (root.stateName === "guest-connecting" || root.stateName === "guest-starting")
                Layout.fillWidth: true
                palette: root.theme
                padding: 18
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    RowLayout {
                        spacing: 10
                        Icon { name: "globe"; size: 18; color: root.theme.accentText }
                        Text {
                            text: root.stateName === "guest-connecting" ? "正在连接房主…" : "正在建立联机通道…"
                            color: root.theme.text
                            font.pixelSize: 15; font.weight: Font.DemiBold
                        }
                    }
                    Text {
                        text: "房间码：" + (root.tc.state.room || "")
                        color: root.theme.text
                        font.family: root.theme.monoFamily
                        font.pixelSize: 14
                    }
                    Text {
                        visible: root.stateName === "guest-starting"
                        text: "NAT 连接难度：" + root.difficultyText(root.tc.state.difficulty || "UNKNOWN")
                              + "。难度越高等待时间越长，保持网络畅通并稍等片刻。"
                        color: root.theme.secondaryText
                        font.pixelSize: 13
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }
                    AppButton {
                        palette: root.theme
                        variant: "ghost"
                        text: "取消"
                        onClicked: root.tc.leaveRoom()
                    }
                }
            }

            // 加入方：已加入
            AppCard {
                visible: root.tc.running && root.stateName === "guest-ok"
                Layout.fillWidth: true
                palette: root.theme
                padding: 18
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 12

                    RowLayout {
                        spacing: 8
                        Icon { name: "circleCheck"; size: 17; color: root.theme.success }
                        Text { text: "已加入房间"; color: root.theme.text; font.pixelSize: 16; font.weight: Font.Bold }
                    }

                    Text {
                        text: "现在进入 Minecraft，在「多人游戏」列表里双击「陶瓦联机大厅」即可进入房主的世界（从大厅加入会自动跳过正版验证）。"
                        color: root.theme.secondaryText
                        font.pixelSize: 13
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }

                    Rectangle {
                        visible: (root.tc.state.url || "").length > 0
                        Layout.fillWidth: true
                        Layout.preferredHeight: 58
                        radius: 10
                        color: root.theme.surfaceAlt
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 10
                            spacing: 10
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1
                                Text { text: "备用直连地址（大厅进不去时可手动添加服务器）"; color: root.theme.mutedText; font.pixelSize: 11 }
                                Text {
                                    text: root.tc.state.url || ""
                                    color: root.theme.text
                                    font.family: root.theme.monoFamily
                                    font.pixelSize: 14
                                }
                            }
                            AppButton {
                                palette: root.theme
                                compact: true
                                variant: "ghost"
                                iconName: "copy"
                                text: "复制"
                                onClicked: {
                                    backend.copyText(root.tc.state.url || "")
                                    backend.notify("直连地址已复制", false)
                                }
                            }
                        }
                    }

                    ColumnLayout {
                        visible: (root.tc.state.profiles || []).length > 0
                        Layout.fillWidth: true
                        spacing: 6
                        Text { text: "房间成员（" + (root.tc.state.profiles || []).length + "）"; color: root.theme.text; font.pixelSize: 13; font.weight: Font.DemiBold }
                        Repeater {
                            model: root.tc.state.profiles || []
                            delegate: RowLayout {
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: 8
                                Icon { name: "user"; size: 14; color: root.theme.mutedText }
                                Text {
                                    text: modelData.name || "未知玩家"
                                    color: root.theme.text
                                    font.pixelSize: 13
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }
                                Badge {
                                    palette: root.theme
                                    text: root.memberKind(modelData.kind)
                                    tone: modelData.kind === "HOST" ? "accent" : modelData.kind === "GUEST" ? "green" : "neutral"
                                }
                            }
                        }
                    }

                    RowLayout {
                        spacing: 10
                        AppButton {
                            palette: root.theme
                            variant: "ghost"
                            iconName: "close"
                            text: "离开房间"
                            onClicked: root.tc.leaveRoom()
                        }
                    }
                }
            }

            // 异常状态
            AppCard {
                visible: root.tc.running && root.stateName === "exception"
                Layout.fillWidth: true
                palette: root.theme
                padding: 18
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    RowLayout {
                        spacing: 8
                        Icon { name: "circleAlert"; size: 17; color: root.theme.danger }
                        Text { text: "联机连接异常"; color: root.theme.text; font.pixelSize: 15; font.weight: Font.Bold }
                    }
                    Text {
                        text: root.exceptionText(root.tc.state.type)
                        color: root.theme.secondaryText
                        font.pixelSize: 13
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }
                    RowLayout {
                        spacing: 10
                        AppButton {
                            palette: root.theme
                            variant: "primary"
                            text: "返回重试"
                            onClicked: root.tc.leaveRoom()
                        }
                        AppButton {
                            palette: root.theme
                            variant: "ghost"
                            iconName: "fileText"
                            text: "查看日志"
                            onClicked: {
                                root.logVisible = true
                                root.tc.fetchLog()
                            }
                        }
                    }
                }
            }

            // 运行日志
            AppCard {
                visible: root.tc.coreReady || root.tc.installing || root.tc.logText.length > 0
                Layout.fillWidth: true
                palette: root.theme
                padding: 16

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Text { text: "运行日志"; color: root.theme.text; font.pixelSize: 14; font.weight: Font.DemiBold }
                        Item { Layout.fillWidth: true }
                        AppButton {
                            palette: root.theme
                            compact: true
                            variant: "ghost"
                            iconName: "fileText"
                            text: root.logVisible ? "收起日志" : "查看日志"
                            onClicked: {
                                root.logVisible = !root.logVisible
                                if (root.logVisible) root.tc.fetchLog()
                            }
                        }
                        AppButton {
                            palette: root.theme
                            compact: true
                            variant: "ghost"
                            iconName: "refresh"
                            text: "刷新"
                            visible: root.logVisible
                            onClicked: root.tc.fetchLog()
                        }
                        AppButton {
                            palette: root.theme
                            compact: true
                            variant: "ghost"
                            iconName: "folder"
                            text: "打开核心文件夹"
                            onClicked: root.tc.openCoreFolder()
                        }
                    }

                    Rectangle {
                        visible: root.logVisible
                        Layout.fillWidth: true
                        Layout.preferredHeight: 220
                        radius: 8
                        color: root.theme.field

                        ScrollView {
                            id: logScroll
                            anchors.fill: parent
                            anchors.margins: 4
                            clip: true
                            contentWidth: availableWidth
                            TextArea {
                                width: logScroll.availableWidth
                                readOnly: true
                                selectByMouse: true
                                text: root.tc.logText.length > 0 ? root.tc.logText : "（暂无日志，启动核心或联机后点击「刷新」查看）"
                                wrapMode: TextArea.WrapAnywhere
                                padding: 9
                                color: root.theme.text
                                font.family: root.theme.monoFamily
                                font.pixelSize: 12
                                selectionColor: Qt.alpha(root.theme.accent, 0.3)
                                background: Item { }
                            }
                        }
                    }
                }
            }

            Text {
                visible: !root.tc.supported
                Layout.fillWidth: true
                text: "提示：陶瓦联机核心仅官方发布的平台（Windows / Linux / macOS / FreeBSD / Android）可用，当前设备的架构暂不在支持范围内。"
                color: root.theme.mutedText
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
        }
    }
}
