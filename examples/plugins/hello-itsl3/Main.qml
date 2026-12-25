import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: root
    clip: true
    contentWidth: availableWidth

    readonly property color bgColor: appTheme ? appTheme.background : "#f4f5f7"
    readonly property color cardColor: appTheme ? appTheme.surface : "#ffffff"
    readonly property color textColor: appTheme ? appTheme.text : "#161a22"
    readonly property color subColor: appTheme ? appTheme.secondaryText : "#4d5563"
    readonly property color accentColor: appTheme ? appTheme.accent : "#2f6bed"
    readonly property color borderColor: appTheme ? appTheme.border : "#e4e7ee"

    property var instanceList: []
    property int clickCount: Number(host.getStorage("clicks", 0))

    Component.onCompleted: instanceList = host.getInstances()

    ColumnLayout {
        width: Math.min(root.availableWidth - 56, 900)
        x: 28
        y: 4
        spacing: 14

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: headerCol.implicitHeight + 32
            radius: 12
            color: root.cardColor
            border.width: 1
            border.color: root.borderColor

            ColumnLayout {
                id: headerCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 16
                spacing: 6
                Text {
                    text: (pluginInfo.name || "示例插件") + " · v" + (pluginInfo.version || "")
                    color: root.textColor
                    font.pixelSize: 18
                    font.weight: Font.Bold
                }
                Text {
                    Layout.fillWidth: true
                    text: "运行目录与启动器隔离：本页通过 host 上下文对象调用受控接口，当前账号：" + (host.currentAccountName() || "（未授权或未设置）")
                    color: root.subColor
                    font.pixelSize: 13
                    wrapMode: Text.Wrap
                }
                RowLayout {
                    spacing: 10
                    Button {
                        text: "刷新实例列表"
                        onClicked: root.instanceList = host.getInstances()
                    }
                    Button {
                        text: "点击计数（持久化存储）"
                        onClicked: {
                            root.clickCount += 1
                            host.setStorage("clicks", root.clickCount)
                        }
                    }
                    Text { text: "已点击 " + root.clickCount + " 次"; color: root.subColor; font.pixelSize: 13 }
                    Button {
                        text: "弹个提示"
                        onClicked: host.notify("你好，来自示例插件！")
                    }
                }
            }
        }

        Text {
            text: "实例列表（共 " + root.instanceList.length + " 个，需要 instances.read 权限）"
            color: root.textColor
            font.pixelSize: 15
            font.weight: Font.DemiBold
        }

        Repeater {
            model: root.instanceList
            delegate: Rectangle {
                required property var modelData
                Layout.fillWidth: true
                implicitHeight: 56
                radius: 10
                color: root.cardColor
                border.width: 1
                border.color: root.borderColor

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 10
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text { text: modelData.name; color: root.textColor; font.pixelSize: 14; font.weight: Font.Medium }
                        Text { text: "游戏版本 " + modelData.gameVersion + " · 加载器 " + (modelData.loader || "原版"); color: root.subColor; font.pixelSize: 12 }
                    }
                    Button {
                        text: "启动"
                        enabled: host.hasPermission("game.launch")
                        onClicked: host.launchInstance(modelData.id)
                    }
                }
            }
        }
    }
}
