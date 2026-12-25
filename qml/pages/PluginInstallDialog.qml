import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

// 全局共享的插件安装预览确认弹窗：市场安装、本地导入与第三方源安装统一走这里。
// 无论安装成功还是用户取消关闭，都会通知 pluginManager.notifyInstallFlowFinished 以推进批量更新队列。
Dialog {
    id: dlg
    parent: Overlay.overlay
    property var theme
    property var preview: ({})
    property var checkedMap: ({})
    property string errorText: ""
    property bool installSucceeded: false

    function openPreview(p) {
        preview = p || ({})
        const next = {}
        const list = preview.permissions || []
        for (let i = 0; i < list.length; ++i) next[list[i]] = true
        checkedMap = next
        installSucceeded = false
        errorText = (preview.ok === false && preview.error) ? String(preview.error) : ""
        open()
    }

    function approvedList() {
        const out = []
        const list = preview.permissions || []
        for (let i = 0; i < list.length; ++i)
            if (checkedMap[list[i]]) out.push(list[i])
        return out
    }

    onClosed: {
        backend.pluginManager.notifyInstallFlowFinished(installSucceeded)
    }

    modal: true
    anchors.centerIn: parent
    width: Math.min(620, parent ? parent.width - 48 : 620)
    height: Math.min(mainColumn.implicitHeight, parent ? parent.height - 40 : 700)
    padding: 0
    closePolicy: Popup.CloseOnEscape

    background: Rectangle {
        radius: 16
        color: dlg.theme ? dlg.theme.surface : "#ffffff"
        border.width: 1
        border.color: dlg.theme ? dlg.theme.border : "#e5e7eb"
    }

    contentItem: ColumnLayout {
        id: mainColumn
        spacing: 0

        ColumnLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 22
            Layout.rightMargin: 22
            Layout.topMargin: 18
            Layout.bottomMargin: 12
            spacing: 6

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Text {
                    Layout.fillWidth: true
                    text: "安装插件：" + (dlg.preview.name || "")
                    color: dlg.theme.text
                    font.pixelSize: 18
                    font.weight: Font.Bold
                    elide: Text.ElideRight
                }
                Badge {
                    palette: dlg.theme
                    visible: dlg.preview.officialSigned === true
                    text: "官方签名"
                    tone: "green"
                }
                Badge {
                    palette: dlg.theme
                    visible: dlg.preview.sourceVerified === true
                    text: "源签名已验"
                    tone: "teal"
                }
                Badge {
                    palette: dlg.theme
                    visible: dlg.preview.officialSigned !== true && dlg.preview.sourceVerified !== true
                    text: "未签名"
                    tone: "amber"
                }
                AppButton {
                    palette: dlg.theme
                    compact: true
                    variant: "ghost"
                    iconName: "close"
                    onClicked: dlg.close()
                }
                }
            Text {
                Layout.fillWidth: true
                text: (dlg.preview.id || "") + " · v" + (dlg.preview.version || "")
                      + ((dlg.preview.author || "").length > 0 ? " · 作者 " + dlg.preview.author : "")
                      + ((dlg.preview.sourceName || "").length > 0 ? " · 来源 " + dlg.preview.sourceName : "")
                color: dlg.theme.mutedText
                font.pixelSize: 12
                elide: Text.ElideRight
            }
            Text {
                visible: (dlg.preview.description || "").length > 0
                Layout.fillWidth: true
                text: dlg.preview.description || ""
                color: dlg.theme.secondaryText
                font.pixelSize: 13
                wrapMode: Text.Wrap
            }
        }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: dlg.theme.border }

        ScrollView {
            id: bodyScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 180
            Layout.preferredHeight: Math.min(430, permColumn.implicitHeight + 28)
            contentWidth: availableWidth
            clip: true

            ColumnLayout {
                id: permColumn
                x: 22
                y: 12
                width: bodyScroll.availableWidth - 44
                spacing: 10

                Callout {
                    Layout.fillWidth: true
                    palette: dlg.theme
                    icon: backend.pluginManager.developerMode ? "wrench" : "shield"
                    text: backend.pluginManager.developerMode
                          ? "开发者完全信任模式已开启：安装后该插件将在运行时获得全部插件能力。"
                          : ((dlg.preview.signatureStatus || "") + ((dlg.preview.officialSigned || dlg.preview.sourceVerified) ? "" : "。请确认插件来源可信。"))
                }

                Text {
                    Layout.fillWidth: true
                    text: "申请的权限（关闭某项后，对应接口将被拒绝）"
                    color: dlg.theme.text
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                }

                Text {
                    visible: (dlg.preview.permissionDetails || []).length === 0
                    text: "该插件未声明特殊权限。"
                    color: dlg.theme.mutedText
                    font.pixelSize: 12
                }

                Repeater {
                    model: dlg.preview.permissionDetails || []
                    delegate: Rectangle {
                        id: permRow
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: 58
                        radius: 9
                        color: permRow.modelData.riskLevel === "high"
                               ? Qt.alpha(dlg.theme.danger, dlg.theme.dark ? 0.13 : 0.07)
                               : dlg.theme.field

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            spacing: 10
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Text {
                                    text: permRow.modelData.title || ""
                                    color: dlg.theme.text
                                    font.pixelSize: 13
                                    font.weight: Font.Medium
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: permRow.modelData.description || ""
                                    color: dlg.theme.mutedText
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                }
                            }
                            Badge {
                                palette: dlg.theme
                                text: permRow.modelData.riskLevel === "high" ? "高危"
                                      : (permRow.modelData.riskLevel === "sensitive" ? "敏感" : "普通")
                                tone: permRow.modelData.riskLevel === "high" ? "danger"
                                      : (permRow.modelData.riskLevel === "sensitive" ? "amber" : "neutral")
                            }
                            AppSwitch {
                                palette: dlg.theme
                                checked: dlg.checkedMap[permRow.modelData.id] === true
                                onToggled: {
                                    const next = Object.assign({}, dlg.checkedMap)
                                    next[permRow.modelData.id] = checked
                                    dlg.checkedMap = next
                                }
                            }
                        }
                    }
                }

                Text {
                    visible: dlg.errorText.length > 0
                    Layout.fillWidth: true
                    text: dlg.errorText
                    color: dlg.theme.danger
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
            }
        }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: dlg.theme.border }

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 20
            Layout.rightMargin: 20
            Layout.topMargin: 10
            Layout.bottomMargin: 12
            spacing: 8
            Item { Layout.fillWidth: true }
            AppButton {
                palette: dlg.theme
                variant: "ghost"
                text: "取消"
                onClicked: dlg.close()
            }
            AppButton {
                palette: dlg.theme
                variant: "primary"
                iconName: "plus"
                text: "确认安装"
                enabled: dlg.preview.ok === true && dlg.preview.signatureInvalid !== true
                onClicked: {
                    const res = backend.pluginManager.installPluginPackage(
                                dlg.preview.packagePath, dlg.approvedList())
                    if (res.ok) {
                        dlg.installSucceeded = true
                        dlg.close()
                        backend.notify("插件「" + (res.name || "") + "」v" + (res.version || "") + " 安装成功", false)
                    } else {
                        dlg.errorText = res.error || "安装失败"
                    }
                }
            }
        }
    }
}
