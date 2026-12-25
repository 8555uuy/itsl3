import QtQuick
import QtQuick.Layouts
import "../components"
import itsl3.plugins 1.0

Item {
    id: root
    property var theme
    property var pluginData
    readonly property string pageId: pluginData ? pluginData.pageId : ""
    readonly property string pluginId: pluginData ? pluginData.pluginId : ""
    readonly property string runtimeError: backend.pluginManager.runtimeErrors[pluginId] || ""

    PluginView {
        id: pluginView
        anchors.fill: parent
        visible: root.runtimeError.length === 0
        source: root.pluginData ? pluginData.url : ""
        hostApi: root.pluginId.length > 0 ? backend.pluginManager.hostApiForPlugin(root.pluginId) : null
        pluginInfo: root.pluginData || ({})
        themeObject: root.theme
        pluginContext: {
            backend.pluginManager.plugins
            return backend.pluginManager.contextApiForPlugin(root.pluginId)
        }
        onLoadFailed: function(message) {
            backend.pluginManager.reportRuntimeError(root.pluginId, message)
        }

        Connections {
            target: backend.pluginManager
            function onRetryRequested(id) {
                if (id === root.pluginId) pluginView.reload()
            }
        }
    }

    // 加载失败熔断卡片：不展示半残页面，允许重试或停用
    Rectangle {
        anchors.fill: parent
        anchors.margins: 28
        visible: root.runtimeError.length > 0
        radius: 12
        color: theme ? theme.surface : "#ffffff"
        border.width: 1
        border.color: theme ? theme.border : "#e4e7ee"

        ColumnLayout {
            anchors.centerIn: parent
            width: Math.min(parent.width - 64, 620)
            spacing: 12

            RowLayout {
                spacing: 10
                Icon { name: "circleAlert"; size: 24; color: theme ? theme.danger : "#dc3d43" }
                Text {
                    Layout.fillWidth: true
                    text: "插件「" + (root.pluginData ? root.pluginData.title : root.pluginId) + "」加载失败"
                    color: theme ? theme.text : "#161a22"
                    font.pixelSize: 18
                    font.weight: Font.Bold
                    wrapMode: Text.Wrap
                }
            }

            Text {
                Layout.fillWidth: true
                text: root.runtimeError
                color: theme ? theme.secondaryText : "#4d5563"
                font.pixelSize: 13
                font.family: theme ? theme.monoFamily : "monospace"
                wrapMode: Text.Wrap
                maximumLineCount: 10
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }

            RowLayout {
                spacing: 8
                Layout.topMargin: 4
                AppButton {
                    palette: theme
                    variant: "primary"
                    iconName: "refresh"
                    text: "重试加载"
                    onClicked: backend.pluginManager.retryPluginPage(root.pluginId)
                }
                AppButton {
                    palette: theme
                    variant: "secondary"
                    text: "停用插件"
                    onClicked: backend.pluginManager.setPluginEnabled(root.pluginId, false)
                }
                AppButton {
                    palette: theme
                    variant: "ghost"
                    text: "返回插件管理"
                    onClicked: backend.pluginManager.navigateToManager()
                }
            }
        }
    }
}
