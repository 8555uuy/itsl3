import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import "../components"

Item {
    id: root
    property var theme
    signal navigateRequested(string pageId)

    FileDialog {
        id: pluginFileDialog
        title: "选择 .itslpack 插件包"
        nameFilters: ["itsl3 插件包 (*.itslpack *.zip)", "所有文件 (*)"]
        onAccepted: backend.pluginManager.installLocalPluginPackage(selectedFile.toString())
    }

    Dialog {
        id: uninstallDialog
        property string pluginId: ""
        property string pluginName: ""
        modal: true
        anchors.centerIn: parent
        width: Math.min(440, root.width - 80)
        padding: 22
        closePolicy: Popup.CloseOnEscape

        background: Rectangle {
            radius: 14
            color: root.theme.surface
            border.width: 1
            border.color: root.theme.border
        }

        contentItem: ColumnLayout {
            spacing: 14
            RowLayout {
                Layout.fillWidth: true
                spacing: 10
            Text {
                Layout.fillWidth: true
                text: "卸载插件「" + uninstallDialog.pluginName + "」？"
                color: root.theme.text
                font.pixelSize: 17
                font.weight: Font.Bold
                wrapMode: Text.Wrap
            }
                AppButton {
                    palette: root.theme
                    compact: true
                    variant: "ghost"
                    iconName: "close"
                    onClicked: uninstallDialog.close()
                }
            }
            Text {
                Layout.fillWidth: true
                text: "将删除插件程序文件、启用状态与本地存储数据，操作不可撤销。"
                color: root.theme.secondaryText
                font.pixelSize: 13
                wrapMode: Text.Wrap
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                spacing: 8
                AppButton {
                    palette: root.theme
                    variant: "ghost"
                    text: "取消"
                    onClicked: uninstallDialog.close()
                }
                AppButton {
                    palette: root.theme
                    variant: "danger"
                    text: "确认卸载"
                    onClicked: {
                        backend.pluginManager.uninstallPlugin(uninstallDialog.pluginId)
                        uninstallDialog.close()
                    }
                }
            }
        }
    }

    // 由 configSchema 自动生成的插件设置对话框（无需插件手写配置 QML）
    Dialog {
        id: configDialog
        property string pluginId: ""
        property string pluginTitle: ""
        property var fields: []
        property var values: ({})

        function openFor(modelData) {
            pluginId = modelData.id || ""
            pluginTitle = modelData.name || ""
            fields = (modelData.configSchema && modelData.configSchema.fields) ? modelData.configSchema.fields : []
            values = backend.pluginManager.getPluginConfig(pluginId)
            open()
        }

        Connections {
            target: backend.pluginManager
            function onPluginConfigChanged(id, key, value) {
                if (id === configDialog.pluginId && configDialog.opened) {
                    const next = Object.assign({}, configDialog.values)
                    next[key] = value
                    configDialog.values = next
                }
            }
        }

        modal: true
        anchors.centerIn: parent
        width: Math.min(560, root.width - 60)
        height: Math.min(580, root.height - 40)
        padding: 22
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            radius: 16
            color: root.theme.surface
            border.width: 1
            border.color: root.theme.border
        }

        contentItem: ColumnLayout {
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Text {
                        Layout.fillWidth: true
                        text: "插件设置 · " + configDialog.pluginTitle
                        color: root.theme.text
                        font.pixelSize: 17
                        font.weight: Font.Bold
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "更改立即生效并持久化保存，重启启动器后仍然保留。"
                        color: root.theme.mutedText
                        font.pixelSize: 12
                    }
                }
                AppButton {
                    palette: root.theme
                    compact: true
                    variant: "ghost"
                    iconName: "close"
                    onClicked: configDialog.close()
                }
            }

            ScrollView {
                id: cfgScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true

                ColumnLayout {
                    width: cfgScroll.availableWidth
                    spacing: 16

                    Repeater {
                        model: configDialog.fields
                        delegate: ColumnLayout {
                            id: fieldRow
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: 6

                            readonly property string fType: modelData.type || "text"
                            readonly property var savedVal: configDialog.values[modelData.key] !== undefined
                                                            ? configDialog.values[modelData.key] : modelData.default

                            RowLayout {
                                Layout.fillWidth: true
                                Text {
                                    text: fieldRow.modelData.label || fieldRow.modelData.key
                                    color: root.theme.text
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }
                                AppSwitch {
                                    visible: fieldRow.fType === "bool"
                                    palette: root.theme
                                    checked: fieldRow.savedVal === true
                                    onToggled: backend.pluginManager.setPluginConfigValue(
                                        configDialog.pluginId, fieldRow.modelData.key, checked)
                                }
                            }

                            Text {
                                visible: (fieldRow.modelData.description || "").length > 0
                                text: fieldRow.modelData.description || ""
                                color: root.theme.mutedText
                                font.pixelSize: 12
                                wrapMode: Text.Wrap
                                Layout.fillWidth: true
                            }

                            AppSpinBox {
                                visible: fieldRow.fType === "int"
                                palette: root.theme
                                from: fieldRow.modelData.min !== undefined ? fieldRow.modelData.min : 0
                                to: fieldRow.modelData.max !== undefined ? fieldRow.modelData.max : 100000
                                value: Number(fieldRow.savedVal || 0)
                                onValueModified: backend.pluginManager.setPluginConfigValue(
                                    configDialog.pluginId, fieldRow.modelData.key, value)
                            }

                            AppComboBox {
                                visible: fieldRow.fType === "choice"
                                palette: root.theme
                                Layout.fillWidth: true
                                model: fieldRow.modelData.options || []
                                textRole: "label"
                                currentIndex: {
                                    const opts = fieldRow.modelData.options || []
                                    for (let i = 0; i < opts.length; ++i)
                                        if (opts[i].value === fieldRow.savedVal) return i
                                    return 0
                                }
                                onActivated: function(index) {
                                    backend.pluginManager.setPluginConfigValue(
                                        configDialog.pluginId, fieldRow.modelData.key, model[index].value)
                                }
                            }

                            Field {
                                visible: fieldRow.fType === "text" && !fieldRow.modelData.multiline
                                palette: root.theme
                                Layout.fillWidth: true
                                echoMode: fieldRow.modelData.secret === true ? TextInput.Password : TextInput.Normal
                                text: String(fieldRow.savedVal !== undefined ? fieldRow.savedVal : "")
                                onEditingFinished: backend.pluginManager.setPluginConfigValue(
                                    configDialog.pluginId, fieldRow.modelData.key, text)
                            }

                            Rectangle {
                                visible: fieldRow.fType === "text" && fieldRow.modelData.multiline === true
                                Layout.fillWidth: true
                                implicitHeight: 110
                                radius: 8
                                color: root.theme.field
                                border.width: 1
                                border.color: root.theme.border

                                TextArea {
                                    id: multiInput
                                    anchors.fill: parent
                                    padding: 10
                                    text: String(fieldRow.savedVal !== undefined ? fieldRow.savedVal : "")
                                    color: root.theme.text
                                    font.pixelSize: 13
                                    wrapMode: Text.Wrap
                                    onEditingFinished: backend.pluginManager.setPluginConfigValue(
                                        configDialog.pluginId, fieldRow.modelData.key, text)
                                }
                            }
                        }
                    }

                    Text {
                        visible: configDialog.fields.length === 0
                        text: "该插件未提供配置字段。"
                        color: root.theme.mutedText
                        font.pixelSize: 13
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                AppButton {
                    palette: root.theme
                    variant: "primary"
                    text: "完成"
                    onClicked: configDialog.close()
                }
            }
        }
    }

    ScrollView {
        id: scroll
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth
        contentHeight: layout.implicitHeight

        ColumnLayout {
            id: layout
            x: 28
            y: 2
            width: scroll.availableWidth - 56
            spacing: 16

            AppCard {
                Layout.fillWidth: true
                palette: root.theme
                padding: 16

                ColumnLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 12

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12
                        Rectangle {
                            implicitWidth: 38
                            implicitHeight: 38
                            Layout.preferredWidth: 38
                            Layout.preferredHeight: 38
                            radius: 10
                            color: root.theme.accentSoft
                            Icon { anchors.centerIn: parent; name: "plug"; size: 19; color: root.theme.accentText }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Text { text: "插件管理"; color: root.theme.text; font.pixelSize: 16; font.weight: Font.Bold }
                            Text {
                                Layout.fillWidth: true
                                text: "DSH 风格纯后台插件与 QML 插件 · ctx 生命周期自动回收 · 权限分级与熔断保护"
                                color: root.theme.mutedText
                                font.pixelSize: 12
                                elide: Text.ElideRight
                            }
                        }
                    }

                    RowLayout {
                        spacing: 8
                        AppButton {
                            palette: root.theme
                            variant: "primary"
                            iconName: "plus"
                            text: "安装本地插件包"
                            onClicked: pluginFileDialog.open()
                        }
                        AppButton {
                            palette: root.theme
                            variant: "secondary"
                            iconName: "folder"
                            text: "打开插件目录"
                            onClicked: backend.pluginManager.openPluginsFolder()
                        }
                        AppButton {
                            palette: root.theme
                            variant: "primary"
                            iconName: "package"
                            text: "插件市场"
                            onClicked: root.navigateRequested("market")
                        }
                        AppButton {
                            palette: root.theme
                            variant: "secondary"
                            iconName: "wrench"
                            text: "恢复内置页面"
                            visible: backend.pluginManager.uiHub.overridePages.length > 0
                            onClicked: backend.pluginManager.restoreAllOverrides()
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: devRow.implicitHeight + 20
                        radius: 10
                        color: backend.pluginManager.developerMode
                               ? Qt.alpha(root.theme.danger, root.theme.dark ? 0.14 : 0.08)
                               : root.theme.field
                        RowLayout {
                            id: devRow
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.margins: 10
                            spacing: 12
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                RowLayout {
                                    spacing: 8
                                    Text { text: "开发者完全信任模式"; color: root.theme.text; font.pixelSize: 13; font.weight: Font.DemiBold }
                                    Badge {
                                        palette: root.theme
                                        visible: backend.pluginManager.developerMode
                                        text: "全部能力已放开"
                                        tone: "danger"
                                    }
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: "开启后所有已启用插件无视权限勾选获得全部能力（含 Shell 执行、全盘读写、端口监听与页面接管）；关闭后恢复按勾选权限运行"
                                    color: root.theme.mutedText
                                    font.pixelSize: 11
                                    wrapMode: Text.Wrap
                                }
                            }
                            AppSwitch {
                                palette: root.theme
                                checked: backend.pluginManager.developerMode
                                onToggled: backend.pluginManager.setDeveloperMode(checked)
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: arRow.implicitHeight + 20
                        radius: 10
                        color: root.theme.field
                        RowLayout {
                            id: arRow
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.margins: 10
                            spacing: 12
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                RowLayout {
                                    spacing: 8
                                    Text { text: "源码改动自动热重载"; color: root.theme.text; font.pixelSize: 13; font.weight: Font.DemiBold }
                                    Badge {
                                        palette: root.theme
                                        visible: backend.pluginManager.autoReloadCount > 0
                                        text: "已自动重载 " + backend.pluginManager.autoReloadCount + " 次"
                                        tone: "accent"
                                    }
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: "开启后监听插件代码目录，保存 main.js / plugin.json / 页面文件约半秒后自动重载对应插件（会自动重启其后台运行时与子进程）"
                                    color: root.theme.mutedText
                                    font.pixelSize: 11
                                    wrapMode: Text.Wrap
                                }
                            }
                            AppSwitch {
                                palette: root.theme
                                checked: backend.pluginManager.autoReload
                                onToggled: backend.pluginManager.setAutoReload(checked)
                            }
                        }
                    }

                    Callout {
                        Layout.fillWidth: true
                        palette: root.theme
                        icon: "shield"
                        text: "安全提示：插件与启动器同进程运行。默认模式下插件仅在被授予权限与目录白名单内活动，异常/超时有熔断保护；「插件管理」页永远不会被插件接管，保证你随时可禁用插件。"
                    }
                }
            }

            // 插件市场入口横幅（发现与安装插件统一在「插件市场」页）
            AppCard {
                Layout.fillWidth: true
                palette: root.theme
                padding: 16
                RowLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 12
                    Rectangle {
                        implicitWidth: 40
                        implicitHeight: 40
                        Layout.preferredWidth: 40
                        Layout.preferredHeight: 40
                        radius: 10
                        color: root.theme.accentSoft
                        Icon { anchors.centerIn: parent; name: "package"; size: 20; color: root.theme.accentText }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text { text: "寻找更多插件？前往插件市场"; color: root.theme.text; font.pixelSize: 14; font.weight: Font.DemiBold }
                        Text { text: "官方与社区源聚合、分类搜索、一键安装更新、自定义插件源与本地 .itslpack 导入"; color: root.theme.mutedText; font.pixelSize: 12 }
                    }
                    AppButton {
                        palette: root.theme
                        variant: "primary"
                        iconName: "arrowRight"
                        text: "打开插件市场"
                        onClicked: root.navigateRequested("market")
                    }
                }
            }

            // 已安装插件列表
            Text {
                text: "已安装插件（" + backend.pluginManager.plugins.length + "）"
                color: root.theme.text
                font.pixelSize: 15
                font.weight: Font.DemiBold
                Layout.topMargin: 2
            }

            AppCard {
                Layout.fillWidth: true
                visible: backend.pluginManager.plugins.length === 0
                palette: root.theme
                padding: 28
                ColumnLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 8
                    Icon { name: "plug"; size: 28; color: root.theme.mutedText; Layout.alignment: Qt.AlignHCenter }
                    Text {
                        text: "还没有安装插件"
                        color: root.theme.text
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                        Layout.alignment: Qt.AlignHCenter
                    }
                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        text: "点击上方「安装本地插件包」选择 .itslpack 文件。包内包含 plugin.json，以及入口 Main.qml（界面插件）或 main.js（纯后台插件）。"
                        color: root.theme.mutedText
                        font.pixelSize: 12
                    }
                }
            }

            Repeater {
                model: backend.pluginManager.plugins
                delegate: AppCard {
                    id: pluginCard
                    required property var modelData
                    Layout.fillWidth: true
                    palette: root.theme
                    padding: 16
                    readonly property string runtimeError: backend.pluginManager.runtimeErrors[modelData.id] || ""
                    readonly property bool isTripped: backend.pluginManager.trippedPlugins[modelData.id] !== undefined

                    ColumnLayout {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        spacing: 10

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12
                            Rectangle {
                                implicitWidth: 40
                                implicitHeight: 40
                                Layout.preferredWidth: 40
                                Layout.preferredHeight: 40
                                radius: 10
                                color: root.theme.accentSoft
                                Icon { anchors.centerIn: parent; name: modelData.icon || "plug"; size: 20; color: root.theme.accentText }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                RowLayout {
                                    spacing: 8
                                    Text { text: modelData.name; color: root.theme.text; font.pixelSize: 15; font.weight: Font.DemiBold }
                                    Badge { palette: root.theme; text: "v" + modelData.version; tone: "neutral" }
                                    Badge {
                                        palette: root.theme
                                        text: modelData.officialSigned ? "官方签名" : (modelData.sourceVerified ? "源签名已验" : "未签名")
                                        tone: modelData.officialSigned ? "green" : (modelData.sourceVerified ? "teal" : "amber")
                                    }
                                    Badge {
                                        palette: root.theme
                                        text: modelData.enabled ? "已启用" : "已停用"
                                        tone: modelData.enabled ? "accent" : "neutral"
                                    }
                                    Badge {
                                        palette: root.theme
                                        visible: modelData.hasPage !== true
                                        text: "后台插件"
                                        tone: "teal"
                                    }
                                    Badge {
                                        visible: pluginCard.isTripped
                                        palette: root.theme
                                        text: "已熔断暂停"
                                        tone: "danger"
                                    }
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: (modelData.description || "").length > 0
                                          ? modelData.description
                                          : ("插件 ID：" + modelData.id + (modelData.author ? " · " + modelData.author : ""))
                                    color: root.theme.secondaryText
                                    font.pixelSize: 12
                                    elide: Text.ElideRight
                                }
                            }
                            AppSwitch {
                                palette: root.theme
                                checked: modelData.enabled
                                onToggled: backend.pluginManager.setPluginEnabled(modelData.id, checked)
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            visible: (modelData.permissions || []).length > 0
                            spacing: 6
                            Text { text: "已授权："; color: root.theme.mutedText; font.pixelSize: 12 }
                            Repeater {
                                model: modelData.permissions || []
                                Badge { palette: root.theme; text: modelData; tone: "teal" }
                            }
                        }

                        Text {
                            visible: (modelData.main || "").length > 0
                            Layout.fillWidth: true
                            readonly property var stats: {
                                backend.pluginManager.plugins
                                return backend.pluginManager.pluginRuntimeStats(modelData.id)
                            }
                            text: stats.running
                                  ? ("后台脚本运行中 · 启动钩子 " + stats.hooks + " 条 · 事件订阅 " + stats.subscriptions + " 个")
                                  : "后台脚本未运行（启用插件或点击重新加载）"
                            color: stats.running ? root.theme.success : root.theme.mutedText
                            font.pixelSize: 12
                        }

                        Callout {
                            visible: pluginCard.runtimeError.length > 0
                            Layout.fillWidth: true
                            palette: root.theme
                            icon: "circleAlert"
                            text: "插件运行错误：" + pluginCard.runtimeError
                        }

                        RowLayout {
                            spacing: 8
                            AppButton {
                                palette: root.theme
                                compact: true
                                variant: "primary"
                                iconName: "refresh"
                                text: "恢复运行"
                                visible: pluginCard.isTripped
                                onClicked: backend.pluginManager.reloadPlugin(modelData.id)
                            }
                            AppButton {
                                palette: root.theme
                                compact: true
                                variant: pluginCard.isTripped ? "secondary" : "primary"
                                iconName: "external"
                                text: "打开插件页"
                                visible: modelData.hasPage === true
                                enabled: modelData.enabled
                                onClicked: root.navigateRequested("plugin:" + modelData.id)
                            }
                            AppButton {
                                palette: root.theme
                                compact: true
                                variant: "secondary"
                                iconName: "wrench"
                                text: "插件设置"
                                visible: modelData.hasConfig === true
                                onClicked: configDialog.openFor(modelData)
                            }
                            AppButton {
                                palette: root.theme
                                compact: true
                                visible: (modelData.main || "").length > 0 || pluginCard.runtimeError.length > 0
                                variant: "secondary"
                                iconName: "refresh"
                                text: "重新加载"
                                enabled: modelData.enabled
                                onClicked: backend.pluginManager.reloadPlugin(modelData.id)
                            }
                            Item { Layout.fillWidth: true }
                            AppButton {
                                palette: root.theme
                                compact: true
                                variant: "danger"
                                iconName: "trash"
                                text: "卸载"
                                onClicked: {
                                    uninstallDialog.pluginId = pluginCard.modelData.id
                                    uninstallDialog.pluginName = pluginCard.modelData.name
                                    uninstallDialog.open()
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
