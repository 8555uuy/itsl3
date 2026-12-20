import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

Item {
    id: root
    property var theme
    property var repository
    property string selectedVersion
    signal versionSelected(string id)
    signal navigateRequested(int index)

    function openInstanceSettings(id) {
        const cfg = backend.instanceConfig(id)
        settingsDialog.instanceId = id
        nameField.text = cfg.name || ""
        javaField.text = cfg.javaPath || ""
        memoryField.text = cfg.memoryMb > 0 ? String(cfg.memoryMb) : ""
        widthField.text = cfg.width > 0 ? String(cfg.width) : ""
        heightField.text = cfg.height > 0 ? String(cfg.height) : ""
        settingsDialog.open()
    }

    function saveInstanceSettings() {
        const mem = parseInt(memoryField.text, 10)
        const w = parseInt(widthField.text, 10)
        const h = parseInt(heightField.text, 10)
        if (backend.saveInstanceConfig(settingsDialog.instanceId, nameField.text, javaField.text,
                                       isNaN(mem) ? 0 : mem, isNaN(w) ? 0 : w, isNaN(h) ? 0 : h)) {
            settingsDialog.close()
        }
    }

    function instanceLabel(id) {
        for (let i = 0; i < repository.installed.length; ++i) {
            const item = repository.installed[i]
            if (item.id === id) return (item.name && item.name !== id) ? item.name + "（" + id + "）" : id
        }
        return id
    }

    function openRenameDialog(id) {
        renameDialog.instanceId = id
        renameField.text = id
        renameDialog.open()
    }

    function confirmRename() {
        const renamed = backend.renameInstance(renameDialog.instanceId, renameField.text)
        if (!renamed || renamed.length === 0) return
        renameDialog.close()
        root.versionSelected(renamed)
    }

    function openDeleteDialog(id) {
        deleteDialog.instanceId = id
        deleteDialog.open()
    }

    function confirmDelete() {
        const id = deleteDialog.instanceId
        if (!backend.deleteInstance(id)) return
        deleteDialog.close()
        if (root.selectedVersion === id) root.versionSelected("")
    }

    function handleRowAction(action, id) {
        if (action === "favorite") backend.toggleFavorite(id)
        else if (action === "rename") root.openRenameDialog(id)
        else if (action === "copy") backend.copyInstance(id)
        else if (action === "repair") backend.repairInstance(id)
        else if (action === "delete") root.openDeleteDialog(id)
    }

    function typeLabel(type) {
        if (type === "release") return "正式版"
        if (type === "snapshot") return "快照"
        if (type === "old_alpha") return "远古版"
        return type || "未知"
    }

    function typeTone(type) {
        if (type === "release") return "green"
        if (type === "snapshot") return "amber"
        if (type === "old_alpha") return "violet"
        return "neutral"
    }

    ColumnLayout {
        Layout.maximumWidth: 100000
        anchors.fill: parent
        anchors.leftMargin: 28
        anchors.rightMargin: 28
        anchors.topMargin: 2
        anchors.bottomMargin: 24
        spacing: 16

        RowLayout {
            Layout.maximumWidth: 100000
            Layout.fillWidth: true
            spacing: 12
            Text {
                text: "共 " + root.repository.installed.length + " 个实例"
                color: root.theme.text
                font.pixelSize: 14
                font.weight: Font.DemiBold
            }
            Text {
                text: "“更多”中可收藏、重命名、复制、删除或校验修复文件；“设置”可单独配置 Java、内存与窗口尺寸"
                color: root.theme.mutedText
                font.pixelSize: 13
            }
            Item { Layout.fillWidth: true }
            AppButton {
                palette: root.theme
                compact: true
                variant: "ghost"
                iconName: "refresh"
                text: "刷新"
                onClicked: root.repository.refreshInstalled()
            }
        }

        Callout {
            Layout.fillWidth: true
            palette: root.theme
            text: "默认开启版本隔离：每个实例拥有独立存档、Mod、配置、资源包与光影目录；实例设置仅对本实例生效。"
        }

        Rectangle {
            visible: backend.repairRunning || backend.repairStatus.length > 0
            Layout.fillWidth: true
            implicitHeight: repairLayout.implicitHeight + 24
            radius: 10
            color: root.theme.surface
            border.width: 1
            border.color: root.theme.border

            ColumnLayout {
                id: repairLayout
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                anchors.topMargin: 10
                spacing: 7

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Rectangle {
                        implicitWidth: 28
                        implicitHeight: 28
                        radius: 8
                        color: root.theme.accentSoft
                        Icon { anchors.centerIn: parent; name: "wrench"; size: 14; color: root.theme.accentText }
                    }
                    Text {
                        text: "文件校验与修复" + (backend.repairReport.target ? " · " + backend.repairReport.target : "")
                        color: root.theme.text
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }
                    Item { Layout.fillWidth: true }
                    AppButton {
                        visible: !backend.repairRunning
                        palette: root.theme
                        compact: true
                        variant: "ghost"
                        iconName: "close"
                        text: "关闭"
                        onClicked: backend.dismissRepair()
                    }
                }
                AppProgress {
                    palette: root.theme
                    Layout.fillWidth: true
                    value: backend.repairProgress
                    running: backend.repairRunning
                }
                Text {
                    text: backend.repairStatus
                    visible: backend.repairStatus.length > 0
                    color: backend.repairReport.failed > 0 ? root.theme.danger : root.theme.secondaryText
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                    Layout.maximumWidth: 100000
                }
                Text {
                    readonly property var failureList: backend.repairReport.failures || []
                    visible: failureList.length > 0
                    text: failureList.length > 0
                          ? "失败项：" + failureList.slice(0, 4).join("；") + (failureList.length > 4 ? " 等共 " + failureList.length + " 项" : "")
                          : ""
                    color: root.theme.mutedText
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                    Layout.maximumWidth: 100000
                }
            }
        }

        AppCard {
            Layout.fillWidth: true
            Layout.fillHeight: true
            palette: root.theme
            padding: 14

            ListView {
                id: list
                anchors.fill: parent
                clip: true
                spacing: 6
                model: root.repository.installed

                delegate: Rectangle {
                    id: row
                    required property var modelData
                    readonly property string instanceId: modelData.id
                    width: ListView.view.width
                    height: 84
                    radius: 11
                    color: root.selectedVersion === modelData.id
                           ? root.theme.accentSoft
                           : (hover.hovered ? root.theme.surfaceAlt : "transparent")
                    border.width: 0

                    Behavior on color { ColorAnimation { duration: root.theme.reduceMotion ? 0 : 120 } }
                    HoverHandler { id: hover }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 16
                        anchors.rightMargin: 16
                        spacing: 14

                        Rectangle {
                            implicitWidth: 52
                            implicitHeight: 52
                            Layout.preferredWidth: 52
                            Layout.preferredHeight: 52
                            radius: 11
                            color: root.theme.surface
                            border.width: 1
                            border.color: root.theme.border
                            GameIcon { anchors.centerIn: parent; size: 38 }
                        }

                        ColumnLayout {
                            Layout.maximumWidth: 100000
                            Layout.fillWidth: true
                            spacing: 4
                            RowLayout {
                                spacing: 8
                                Text {
                                    text: modelData.name || modelData.id
                                    color: root.theme.text
                                    font.pixelSize: 15
                                    font.weight: Font.DemiBold
                                }
                                Text {
                                    visible: (modelData.name || modelData.id) !== modelData.id
                                    text: modelData.id
                                    color: root.theme.mutedText
                                    font.pixelSize: 12
                                }
                                Badge {
                                    visible: modelData.favorite === true
                                    palette: root.theme
                                    text: "已收藏"
                                    tone: "amber"
                                }
                                Badge {
                                    palette: root.theme
                                    text: root.typeLabel(modelData.type)
                                    tone: root.typeTone(modelData.type)
                                }
                                Badge {
                                    visible: !!modelData.inheritsFrom
                                    palette: root.theme
                                    text: "继承 " + (modelData.inheritsFrom || "")
                                    tone: "neutral"
                                }
                            }
                            Text {
                                text: modelData.mainClass || "等待版本信息补全"
                                color: root.theme.secondaryText
                                font.pixelSize: 12
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                        }

                        AppButton {
                            palette: root.theme
                            compact: true
                            variant: "ghost"
                            iconName: "settings"
                            text: "设置"
                            onClicked: root.openInstanceSettings(modelData.id)
                        }
                        AppButton {
                            palette: root.theme
                            compact: true
                            variant: "ghost"
                            iconName: "moreHorizontal"
                            onClicked: moreMenu.open()
                        }
                        AppButton {
                            visible: root.selectedVersion === modelData.id
                            palette: root.theme
                            compact: true
                            iconName: "check"
                            text: "已选择"
                            onClicked: root.versionSelected(modelData.id)
                        }
                        AppButton {
                            visible: root.selectedVersion !== modelData.id
                            palette: root.theme
                            compact: true
                            text: "选择"
                            onClicked: root.versionSelected(modelData.id)
                        }
                        AppButton {
                            palette: root.theme
                            variant: root.selectedVersion === modelData.id ? "primary" : "secondary"
                            iconName: "play"
                            text: "启动"
                            onClicked: {
                                root.versionSelected(modelData.id)
                                backend.launch(modelData.id)
                            }
                        }
                    }

                    Popup {
                        id: moreMenu
                        parent: row
                        x: row.width - width - 20
                        y: row.height - 2
                        width: 196
                        padding: 6
                        modal: false
                        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

                        background: Rectangle {
                            radius: 10
                            color: root.theme.surface
                            border.width: 1
                            border.color: root.theme.border
                        }

                        contentItem: Column {
                            spacing: 2
                            Repeater {
                                model: [
                                    { action: "favorite", icon: row.modelData.favorite ? "starFilled" : "star", label: row.modelData.favorite ? "取消收藏" : "收藏", danger: false },
                                    { action: "rename", icon: "pencil", label: "重命名", danger: false },
                                    { action: "copy", icon: "copy", label: "复制实例", danger: false },
                                    { action: "repair", icon: "wrench", label: "校验并修复文件", danger: false },
                                    { action: "delete", icon: "trash", label: "删除实例", danger: true }
                                ]
                                delegate: Rectangle {
                                    id: actionRow
                                    required property var modelData
                                    width: moreMenu.availableWidth
                                    height: 34
                                    radius: 7
                                    color: actionHover.hovered
                                           ? (modelData.danger ? Qt.alpha(root.theme.danger, 0.1) : root.theme.surfaceAlt)
                                           : "transparent"
                                    HoverHandler { id: actionHover }
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 10
                                        spacing: 8
                                        Icon {
                                            name: modelData.icon
                                            size: 15
                                            color: modelData.danger ? root.theme.danger : root.theme.secondaryText
                                        }
                                        Text {
                                            text: modelData.label
                                            color: modelData.danger ? root.theme.danger : root.theme.text
                                            font.pixelSize: 13
                                            Layout.fillWidth: true
                                        }
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            moreMenu.close()
                                            root.handleRowAction(modelData.action, row.instanceId)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Column {
                anchors.centerIn: parent
                visible: list.count === 0
                spacing: 10

                Rectangle {
                    width: 64
                    height: 64
                    radius: 12
                    color: root.theme.surfaceAlt
                    anchors.horizontalCenter: parent.horizontalCenter
                    Icon { anchors.centerIn: parent; name: "cube"; size: 28; color: root.theme.mutedText }
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "还没有可用的实例"
                    color: root.theme.text
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                }
                Text {
                    width: 320
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: "到下载中心安装一个游戏版本后，这里会显示实例卡片。"
                    color: root.theme.secondaryText
                    font.pixelSize: 13
                    lineHeight: 1.35
                }
                AppButton {
                    anchors.horizontalCenter: parent.horizontalCenter
                    palette: root.theme
                    variant: "primary"
                    iconName: "download"
                    text: "去下载中心"
                    onClicked: root.navigateRequested(2)
                }
            }
        }
    }

    Dialog {
        id: settingsDialog
        property string instanceId: ""
        modal: true
        anchors.centerIn: parent
        width: 540
        padding: 20
        closePolicy: Popup.CloseOnEscape

        background: Rectangle {
            radius: 10
            color: root.theme.surface
            border.width: 1
            border.color: root.theme.border
        }

        contentItem: ColumnLayout {
            Layout.maximumWidth: 100000
            spacing: 12

            RowLayout {
                spacing: 10
                Layout.bottomMargin: 2
                Rectangle {
                    implicitWidth: 36
                    implicitHeight: 36
                    Layout.preferredWidth: 36
                    Layout.preferredHeight: 36
                    radius: 10
                    color: root.theme.accentSoft
                    Icon { anchors.centerIn: parent; name: "settings"; size: 17; color: root.theme.accentText }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text { text: "实例设置"; color: root.theme.text; font.pixelSize: 16; font.weight: Font.Bold }
                    Text {
                        text: settingsDialog.instanceId
                        color: root.theme.mutedText
                        font.pixelSize: 12
                        elide: Text.ElideMiddle
                        Layout.fillWidth: true
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Text { text: "显示名称"; color: root.theme.secondaryText; font.pixelSize: 13; Layout.preferredWidth: 84 }
                Field {
                    id: nameField
                    palette: root.theme
                    Layout.fillWidth: true
                    placeholderText: "留空时显示版本号"
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Text { text: "Java 路径"; color: root.theme.secondaryText; font.pixelSize: 13; Layout.preferredWidth: 84 }
                Field {
                    id: javaField
                    palette: root.theme
                    Layout.fillWidth: true
                    placeholderText: "留空自动选择最合适的 Java；也可填写 javaw.exe 路径"
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Text { text: "内存上限"; color: root.theme.secondaryText; font.pixelSize: 13; Layout.preferredWidth: 84 }
                Field {
                    id: memoryField
                    palette: root.theme
                    Layout.fillWidth: true
                    placeholderText: "留空跟随全局（当前 " + backend.setting("launch/memoryMb", 4096) + " MB）"
                }
                Text { text: "MB"; color: root.theme.mutedText; font.pixelSize: 12 }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Text { text: "窗口尺寸"; color: root.theme.secondaryText; font.pixelSize: 13; Layout.preferredWidth: 84 }
                Field {
                    id: widthField
                    palette: root.theme
                    Layout.fillWidth: true
                    placeholderText: "宽 · 全局 " + backend.setting("launch/width", 854)
                }
                Text { text: "×"; color: root.theme.mutedText; font.pixelSize: 13 }
                Field {
                    id: heightField
                    palette: root.theme
                    Layout.fillWidth: true
                    placeholderText: "高 · 全局 " + backend.setting("launch/height", 480)
                }
            }

            Callout {
                Layout.fillWidth: true
                palette: root.theme
                text: "留空或填 0 表示跟随设置页的全局值；实例设置只对这个实例生效，下次启动时应用。"
            }
        }

        footer: Item {
            implicitHeight: 38
            RowLayout {
                anchors.right: parent.right
                spacing: 8
                AppButton {
                    palette: root.theme
                    text: "取消"
                    onClicked: settingsDialog.close()
                }
                AppButton {
                    palette: root.theme
                    variant: "primary"
                    iconName: "save"
                    text: "保存"
                    onClicked: root.saveInstanceSettings()
                }
            }
        }
    }
    Dialog {
        id: renameDialog
        property string instanceId: ""
        modal: true
        anchors.centerIn: parent
        width: 500
        padding: 20
        closePolicy: Popup.CloseOnEscape

        background: Rectangle {
            radius: 10
            color: root.theme.surface
            border.width: 1
            border.color: root.theme.border
        }

        contentItem: ColumnLayout {
            Layout.maximumWidth: 100000
            spacing: 12

            RowLayout {
                spacing: 10
                Layout.bottomMargin: 2
                Rectangle {
                    implicitWidth: 36
                    implicitHeight: 36
                    Layout.preferredWidth: 36
                    Layout.preferredHeight: 36
                    radius: 10
                    color: root.theme.accentSoft
                    Icon { anchors.centerIn: parent; name: "pencil"; size: 17; color: root.theme.accentText }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text { text: "重命名实例"; color: root.theme.text; font.pixelSize: 16; font.weight: Font.Bold }
                    Text {
                        text: "当前：" + renameDialog.instanceId
                        color: root.theme.mutedText
                        font.pixelSize: 12
                        elide: Text.ElideMiddle
                        Layout.fillWidth: true
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.maximumWidth: 100000
                spacing: 6
                Text { text: "新名称"; color: root.theme.secondaryText; font.pixelSize: 13 }
                Field {
                    id: renameField
                    palette: root.theme
                    Layout.fillWidth: true
                    placeholderText: "例如 1.20.1-Forge 或 我的世界-生存"
                    onAccepted: root.confirmRename()
                }
                Text {
                    text: '新名称同时作为版本目录名，支持中文与空格，不能包含 \\ / : * ? " < > |'
                    color: root.theme.mutedText
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                    Layout.maximumWidth: 100000
                }
            }

            Callout {
                Layout.fillWidth: true
                palette: root.theme
                text: "重命名会同步修改 versions 与 instances 下的目录名及版本 JSON；存档、Mod、配置和实例设置都会保留，继承该版本的加载器实例也会自动更新引用。"
            }
        }

        footer: Item {
            implicitHeight: 38
            RowLayout {
                anchors.right: parent.right
                spacing: 8
                AppButton {
                    palette: root.theme
                    text: "取消"
                    onClicked: renameDialog.close()
                }
                AppButton {
                    palette: root.theme
                    variant: "primary"
                    iconName: "check"
                    text: "重命名"
                    onClicked: root.confirmRename()
                }
            }
        }
    }

    Dialog {
        id: deleteDialog
        property string instanceId: ""
        modal: true
        anchors.centerIn: parent
        width: 520
        padding: 20
        closePolicy: Popup.CloseOnEscape

        background: Rectangle {
            radius: 10
            color: root.theme.surface
            border.width: 1
            border.color: root.theme.border
        }

        contentItem: ColumnLayout {
            Layout.maximumWidth: 100000
            spacing: 12

            RowLayout {
                spacing: 10
                Layout.bottomMargin: 2
                Rectangle {
                    implicitWidth: 36
                    implicitHeight: 36
                    Layout.preferredWidth: 36
                    Layout.preferredHeight: 36
                    radius: 10
                    color: root.theme.dark ? Qt.alpha(root.theme.danger, 0.18) : "#fdebec"
                    Icon { anchors.centerIn: parent; name: "trash"; size: 17; color: root.theme.danger }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text { text: "删除实例"; color: root.theme.text; font.pixelSize: 16; font.weight: Font.Bold }
                    Text {
                        text: root.instanceLabel(deleteDialog.instanceId)
                        color: root.theme.mutedText
                        font.pixelSize: 12
                        elide: Text.ElideMiddle
                        Layout.fillWidth: true
                    }
                }
            }

            Text {
                text: "确定要删除这个实例吗？此操作无法撤销。"
                color: root.theme.text
                font.pixelSize: 14
                wrapMode: Text.Wrap
                Layout.fillWidth: true
                Layout.maximumWidth: 100000
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.maximumWidth: 100000
                spacing: 4
                Text {
                    text: "将删除：versions/" + deleteDialog.instanceId
                    color: root.theme.secondaryText
                    font.pixelSize: 12
                    elide: Text.ElideMiddle
                    Layout.fillWidth: true
                    Layout.maximumWidth: 100000
                }
                Text {
                    text: "将删除：instances/" + deleteDialog.instanceId + "（存档、Mod、配置、资源包、光影）"
                    color: root.theme.secondaryText
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                    Layout.maximumWidth: 100000
                }
            }

            Callout {
                Layout.fillWidth: true
                palette: root.theme
                text: "共享的 libraries 与 assets 不会删除。如果存在继承该版本的加载器实例，需要先删除它们；若要保留数据，可先使用“复制实例”备份。"
            }
        }

        footer: Item {
            implicitHeight: 38
            RowLayout {
                anchors.right: parent.right
                spacing: 8
                AppButton {
                    palette: root.theme
                    text: "取消"
                    onClicked: deleteDialog.close()
                }
                AppButton {
                    palette: root.theme
                    variant: "danger"
                    iconName: "trash"
                    text: "确认删除"
                    onClicked: root.confirmDelete()
                }
            }
        }
    }
}
