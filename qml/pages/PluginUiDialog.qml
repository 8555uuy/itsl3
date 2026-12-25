import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components/pluginui"
import "../components"

// 插件声明式弹窗宿主：显示 ctx.ui.openDialog 或插槽按钮触发的当前活动视图
Dialog {
    id: dlg

    property var theme
    property var uiHub
    property string currentHandle: ""
    property string dialogTitle: "插件弹窗"

    modal: true
    anchors.centerIn: parent
    width: Math.min(700, (parent ? parent.width : 1200) - 60)
    padding: 0
    closePolicy: Popup.CloseOnEscape

    background: Rectangle {
        radius: 14
        color: theme ? theme.surface : "#ffffff"
        border.width: 1
        border.color: theme ? theme.border : "#e4e7ee"
    }

    header: Item {
        implicitHeight: 54
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 20
            anchors.rightMargin: 14
            spacing: 10
            Text {
                text: dlg.dialogTitle
                color: theme ? theme.text : "#161a22"
                font.pixelSize: 16
                font.weight: Font.Bold
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            AppButton {
                palette: dlg.theme
                compact: true
                variant: "ghost"
                iconName: "close"
                onClicked: dlg.close()
            }
        }
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: theme ? theme.border : "#e4e7ee"
        }
    }

    contentItem: Item {
        implicitHeight: 440
        PluginUiView {
            anchors.fill: parent
            anchors.margins: 18
            palette: dlg.theme
            uiHub: dlg.uiHub
            handle: dlg.currentHandle
        }
    }

    function syncFromHub() {
        if (!uiHub) return
        const d = uiHub.activeDialog
        if (d && d.open) {
            currentHandle = d.handle
            dialogTitle = d.title || "插件弹窗"
            if (!dlg.opened) dlg.open()
        } else if (dlg.opened) {
            dlg.close()
        }
    }

    onOpened: syncFromHub()
    onClosed: {
        if (uiHub && uiHub.activeDialog && uiHub.activeDialog.open) uiHub.closeDialog()
    }

    Connections {
        target: dlg.uiHub
        ignoreUnknownSignals: true
        function onActiveDialogChanged() { dlg.syncFromHub() }
    }
}
