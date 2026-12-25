import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    readonly property var th: appTheme || ({})
    readonly property color cBg: th.background || "#f4f5f7"
    readonly property color cCard: th.surface || "#ffffff"
    readonly property color cAlt: th.field || "#f1f3f6"
    readonly property color cText: th.text || "#161a22"
    readonly property color cSub: th.secondaryText || "#4d5563"
    readonly property color cAccent: th.accent || "#2f6bed"
    readonly property color cBorder: th.border || "#e4e7ee"
    readonly property color cDanger: th.danger || "#dc3d43"

    color: cBg
    clip: true

    property var allInstances: []
    property var accounts: []
    property string search: ""
    property string selectedModInstanceId: ""
    property string selectedModInstanceName: ""
    property var modList: []

    function refreshAll() {
        if (host.hasPermission("instances.read")) allInstances = host.getInstances()
        if (host.hasPermission("accounts.manage")) accounts = host.getAccounts()
    }

    function refreshMods() {
        if (selectedModInstanceId.length > 0 && host.hasPermission("mods.read"))
            modList = host.getMods(selectedModInstanceId)
        else
            modList = []
    }

    function typeLabel(t) {
        if (t === "microsoft") return "微软正版"
        if (t === "external") return "外置登录"
        return "离线"
    }

    Component.onCompleted: refreshAll()

    Timer {
        interval: 1500
        repeat: true
        running: true
        onTriggered: {
            if (host.hasPermission("instances.read")) {
                // 只轻量更新用于运行徽标刷新；若数量变化再整体刷新
                allInstances = host.getInstances()
            }
        }
    }

    ScrollView {
        id: pageScroll
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            width: Math.min(pageScroll.availableWidth - 40, 1000)
            x: 20
            y: 4
            spacing: 14

            // 顶部账号与搜索栏
            Rectangle {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                implicitHeight: topCol.implicitHeight + 28
                radius: 12
                color: root.cCard
                border.width: 1
                border.color: root.cBorder

                ColumnLayout {
                    id: topCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 14
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        spacing: 10
                        Text {
                            text: "快捷启动面板"
                            color: root.cText
                            font.pixelSize: 18
                            font.weight: Font.Bold
                        }
                        Text {
                            text: "共 " + root.allInstances.length + " 个实例"
                            color: root.cSub
                            font.pixelSize: 13
                        }
                        Item { Layout.fillWidth: true; Layout.minimumWidth: 0 }
                        Button {
                            text: "刷新"
                            onClicked: root.refreshAll()
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        spacing: 10

                        TextField {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            placeholderText: "搜索实例名称或版本…"
                            text: root.search
                            onTextChanged: root.search = text
                        }

                        RowLayout {
                            visible: root.accounts.length > 0
                            spacing: 6
                            Text { text: "账号"; color: root.cSub; font.pixelSize: 12 }
                            ComboBox {
                                id: accountCombo
                                Layout.preferredWidth: 190
                                textRole: "label"
                                model: {
                                    var out = []
                                    for (var i = 0; i < root.accounts.length; ++i) {
                                        var a = root.accounts[i]
                                        out.push({ label: a.name + "（" + root.typeLabel(a.type) + "）" + (a.current ? " ✓" : ""), id: a.id })
                                    }
                                    return out
                                }
                                onActivated: function(index) {
                                    if (index >= 0 && index < model.length) {
                                        if (host.selectAccount(model[index].id)) root.refreshAll()
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // 实例卡片网格
            GridView {
                id: grid
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredHeight: Math.max(240, Math.min(contentHeight, 900))
                clip: true
                cellWidth: Math.max(250, width / Math.max(1, Math.min(3, Math.floor(width / 260))))
                cellHeight: 152
                interactive: false

                model: {
                    var q = root.search.toLowerCase().trim()
                    var out = []
                    var fav = []
                    for (var i = 0; i < root.allInstances.length; ++i) {
                        var it = root.allInstances[i]
                        if (q.length > 0 && it.name.toLowerCase().indexOf(q) < 0 && String(it.gameVersion).toLowerCase().indexOf(q) < 0)
                            continue
                        if (it.favorite) fav.push(it); else out.push(it)
                    }
                    return fav.concat(out)
                }

                delegate: Rectangle {
                    required property var modelData
                    width: grid.cellWidth - 10
                    height: grid.cellHeight - 10
                    radius: 12
                    color: root.cCard
                    border.width: 1
                    border.color: root.cBorder

                    property bool running: host.hasPermission("game.control") ? host.isInstanceRunning(modelData.id) : false

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            spacing: 8
                            Text {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                text: (modelData.favorite ? "★ " : "") + modelData.name
                                color: root.cText
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                            }
                            Rectangle {
                                visible: running
                                radius: 6
                                color: Qt.alpha("#16a34a", 0.14)
                                implicitWidth: runTxt.implicitWidth + 12
                                implicitHeight: 22
                                Text { id: runTxt; anchors.centerIn: parent; text: "运行中"; color: "#16a34a"; font.pixelSize: 11 }
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            text: modelData.gameVersion + (modelData.loader && modelData.loader.length > 0 ? " · " + modelData.loader : " · 原版")
                            color: root.cSub
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }

                        Item { Layout.fillHeight: true }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Button {
                                text: running ? "终止游戏" : "启动"
                                highlighted: !running
                                onClicked: {
                                    if (running) host.terminateInstance(modelData.id)
                                    else host.launchInstance(modelData.id)
                                }
                            }
                            Button {
                                text: "目录"
                                onClicked: host.openInstanceFolder(modelData.id)
                            }
                            Button {
                                text: "Mod"
                                onClicked: {
                                    root.selectedModInstanceId = modelData.id
                                    root.selectedModInstanceName = modelData.name
                                    root.refreshMods()
                                    modsPane.visible = true
                                }
                            }
                        }
                    }
                }

                Text {
                    anchors.centerIn: parent
                    visible: grid.count === 0
                    text: root.allInstances.length === 0 ? "暂无已安装实例（可在实例页下载游戏）" : "没有匹配的实例"
                    color: root.cSub
                    font.pixelSize: 14
                }
            }
        }
    }

    // 底部弹出 Mod 速管面板（内嵌于插件页面，不越界）
    Rectangle {
        id: modsPane
        anchors.fill: parent
        visible: false
        color: Qt.rgba(0, 0, 0, 0.35)

        MouseArea { anchors.fill: parent; onClicked: modsPane.visible = false }

        Rectangle {
            anchors.centerIn: parent
            width: Math.min(parent.width - 60, 620)
            height: Math.min(parent.height - 60, 540)
            radius: 14
            color: root.cCard
            border.width: 1
            border.color: root.cBorder

            MouseArea { anchors.fill: parent; onClicked: {} }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 18
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        Layout.fillWidth: true
                        text: "Mod 速管 · " + root.selectedModInstanceName
                        color: root.cText
                        font.pixelSize: 16
                        font.weight: Font.Bold
                        elide: Text.ElideRight
                    }
                    Button { text: "打开目录"; onClicked: host.openModsFolder(root.selectedModInstanceId) }
                    Button { text: "关闭"; onClicked: modsPane.visible = false }
                }

                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 6
                    model: root.modList
                    delegate: Rectangle {
                        required property var modelData
                        width: ListView.view.width
                        height: 48
                        radius: 8
                        color: root.cAlt

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 10
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1
                                Text {
                                    Layout.fillWidth: true
                                    text: (modelData.name && modelData.name.length > 0 ? modelData.name : modelData.fileName)
                                    color: root.cText
                                    font.pixelSize: 13
                                    elide: Text.ElideRight
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: modelData.file + (modelData.version ? " · v" + modelData.version : "")
                                    color: root.cSub
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                }
                            }
                            Button {
                                text: modelData.enabled === false ? "已禁用（启用）" : "禁用"
                                onClicked: {
                                    var fn = modelData.file || ""
                                    host.setModEnabled(root.selectedModInstanceId, fn, !(modelData.enabled !== false))
                                    root.refreshMods()
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
