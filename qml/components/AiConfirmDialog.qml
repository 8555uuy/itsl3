import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// AI 敏感工具调用全局确认弹窗（用户可在设置中关闭确认；插件停用或超时会自动拒绝）
Dialog {
    id: dlg

    property var theme
    property var aiHub
    readonly property var info: aiHub ? aiHub.currentConfirmation : ({ open: false })

    modal: true
    anchors.centerIn: parent
    width: Math.min(580, (parent ? parent.width : 1200) - 80)
    padding: 20
    closePolicy: Popup.CloseOnEscape

    background: Rectangle {
        radius: 12
        color: theme ? theme.surface : "#ffffff"
        border.width: 1
        border.color: theme ? theme.border : "#e4e7ee"
    }

    contentItem: ColumnLayout {
        spacing: 12
        RowLayout {
            spacing: 10
            Layout.fillWidth: true
            Rectangle {
                width: 36; height: 36; radius: 10
                color: theme ? Qt.alpha(theme.warning, 0.14) : "#fdf2e3"
                Icon { anchors.centerIn: parent; name: "circleAlert"; size: 19; color: theme ? theme.warning : "#d97706" }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Text { text: info.title || "AI 敏感操作确认"; color: theme ? theme.text : "#161a22"; font.pixelSize: 16; font.weight: Font.Bold }
                Text {
                    text: (info.pluginId || "") + " · 队列中还有 " + Number(info.queuedCount || 0) + " 项待确认"
                    color: theme ? theme.mutedText : "#7b8392"
                    font.pixelSize: 11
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
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: detailText.implicitHeight + 20
            radius: 8
            color: theme ? theme.field : "#f1f3f6"
            Text {
                id: detailText
                anchors.fill: parent
                anchors.margins: 10
                text: info.detail || ""
                color: theme ? theme.text : "#161a22"
                font.pixelSize: 12
                wrapMode: Text.WrapAnywhere
                textFormat: Text.PlainText
            }
        }
        Text {
            Layout.fillWidth: true
            text: "只允许本次执行。若不再希望每次确认，可在「设置 → AI 能力」关闭敏感操作确认。"
            color: theme ? theme.mutedText : "#7b8392"
            font.pixelSize: 11
            wrapMode: Text.Wrap
        }
    }

    footer: Item {
        implicitHeight: 46
        RowLayout {
            anchors.right: parent.right
            anchors.rightMargin: 20
            spacing: 8
            AppButton {
                palette: dlg.theme
                compact: true
                text: "拒绝"
                onClicked: if (dlg.aiHub) dlg.aiHub.respondConfirmation(String(dlg.info.id || ""), false)
            }
            AppButton {
                palette: dlg.theme
                compact: true
                variant: "primary"
                iconName: "check"
                text: "允许本次操作"
                onClicked: if (dlg.aiHub) dlg.aiHub.respondConfirmation(String(dlg.info.id || ""), true)
            }
        }
    }

    onClosed: {
        if (aiHub && info.open) aiHub.respondConfirmation(String(info.id || ""), false)
    }

    Connections {
        target: dlg.aiHub
        ignoreUnknownSignals: true
        function onCurrentConfirmationChanged() {
            const st = dlg.aiHub ? dlg.aiHub.currentConfirmation : ({ open: false })
            if (st.open && !dlg.opened) dlg.open()
            else if (!st.open && dlg.opened) dlg.close()
        }
    }
}
