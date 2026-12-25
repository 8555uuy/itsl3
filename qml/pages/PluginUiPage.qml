import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components/pluginui"
import "../components"

// 承载声明式 UI 页面的 StackLayout 子项（对应侧边栏新页面或接管内置页面）
Item {
    id: root

    property string pageId: ""
    property string viewHandle: ""
    property var theme
    property var uiHub
    property bool isOverride: false

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 28
        anchors.rightMargin: 28
        anchors.topMargin: 20
        anchors.bottomMargin: 16
        spacing: 10

        Rectangle {
            visible: root.isOverride
            Layout.fillWidth: true
            implicitHeight: 34
            radius: 8
            color: root.theme ? root.theme.accentSoft : "#eaf1ff"

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 10
                spacing: 10
                Icon { name: "plug"; size: 14; color: root.theme ? root.theme.accent : "#2f6bed" }
                Text {
                    text: "本页面当前由插件提供（内置页面未被删除）"
                    color: root.theme ? root.theme.text : "#1b1f27"
                    font.pixelSize: 12
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                }
                AppButton {
                    palette: root.theme
                    compact: true
                    variant: "secondary"
                    text: "恢复内置页面"
                    onClicked: if (root.uiHub) root.uiHub.restoreAllOverrides()
                }
            }
        }

        PluginUiView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            palette: root.theme
            uiHub: root.uiHub
            handle: root.viewHandle
        }
    }
}
