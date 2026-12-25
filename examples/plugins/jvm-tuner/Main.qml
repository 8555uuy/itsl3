import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    readonly property var th: appTheme || ({})
    readonly property color cBg: th.background || "#f4f5f7"
    readonly property color cCard: th.surface || "#ffffff"
    readonly property color cAlt: th.field || "#f1f3f6"
    readonly property color cText: th.text || "#161a22"
    readonly property color cSub: th.secondaryText || "#4d5563"
    readonly property color cAccent: th.accent || "#2f6bed"
    readonly property color cBorder: th.border || "#e4e7ee"

    color: cBg
    clip: true

    property bool enabledHook: host.getStorage("enabledHook", false)
    property bool useG1Preset: host.getStorage("useG1Preset", true)
    property bool useLog4jGuard: host.getStorage("useLog4jGuard", true)
    property string onlyInstanceId: host.getStorage("onlyInstanceId", "")
    property string customJvm: host.getStorage("customJvm", "")
    property string customGame: host.getStorage("customGame", "")
    property string customEnv: host.getStorage("customEnv", "")
    property string statusText: "尚未启用钩子"

    function splitTokens(text) {
        var parts = String(text || "").split(/[\s\n\r]+/)
        var out = []
        for (var i = 0; i < parts.length; ++i) {
            var p = parts[i].trim()
            if (p.length > 0) out.push(p)
        }
        return out
    }

    function parseEnv(text) {
        var env = {}
        var lines = String(text || "").split(/[\r\n]+/)
        for (var i = 0; i < lines.length; ++i) {
            var line = lines[i].trim()
            if (line.length === 0 || line.charAt(0) === "#") continue
            var eq = line.indexOf("=")
            if (eq > 0) env[line.substring(0, eq).trim()] = line.substring(eq + 1)
        }
        return env
    }

    function applyHook() {
        host.setStorage("enabledHook", root.enabledHook)
        host.setStorage("useG1Preset", root.useG1Preset)
        host.setStorage("useLog4jGuard", root.useLog4jGuard)
        host.setStorage("onlyInstanceId", root.onlyInstanceId.trim())
        host.setStorage("customJvm", root.customJvm)
        host.setStorage("customGame", root.customGame)
        host.setStorage("customEnv", root.customEnv)

        if (!root.enabledHook) {
            host.unregisterLaunchHook()
            root.statusText = "已停用：游戏将按启动器原有参数启动"
            return
        }
        if (!host.hasPermission("launch.hook")) {
            root.statusText = "未获 launch.hook 权限，请在插件管理中检查权限授权"
            return
        }

        var jvmArgs = []
        if (root.useG1Preset) {
            jvmArgs.push("-XX:+UseG1GC", "-XX:MaxGCPauseMillis=100", "-XX:G1NewSizePercent=20", "-XX:G1MaxNewSizePercent=40")
        }
        if (root.useLog4jGuard) jvmArgs.push("-Dlog4j2.formatMsgNoLookups=true")
        jvmArgs = jvmArgs.concat(splitTokens(root.customJvm))

        var gameArgs = splitTokens(root.customGame)
        var envMap = parseEnv(root.customEnv)
        var targetId = root.onlyInstanceId.trim()

        host.unregisterLaunchHook()
        var ok = host.registerLaunchHook(function(ctx) {
            if (targetId.length > 0 && String(ctx.versionId) !== targetId) return {}
            return {
                jvmArgs: jvmArgs,
                gameArgs: gameArgs,
                environment: envMap
            }
        })
        root.statusText = ok
            ? (targetId.length > 0 ? "已启用：仅对实例「" + targetId + "」生效（共注入 " + jvmArgs.length + " 条 JVM 参数）"
                                   : "已启用：对全部实例生效（共注入 " + jvmArgs.length + " 条 JVM 参数）")
            : "钩子注册失败，请确认插件已获得 launch.hook 权限"
    }

    Component.onCompleted: applyHook()

    ScrollView {
        id: pageScroll
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            width: Math.min(pageScroll.availableWidth - 40, 860)
            x: 20
            y: 4
            spacing: 14

            Rectangle {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                implicitHeight: h1.implicitHeight + 28
                radius: 12
                color: root.cCard
                border.width: 1
                border.color: root.cBorder
                ColumnLayout {
                    id: h1
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 14
                    spacing: 8
                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            text: "JVM 参数调优助手"
                            color: root.cText
                            font.pixelSize: 18
                            font.weight: Font.Bold
                        }
                        Item { Layout.fillWidth: true }
                        Switch {
                            checked: root.enabledHook
                            text: checked ? "钩子已开启" : "钩子已关闭"
                            onToggled: { root.enabledHook = checked; root.applyHook() }
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        text: root.statusText + "。钩子随插件启用常驻，关闭插件页面不会失效，禁用插件立即失效。"
                        color: root.cSub
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "验证方式：到「实例」页对应实例 ⋯ 菜单 →「预览启动命令」，能看到下方注入的 JVM/游戏参数。"
                        color: root.cAccent
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                implicitHeight: fcol.implicitHeight + 28
                radius: 12
                color: root.cCard
                border.width: 1
                border.color: root.cBorder

                ColumnLayout {
                    id: fcol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 14
                    spacing: 10

                    CheckBox {
                        text: "G1GC 低暂停预设（MaxGCPauseMillis=100 等）"
                        checked: root.useG1Preset
                        onToggled: root.useG1Preset = checked
                    }
                    CheckBox {
                        text: "log4j2 安全参数（-Dlog4j2.formatMsgNoLookups=true）"
                        checked: root.useLog4jGuard
                        onToggled: root.useLog4jGuard = checked
                    }

                    Text { text: "仅对指定实例 ID 生效（留空对所有实例生效）：" ; color: root.cSub; font.pixelSize: 12 }
                    TextField {
                        Layout.fillWidth: true
                        placeholderText: "例如 1.20.1-fabric，可从快捷启动面板或实例页查看"
                        text: root.onlyInstanceId
                        onTextChanged: root.onlyInstanceId = text
                    }

                    Text { text: "额外 JVM 参数（空格或换行分隔，可留空）：" ; color: root.cSub; font.pixelSize: 12 }
                    TextArea {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 76
                        placeholderText: "例如：-XX:+UseStringDeduplication -Dfile.encoding=UTF-8"
                        text: root.customJvm
                        onTextChanged: root.customJvm = text
                    }

                    Text { text: "额外游戏参数（空格或换行分隔，可留空）：" ; color: root.cSub; font.pixelSize: 12 }
                    TextField {
                        Layout.fillWidth: true
                        placeholderText: "例如：--demo"
                        text: root.customGame
                        onTextChanged: root.customGame = text
                    }

                    Text { text: "环境变量（每行一条 KEY=VALUE，仅真实启动时注入，预览不展示）：" ; color: root.cSub; font.pixelSize: 12 }
                    TextArea {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 64
                        placeholderText: "__GL_THREADED_OPTIMIZATIONS=1"
                        text: root.customEnv
                        onTextChanged: root.customEnv = text
                    }

                    RowLayout {
                        spacing: 10
                        Button {
                            text: "保存并应用钩子"
                            highlighted: true
                            onClicked: root.applyHook()
                        }
                        Button {
                            text: "停用并清除钩子"
                            onClicked: { root.enabledHook = false; root.applyHook() }
                        }
                        Button {
                            text: "去实例页预览命令"
                            onClicked: host.navigate("instances")
                        }
                    }
                }
            }
        }
    }
}
