import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

Item {
    id: root
    property var theme
    signal navigateRequested(string page)

    ScrollView {
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            width: root.width - 56
            x: 28
            spacing: 12

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Text { text: "任务中心"; color: root.theme.text; font.pixelSize: 18; font.weight: Font.Bold }
                Text { text: "所有下载、安装、修复与备份任务集中在这里，失败的任务可以在这里直接重试"; color: root.theme.mutedText; font.pixelSize: 12 }
            }

            Repeater {
                model: backend.tasksCenter
                delegate: AppCard {
                    required property var modelData
                    Layout.fillWidth: true
                    padding: 14

                    ColumnLayout {
                        width: parent.width
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            Rectangle {
                                Layout.preferredWidth: 30
                                Layout.preferredHeight: 30
                                radius: 9
                                color: modelData.failed ? Qt.alpha(root.theme.danger, 0.12)
                                       : modelData.status === "paused" ? Qt.alpha(root.theme.warning, 0.14)
                                       : root.theme.accentSoft
                                Icon {
                                    anchors.centerIn: parent
                                    name: modelData.failed ? "info" : "download"
                                    size: 15
                                    color: modelData.failed ? root.theme.danger
                                           : modelData.status === "paused" ? root.theme.warning
                                           : root.theme.accentText
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Text {
                                    text: modelData.title
                                    color: root.theme.text
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideMiddle
                                    Layout.fillWidth: true
                                }
                                Text {
                                    visible: (modelData.detail || "").length > 0
                                    text: modelData.detail || ""
                                    color: modelData.failed ? root.theme.danger : root.theme.mutedText
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                    Layout.fillWidth: true
                                }
                            }

                            Badge {
                                palette: root.theme
                                text: modelData.failed ? "失败"
                                      : modelData.status === "paused" ? "已暂停" : "进行中"
                                tone: modelData.failed ? "danger"
                                      : modelData.status === "paused" ? "amber" : "accent"
                            }
                        }

                        // 进度条（progress >= 0 时显示）
                        Rectangle {
                            visible: !modelData.failed && modelData.progress >= 0
                            Layout.fillWidth: true
                            implicitHeight: 6
                            radius: 3
                            color: root.theme.surfaceAlt
                            Rectangle {
                                width: parent.width * Math.min(100, Math.max(0, modelData.progress)) / 100
                                height: parent.height
                                radius: 3
                                color: root.theme.accent
                                Behavior on width { NumberAnimation { duration: root.theme.reduceMotion ? 0 : 150 } }
                            }
                        }

                        // 文本进度（无百分比时显示阶段描述）
                        Text {
                            visible: !modelData.failed && modelData.progress < 0
                            text: "正在处理，完成后会自动通知"
                            color: root.theme.mutedText
                            font.pixelSize: 12
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            visible: modelData.failed || modelData.status === "running" || modelData.status === "paused"

                            AppButton {
                                visible: modelData.failed
                                palette: root.theme
                                compact: true
                                variant: "primary"
                                text: "重试"
                                onClicked: {
                                    // 让任务中心的重试作用于该失败类型
                                    backend.runNoticeAction("retry")
                                }
                            }
                            AppButton {
                                palette: root.theme
                                compact: true
                                variant: "ghost"
                                text: modelData.failed ? "打开日志" : "去处理"
                                onClicked: {
                                    if (modelData.failed) backend.runNoticeAction("openLogs")
                                    else root.navigateRequested(modelData.gotoPage)
                                }
                            }
                            Item { Layout.fillWidth: true }
                        }
                    }
                }
            }

            // 空状态
            AppCard {
                Layout.fillWidth: true
                padding: 20
                visible: backend.tasksCenter.length === 0
                ColumnLayout {
                    width: parent.width
                    spacing: 6
                    Text {
                        text: "当前没有进行中的任务"
                        color: root.theme.text
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                    }
                    Text {
                        text: "安装版本、下载 Mod、检查修复、备份实例和 Java 下载都会显示在这里；任务失败时会保留失败原因，可以一键重试。"
                        color: root.theme.mutedText
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }
                }
            }
        }
    }
}
