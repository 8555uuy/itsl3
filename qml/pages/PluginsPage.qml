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
            Text {
                Layout.fillWidth: true
                text: "卸载插件「" + uninstallDialog.pluginName + "」？"
                color: root.theme.text
                font.pixelSize: 17
                font.weight: Font.Bold
                wrapMode: Text.Wrap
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

    Dialog {
        id: installDialog
        property var preview: ({})
        property var checkedMap: ({})
        property string errorText: ""

        function openPreview(p) {
            preview = p || ({})
            const next = {}
            const list = p.permissions || []
            for (let i = 0; i < list.length; ++i) next[list[i]] = true
            checkedMap = next
            errorText = ""
            open()
        }

        function approvedList() {
            const out = []
            const list = preview.permissions || []
            for (let i = 0; i < list.length; ++i)
                if (checkedMap[list[i]]) out.push(list[i])
            return out
        }

        modal: true
        anchors.centerIn: parent
        width: Math.min(600, root.width - 80)
        padding: 0
        closePolicy: Popup.CloseOnEscape

        background: Rectangle {
            radius: 16
            color: root.theme.surface
            border.width: 1
            border.color: root.theme.border
        }

        contentItem: ColumnLayout {
            spacing: 0

            ColumnLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 22
                Layout.rightMargin: 22
                Layout.topMargin: 20
                Layout.bottomMargin: 14
                spacing: 6

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    Text {
                        Layout.fillWidth: true
                        text: "安装插件：" + (installDialog.preview.name || "")
                        color: root.theme.text
                        font.pixelSize: 18
                        font.weight: Font.Bold
                        elide: Text.ElideRight
                    }
                    Badge {
                        palette: root.theme
                        visible: installDialog.preview.officialSigned === true
                        text: "官方签名"
                        tone: "green"
                    }
                    Badge {
                        palette: root.theme
                        visible: installDialog.preview.officialSigned !== true
                        text: "未签名"
                        tone: "amber"
                    }
                }
                Text {
                    Layout.fillWidth: true
                    text: (installDialog.preview.id || "") + " · v" + (installDialog.preview.version || "")
                          + ((installDialog.preview.author || "").length > 0 ? " · 作者 " + installDialog.preview.author : "")
                    color: root.theme.mutedText
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }
                Text {
                    visible: (installDialog.preview.description || "").length > 0
                    Layout.fillWidth: true
                    text: installDialog.preview.description || ""
                    color: root.theme.secondaryText
                    font.pixelSize: 13
                    wrapMode: Text.Wrap
                }
            }

            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: root.theme.border }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 22
                Layout.rightMargin: 22
                Layout.topMargin: 14
                Layout.bottomMargin: 16
                spacing: 12

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: sigText.implicitHeight + 22
                    radius: 9
                    color: installDialog.preview.officialSigned
                           ? Qt.alpha(root.theme.success, root.theme.dark ? 0.16 : 0.10)
                           : Qt.alpha(root.theme.warning, root.theme.dark ? 0.16 : 0.10)
                    Text {
                        id: sigText
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.margins: 11
                        text: (installDialog.preview.signatureStatus || "")
                              + (installDialog.preview.officialSigned ? "" : "。插件 QML 不是沙箱，请确认来源可信后再继续。")
                        color: installDialog.preview.officialSigned ? root.theme.success : root.theme.warning
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: "申请的权限（关闭某项后，插件调用对应接口将被拒绝）"
                    color: root.theme.text
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                }

                Text {
                    visible: (installDialog.preview.permissionDetails || []).length === 0
                    text: "该插件未声明特殊权限（仅可使用基础界面与插件内存储）。"
                    color: root.theme.mutedText
                    font.pixelSize: 12
                }

                Repeater {
                    model: installDialog.preview.permissionDetails || []
                    delegate: Rectangle {
                        id: permRow
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: 58
                        radius: 9
                        color: root.theme.field

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            spacing: 10
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Text {
                                    text: permRow.modelData.title
                                    color: root.theme.text
                                    font.pixelSize: 13
                                    font.weight: Font.Medium
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: permRow.modelData.description
                                    color: root.theme.mutedText
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                }
                            }
                            AppSwitch {
                                palette: root.theme
                                checked: installDialog.checkedMap[permRow.modelData.id] === true
                                onToggled: {
                                    const next = Object.assign({}, installDialog.checkedMap)
                                    next[permRow.modelData.id] = checked
                                    installDialog.checkedMap = next
                                }
                            }
                        }
                    }
                }

                Text {
                    visible: installDialog.errorText.length > 0
                    Layout.fillWidth: true
                    text: installDialog.errorText
                    color: root.theme.danger
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
            }

            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: root.theme.border }

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 20
                Layout.rightMargin: 20
                Layout.topMargin: 12
                Layout.bottomMargin: 14
                spacing: 8
                Item { Layout.fillWidth: true }
                AppButton {
                    palette: root.theme
                    variant: "ghost"
                    text: "取消"
                    onClicked: installDialog.close()
                }
                AppButton {
                    palette: root.theme
                    variant: "primary"
                    iconName: "plus"
                    text: "确认安装"
                    enabled: installDialog.preview.ok === true && installDialog.preview.signatureInvalid !== true
                    onClicked: {
                        const res = backend.pluginManager.installPluginPackage(
                                    installDialog.preview.packagePath, installDialog.approvedList())
                        if (res.ok) {
                            installDialog.close()
                            root.navigateRequested(res.pageId)
                        } else {
                            installDialog.errorText = res.error || "安装失败"
                        }
                    }
                }
            }
        }
    }

    Connections {
        target: backend.pluginManager
        function onPluginInstallPreviewReady(preview) {
            installDialog.openPreview(preview)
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
                                text: "统一 .itslpack 插件包：QML 声明式界面、权限确认、Ed25519 官方签名校验"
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
                            variant: "ghost"
                            iconName: "refresh"
                            text: backend.pluginManager.registryBusy ? "正在刷新…" : "刷新官方源"
                            enabled: !backend.pluginManager.registryBusy
                            onClicked: backend.pluginManager.refreshOfficialRegistry()
                        }
                    }

                    Callout {
                        Layout.fillWidth: true
                        palette: root.theme
                        icon: "shield"
                        text: "安全提示：QML 插件并非沙箱，可以绘制任意界面。插件不会直接获得启动器 backend 对象，敏感操作需经 host 权限检查；第三方未签名插件请务必确认来源可信。"
                    }
                }
            }

            // 官方插件源（有数据或加载中时展示）
            AppCard {
                Layout.fillWidth: true
                visible: backend.pluginManager.officialPlugins.length > 0 || backend.pluginManager.registryBusy
                palette: root.theme
                padding: 16

                ColumnLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: "官方插件源"; color: root.theme.text; font.pixelSize: 15; font.weight: Font.Bold }
                        Item { Layout.fillWidth: true }
                        Text {
                            text: backend.pluginManager.registryStatus
                            color: root.theme.mutedText
                            font.pixelSize: 12
                        }
                    }

                    Repeater {
                        model: backend.pluginManager.officialPlugins
                        delegate: Rectangle {
                            required property var modelData
                            Layout.fillWidth: true
                            implicitHeight: officialRow.implicitHeight + 24
                            radius: 10
                            color: root.theme.field

                            RowLayout {
                                id: officialRow
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.margins: 12
                                spacing: 12
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 3
                                    RowLayout {
                                        spacing: 8
                                        Text { text: modelData.name; color: root.theme.text; font.pixelSize: 14; font.weight: Font.DemiBold }
                                        Badge { palette: root.theme; text: "v" + modelData.version; tone: "accent" }
                                        Badge { palette: root.theme; text: "官方签名"; tone: "green" }
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData.description || ""
                                        color: root.theme.secondaryText
                                        font.pixelSize: 12
                                        elide: Text.ElideRight
                                    }
                                }
                                AppButton {
                                    palette: root.theme
                                    compact: true
                                    variant: modelData.installed ? "secondary" : "primary"
                                    enabled: !backend.pluginManager.installBusy
                                    text: backend.pluginManager.installBusy ? "下载中…"
                                            : (modelData.installed ? "重新安装/更新" : "下载安装")
                                    onClicked: backend.pluginManager.installOfficialPlugin(modelData.id)
                                }
                            }
                        }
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
                        text: "点击上方「安装本地插件包」选择 .itslpack 文件。包内根目录（或单层文件夹内）包含 plugin.json 与入口 Main.qml 即可。"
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
                                        text: modelData.officialSigned ? "官方签名" : "未签名"
                                        tone: modelData.officialSigned ? "green" : "amber"
                                    }
                                    Badge {
                                        palette: root.theme
                                        text: modelData.enabled ? "已启用" : "已停用"
                                        tone: modelData.enabled ? "accent" : "neutral"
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

                        Callout {
                            visible: pluginCard.runtimeError.length > 0
                            Layout.fillWidth: true
                            palette: root.theme
                            icon: "circleAlert"
                            text: "页面加载失败：" + pluginCard.runtimeError
                        }

                        RowLayout {
                            spacing: 8
                            AppButton {
                                palette: root.theme
                                compact: true
                                variant: "primary"
                                iconName: "external"
                                text: "打开插件页"
                                enabled: modelData.enabled
                                onClicked: root.navigateRequested("plugin:" + modelData.id)
                            }
                            AppButton {
                                palette: root.theme
                                compact: true
                                visible: pluginCard.runtimeError.length > 0
                                variant: "secondary"
                                iconName: "refresh"
                                text: "重试加载"
                                onClicked: backend.pluginManager.retryPluginPage(modelData.id)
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
