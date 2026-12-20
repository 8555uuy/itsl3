import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

Item {
    id: root
    property var theme
    property bool includeEnvironment: true

    ScrollView {
        id: scroll
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth
        contentHeight: layout.implicitHeight

        ColumnLayout {
            Layout.maximumWidth: 100000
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
                    spacing: 14

                    RowLayout {
    Layout.maximumWidth: 100000
                        spacing: 10
                        Layout.fillWidth: true
                        Rectangle {
                            implicitWidth: 36
                            implicitHeight: 36
                            Layout.preferredWidth: 36
                            Layout.preferredHeight: 36
                            radius: 10
                            color: root.theme.accentSoft
                            Icon { anchors.centerIn: parent; name: "message"; size: 18; color: root.theme.accentText }
                        }
                        ColumnLayout {
                            Layout.maximumWidth: 100000
                            spacing: 1
                            Layout.fillWidth: true
                            Text { text: "提交问题到 GitHub Issues"; color: root.theme.text; font.pixelSize: 16; font.weight: Font.Bold }
                            Text {
                                text: "点击提交后会打开浏览器并预填 Issue，请检查内容、移除令牌等隐私信息后再确认提交"
                                color: root.theme.mutedText
                                font.pixelSize: 12
                                wrapMode: Text.Wrap
                                Layout.fillWidth: true
                            }
                        }
                        Badge {
                            palette: root.theme
                            text: "预填草稿"
                            tone: "accent"
                            Layout.alignment: Qt.AlignTop
                        }
                    }


                    RowLayout {
    Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        spacing: 14
                        ColumnLayout {
                            Layout.maximumWidth: 100000
                            Layout.preferredWidth: 220
                            spacing: 6
                            Text { text: "问题类型"; color: root.theme.secondaryText; font.pixelSize: 12; font.weight: Font.DemiBold }
                            AppComboBox {
                                id: type
                                palette: root.theme
                                Layout.fillWidth: true
                                model: ["启动失败", "下载失败", "Mod 冲突", "界面异常", "功能建议", "其他"]
                            }
                        }
                        ColumnLayout {
                            Layout.maximumWidth: 100000
                            Layout.fillWidth: true
                            spacing: 6
                            Text { text: "标题"; color: root.theme.secondaryText; font.pixelSize: 12; font.weight: Font.DemiBold }
                            Field {
                                id: title
                                palette: root.theme
                                Layout.fillWidth: true
                                placeholderText: "用一句话概括遇到的问题"
                            }
                        }
                    }

                    ColumnLayout {
                        Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        spacing: 6
                        Text { text: "问题描述"; color: root.theme.secondaryText; font.pixelSize: 12; font.weight: Font.DemiBold }
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 108
                            radius: 8
                            color: root.theme.field
                            border.width: 1
                            border.color: description.activeFocus ? root.theme.accent : "transparent"

                            ScrollView {
                                anchors.fill: parent
                                anchors.margins: 4
                                clip: true
                                TextArea {
                                    id: description
                                    width: parent.width
                                    wrapMode: TextArea.Wrap
                                    padding: 8
                                    placeholderText: "发生了什么？期望的结果是什么？"
                                    color: root.theme.text
                                    placeholderTextColor: root.theme.mutedText
                                    font.pixelSize: 14
                                    selectionColor: Qt.alpha(root.theme.accent, 0.3)
                                    background: Item { }
                                }
                            }
                        }
                    }

                    ColumnLayout {
                        Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        spacing: 6
                        Text { text: "复现步骤"; color: root.theme.secondaryText; font.pixelSize: 12; font.weight: Font.DemiBold }
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 118
                            radius: 8
                            color: root.theme.field
                            border.width: 1
                            border.color: steps.activeFocus ? root.theme.accent : "transparent"

                            ScrollView {
                                anchors.fill: parent
                                anchors.margins: 4
                                clip: true
                                TextArea {
                                    id: steps
                                    width: parent.width
                                    wrapMode: TextArea.Wrap
                                    padding: 8
                                    placeholderText: "1. …\n2. …\n3. …"
                                    color: root.theme.text
                                    placeholderTextColor: root.theme.mutedText
                                    font.pixelSize: 14
                                    selectionColor: Qt.alpha(root.theme.accent, 0.3)
                                    background: Item { }
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        spacing: 8

                        Rectangle {
                            implicitWidth: 18
                            implicitHeight: 18
                            Layout.preferredWidth: 18
                            Layout.preferredHeight: 18
                            radius: 4
                            color: root.includeEnvironment ? root.theme.accent : root.theme.surfaceAlt
                            border.width: 1
                            border.color: root.includeEnvironment ? root.theme.accent : root.theme.border
                            Icon {
                                anchors.centerIn: parent
                                visible: root.includeEnvironment
                                name: "check"
                                size: 12
                                weight: 2.6
                                color: "#ffffff"
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.includeEnvironment = !root.includeEnvironment
                            }
                        }
                        Text {
                            text: "附带基础环境信息（不含账号令牌）"
                            color: root.theme.secondaryText
                            font.pixelSize: 14

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.includeEnvironment = !root.includeEnvironment
                            }
                        }
                        Item { Layout.fillWidth: true }
                        AppButton {
                            palette: root.theme
                            variant: "primary"
                            iconName: "external"
                            text: "提交到 GitHub"
                            onClicked: backend.openFeedback(title.text, type.currentText, description.text, steps.text, root.includeEnvironment)
                        }
                    }
                }
            }

            Item { Layout.preferredHeight: 6 }
        }
    }
}
