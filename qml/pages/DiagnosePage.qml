import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

Item {
    id: root
    property var theme
    property var results: []

    function loadExternal(text) {
        logArea.text = text || ""
        results = backend.diagnose(logArea.text)
    }

    ColumnLayout {
        Layout.maximumWidth: 100000
        anchors.fill: parent
        anchors.leftMargin: 28
        anchors.rightMargin: 28
        anchors.topMargin: 2
        anchors.bottomMargin: 24
        spacing: 14

        // 日志输入
        AppCard {
            Layout.fillWidth: true
            palette: root.theme
            padding: 18

            ColumnLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 11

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
                        Icon { anchors.centerIn: parent; name: "pulse"; size: 18; color: root.theme.accentText }
                    }
                    ColumnLayout {
                        Layout.maximumWidth: 100000
                        spacing: 1
                        Layout.fillWidth: true
                        Text { text: "粘贴日志，离线分析"; color: root.theme.text; font.pixelSize: 16; font.weight: Font.Bold }
                        Text {
                            text: "支持 latest.log、crash-report 与启动错误输出，最大 20 MB，全程本地分析"
                            color: root.theme.mutedText
                            font.pixelSize: 12
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }
                    Badge { palette: root.theme; text: "仅本地处理"; tone: "green" }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 210
                    radius: 8
                    color: root.theme.field
                    border.width: 1
                    border.color: logArea.activeFocus ? root.theme.accent : "transparent"

                    ScrollView {
                        anchors.fill: parent
                        anchors.margins: 4
                        clip: true
                        TextArea {
                            id: logArea
                            width: parent.width
                            wrapMode: TextArea.Wrap
                            padding: 9
                            placeholderText: "粘贴日志内容，或把崩溃报告的关键段落贴进来…"
                            color: root.theme.text
                            placeholderTextColor: root.theme.mutedText
                            font.family: root.theme.monoFamily
                            font.pixelSize: 12
                            selectionColor: Qt.alpha(root.theme.accent, 0.3)
                            background: Item { }
                        }
                    }
                }

                RowLayout {
                    Layout.maximumWidth: 100000
                    Layout.fillWidth: true
                    spacing: 9
                    AppButton {
                        palette: root.theme
                        variant: "primary"
                        iconName: "sparkle"
                        text: "开始分析"
                        onClicked: root.results = backend.diagnose(logArea.text)
                    }
                    AppButton {
                        palette: root.theme
                        iconName: "trash"
                        text: "清空"
                        onClicked: {
                            logArea.text = ""
                            root.results = []
                        }
                    }
                    Item { Layout.fillWidth: true }
                    Text {
                        visible: logArea.text.length > 0 && root.results.length === 0
                        text: "尚未执行分析，或没有命中规则"
                        color: root.theme.mutedText
                        font.pixelSize: 12
                    }
                    Text {
                        visible: root.results.length > 0
                        text: "命中 " + root.results.length + " 条规则"
                        color: root.theme.accentText
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                }
            }
        }

        // 诊断结果
        AppCard {
            Layout.fillWidth: true
            Layout.fillHeight: true
            palette: root.theme
            padding: 12

            ListView {
                id: diagList
                anchors.fill: parent
                clip: true
                spacing: 10
                model: root.results

                delegate: Rectangle {
                    id: resultCard
                    required property var modelData
                    width: ListView.view.width
                    height: inner.implicitHeight + 30
                    radius: 10
                    color: root.theme.surfaceAlt
                    border.width: 1
                    border.color: root.theme.border

                    ColumnLayout {
                        id: inner
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 14
                        spacing: 8

                        RowLayout {
                            Layout.maximumWidth: 100000
                            spacing: 8
                            Layout.fillWidth: true
                            Badge {
                                palette: root.theme
                                small: false
                                text: modelData.ruleId
                                tone: "amber"
                            }
                            Text {
                                text: modelData.summary
                                color: root.theme.text
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                                wrapMode: Text.Wrap
                                Layout.fillWidth: true
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: evidenceText.implicitHeight + 18
                            radius: 8
                            color: root.theme.surface
                            border.width: 1
                            border.color: root.theme.border

                            Text {
                                id: evidenceText
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 9
                                text: "证据：" + modelData.evidence
                                color: root.theme.secondaryText
                                font.family: root.theme.monoFamily
                                font.pixelSize: 12
                                lineHeight: 1.25
                                wrapMode: Text.WrapAnywhere
                            }
                        }

                        RowLayout {
                            Layout.maximumWidth: 100000
                            spacing: 7
                            Layout.fillWidth: true
                            Icon {
                                name: "sparkle"
                                size: 14
                                color: root.theme.accentText
                                Layout.alignment: Qt.AlignTop
                                Layout.topMargin: 1
                            }
                            Text {
                                text: modelData.suggestions
                                color: root.theme.text
                                font.pixelSize: 14
                                lineHeight: 1.3
                                wrapMode: Text.Wrap
                                Layout.fillWidth: true
                            }
                        }
                    }
                }
            }

            Column {
                anchors.centerIn: parent
                visible: diagList.count === 0
                spacing: 9

                Rectangle {
                    width: 58
                    height: 58
                    radius: 8
                    color: root.theme.surfaceAlt
                    anchors.horizontalCenter: parent.horizontalCenter
                    Icon { anchors.centerIn: parent; name: "shield"; size: 27; color: root.theme.mutedText }
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "等待分析日志"
                    color: root.theme.text
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }
                Text {
                    width: 330
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    lineHeight: 1.3
                    text: "分析后会在这里显示规则编号、证据行与处理建议。日志只在本地处理，不会上传。"
                    color: root.theme.secondaryText
                    font.pixelSize: 12
                }
            }
        }
    }
}
