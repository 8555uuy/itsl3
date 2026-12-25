import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import "../components"

Item {
    id: root
    property var theme
    property var repository
    property string selectedVersion
    property string selectedFolder: ""
    property string searchText: ""
    signal versionSelected(string id)
    signal navigateRequested(string pageId)

    Connections {
        target: root.repository
        function onInstalledChanged() {
            if (root.selectedFolder.length === 0) return
            const opts = root.folderOptions()
            for (let i = 0; i < opts.length; ++i) {
                if (opts[i].folder === root.selectedFolder) return
            }
            root.selectedFolder = ""
        }
    }

    FileDialog {
        id: iconFileDialog
        title: "选择实例图标"
        nameFilters: ["图片文件 (*.png *.jpg *.jpeg *.webp *.bmp)", "所有文件 (*)"]
        property string targetInstanceId: ""
        onAccepted: {
            if (backend.setInstanceIcon(targetInstanceId, "customFile", selectedFile.toString())) {
                iconDialog.close()
            }
        }
    }

    FileDialog {
        id: instanceJavaDialog
        title: "选择 Java 可执行文件"
        nameFilters: ["Java 可执行文件 (*.exe *.bat *.cmd)", "所有文件 (*)"]
        onAccepted: {
            let path = selectedFile.toString()
            if (path.startsWith("file://")) path = decodeURIComponent(path.slice(7))
            javaField.text = path
        }
    }

    FileDialog {
        id: localPackFileDialog
        title: "选择本地整合包（支持 Modrinth / CurseForge / HMCL / MultiMC / MCBBS）"
        nameFilters: ["整合包 (*.mrpack *.zip)", "所有文件 (*)"]
        onAccepted: backend.importModpackFile(selectedFile.toString())
    }

    FileDialog {
        id: skinFileDialog
        title: "选择离线皮肤 PNG"
        nameFilters: ["PNG 图片 (*.png)"]
        onAccepted: offlineSkinField.text = root.urlToLocal(selectedFile)
    }

    FileDialog {
        id: modJarImportDialog
        title: "选择要导入的 Mod (.jar)"
        fileMode: FileDialog.OpenFiles
        nameFilters: ["Mod 文件 (*.jar)", "所有文件 (*)"]
        onAccepted: backend.installLocalModFiles(modsDialog.instanceId, selectedFiles)
    }

    FolderDialog {
        id: scriptExportFolderDialog
        title: "选择启动脚本保存位置"
        property string targetInstanceId: ""
        onAccepted: {
            backend.exportLaunchScript(targetInstanceId, root.urlToLocal(selectedFolder))
        }
    }

    // PCL2 式分文件夹：按实例来源目录归类，左侧切换文件夹
    function folderOptions() {
        const items = root.repository.installed || []
        const map = {}
        const order = []
        for (let i = 0; i < items.length; ++i) {
            const it = items[i]
            const key = it.folder || "__default__"
            if (!map[key]) {
                map[key] = { folder: key, label: it.folderName || "默认版本目录", sub: key === "__default__" ? "" : it.folder, count: 0 }
                order.push(key)
            }
            map[key].count++
        }
        const opts = [{ folder: "", label: "全部实例", sub: "跨文件夹查看全部", count: items.length }]
        for (let j = 0; j < order.length; ++j) opts.push(map[order[j]])
        return opts
    }

    function filteredItems() {
        const items = root.repository.installed || []
        const q = root.searchText.trim().toLowerCase()
        const out = []
        for (let i = 0; i < items.length; ++i) {
            const it = items[i]
            if (root.selectedFolder.length > 0 && (it.folder || "__default__") !== root.selectedFolder) continue
            if (q.length > 0) {
                const hay = (String(it.id || "") + " " + String(it.name || "") + " " + String(it.mainClass || "")).toLowerCase()
                if (hay.indexOf(q) < 0) continue
            }
            out.push(it)
        }
        return out
    }

    function urlToLocal(u) {
        let s = u.toString()
        if (s.startsWith("file://")) {
            s = decodeURIComponent(s.slice(7))
            if (/^\/[A-Za-z]:\//.test(s)) s = s.slice(1)
        }
        return s
    }

    function showLaunchPreview(id) {
        const m = backend.previewLaunchCommand(id)
        cmdPreviewDialog.instanceId = id
        cmdPreviewDialog.javaInfo = "Java " + (m.javaMajor || "?") + " · 要求区间：" + (m.javaRequirement || "自动") + " · 工作目录：" + (m.workingDirectory || "")
        cmdPreviewDialog.cmdText = m.ok ? m.preview : ("启动命令构造失败：" + (m.error || "未知错误"))
        cmdPreviewDialog.open()
    }

    function currentFolderInfo() {
        const opts = root.folderOptions()
        for (let i = 0; i < opts.length; ++i) {
            if (opts[i].folder === root.selectedFolder) return opts[i]
        }
        return opts[0]
    }

    function iconForInstance(id) {
        const items = root.repository.installed || []
        for (let i = 0; i < items.length; ++i) {
            if (items[i].id === id) return items[i].icon
        }
        return "qrc:/assets/blocks/grass.png"
    }

    function openIconDialog(id) {
        iconDialog.instanceId = id
        iconDialog.open()
    }

    function openInstanceSettings(id) {
        const cfg = backend.instanceConfig(id)
        settingsDialog.instanceId = id
        settingsDialog.iconSource = root.iconForInstance(id)
        nameField.text = cfg.name || ""
        javaField.text = cfg.javaPath || ""
        memoryField.text = cfg.memoryMb > 0 ? String(cfg.memoryMb) : ""
        widthField.text = cfg.width > 0 ? String(cfg.width) : ""
        heightField.text = cfg.height > 0 ? String(cfg.height) : ""
        settingsDialog.accountIndex = 0
        for (let i = 0; i < settingsDialog.accountModel.length; ++i) {
            if (settingsDialog.accountModel[i].id === (cfg.accountId || "")) {
                settingsDialog.accountIndex = i
                break
            }
        }
        isolatedSwitch.checked = cfg.isolated !== false
        jvmArgsField.text = cfg.jvmArgs || ""
        gameArgsField.text = cfg.gameArgs || ""
        serverAddressField.text = cfg.serverAddress || ""
        offlineSkinField.text = cfg.offlineSkinPath || ""
        slimSkinSwitch.checked = cfg.offlineSkinSlim === true
        preLaunchField.text = cfg.preLaunchCommand || ""
        preLaunchWaitSwitch.checked = cfg.preLaunchCommandWait !== false
        postLaunchField.text = cfg.postLaunchCommand || ""
        minimizeSwitch.checked = cfg.minimizeOnStart === true
        autoCheckSwitch.checked = cfg.autoCheckFiles !== false
        dgpuSwitch.checked = cfg.preferDiscreteGpu !== false
        const gc = cfg.gcMode || "auto"
        settingsDialog.gcIndex = 0
        for (let i = 0; i < settingsDialog.gcModel.length; ++i) {
            if (settingsDialog.gcModel[i].value === gc) { settingsDialog.gcIndex = i; break }
        }
        settingsDialog.open()
    }

    function saveInstanceSettings() {
        const mem = parseInt(memoryField.text, 10)
        const w = parseInt(widthField.text, 10)
        const h = parseInt(heightField.text, 10)
        const account = settingsDialog.accountModel[settingsDialog.accountIndex] || {id: ""}
        if (backend.saveInstanceConfig(settingsDialog.instanceId, nameField.text, javaField.text,
                                       isNaN(mem) ? 0 : mem, isNaN(w) ? 0 : w, isNaN(h) ? 0 : h,
                                       account.id)) {
            const extras = {
                "isolated": isolatedSwitch.checked,
                "jvmArgs": jvmArgsField.text,
                "gameArgs": gameArgsField.text,
                "gcMode": settingsDialog.gcModel[settingsDialog.gcIndex].value,
                "serverAddress": serverAddressField.text,
                "offlineSkinPath": offlineSkinField.text,
                "offlineSkinSlim": slimSkinSwitch.checked,
                "preLaunchCommand": preLaunchField.text,
                "preLaunchCommandWait": preLaunchWaitSwitch.checked,
                "postLaunchCommand": postLaunchField.text,
                "minimizeOnStart": minimizeSwitch.checked,
                "autoCheckFiles": autoCheckSwitch.checked,
                "preferDiscreteGpu": dgpuSwitch.checked
            }
            backend.saveInstanceExtras(settingsDialog.instanceId, extras)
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

    function openModsDialog(id) {
        modsDialog.instanceId = id
        modsDialog.search = ""
        modsDialog.refresh()
        modsDialog.open()
    }

    function openToolsDialog(id) {
        toolsDialog.instanceId = id
        toolsDialog.refresh()
        toolsDialog.open()
    }

    function openExportDialog(id) {
        exportDialog.instanceId = id
        exportDialog.refresh()
        exportDialog.open()
    }

    function openBackupDialog(id) {
        backupDialog.instanceId = id
        backupDialog.refresh()
        backupDialog.open()
    }

    function openImportDialog() {
        importDialog.refresh()
        importDialog.open()
    }

    function startExport() {
        const opts = {}
        for (const key in exportDialog.checks) opts[key] = exportDialog.checks[key]
        opts["format"] = exportDialog.formatIndex === 1 ? "legacy" : "mrpack"
        if (backend.exportModpack(exportDialog.instanceId, exportDialog.outputDir,
                                  exportNameField.text, exportVersionField.text, opts)) {
            exportDialog.close()
        }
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
        else if (action === "mods") root.openModsDialog(id)
        else if (action === "export") root.openExportDialog(id)
        else if (action === "backup") root.openBackupDialog(id)
        else if (action === "tools") root.openToolsDialog(id)
        else if (action === "icon") root.openIconDialog(id)
        else if (action === "settings") root.openInstanceSettings(id)
        else if (action === "repair") backend.repairInstance(id)
        else if (action === "script") backend.exportLaunchScript(id, "")
        else if (action === "preview") root.showLaunchPreview(id)
        else if (action === "terminate") backend.terminateInstance(id)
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
            Layout.minimumWidth: 0
            spacing: 12
            Text {
                text: "共 " + root.repository.installed.length + " 个实例"
                color: root.theme.text
                font.pixelSize: 14
                font.weight: Font.DemiBold
            }
            Text {
                text: "左侧按文件夹切换；更多操作在 ⋯ 菜单"
                color: root.theme.mutedText
                font.pixelSize: 13
                elide: Text.ElideRight
                Layout.minimumWidth: 0
            }
            Item { Layout.fillWidth: true }
            AppButton {
                palette: root.theme
                compact: true
                variant: "ghost"
                iconName: "package"
                text: "导入整合包"
                onClicked: localPackFileDialog.open()
            }
            AppButton {
                palette: root.theme
                compact: true
                variant: "ghost"
                iconName: "download"
                text: "导入已有游戏"
                onClicked: root.openImportDialog()
            }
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

        RowLayout {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.fillHeight: true
            spacing: 14

        AppCard {
            Layout.preferredWidth: 246
            Layout.minimumWidth: 220
            Layout.fillHeight: true
            palette: root.theme
            padding: 10

            ColumnLayout {
                anchors.fill: parent
                spacing: 6

                Text {
                    text: "文件夹"
                    color: root.theme.mutedText
                    font.pixelSize: 11
                    Layout.leftMargin: 6
                    Layout.topMargin: 2
                }

                ListView {
                    id: folderList
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 4
                    model: root.folderOptions()
                    delegate: Rectangle {
                        id: folderRow
                        required property var modelData
                        width: folderList.width
                        height: 52
                        radius: 9
                        color: root.selectedFolder === modelData.folder
                               ? root.theme.accentSoft
                               : (folderHover.hovered ? root.theme.surfaceAlt : "transparent")
                        HoverHandler { id: folderHover }
                        Rectangle {
                            visible: root.selectedFolder === folderRow.modelData.folder
                            width: 3
                            height: 24
                            radius: 2
                            color: root.theme.accent
                            anchors.left: parent.left
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        ColumnLayout {
                            anchors.left: parent.left
                            anchors.leftMargin: 12
                            anchors.right: parent.right
                            anchors.rightMargin: 10
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 2
                            RowLayout {
                                spacing: 6
                                Text {
                                    text: folderRow.modelData.label
                                    color: root.selectedFolder === folderRow.modelData.folder ? root.theme.accentText : root.theme.text
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideMiddle
                                    Layout.fillWidth: true
                                }
                                Text {
                                    text: folderRow.modelData.count
                                    color: root.theme.mutedText
                                    font.pixelSize: 11
                                }
                            }
                            Text {
                                text: folderRow.modelData.folder.length > 0 ? folderRow.modelData.folder : folderRow.modelData.sub
                                color: root.theme.mutedText
                                font.pixelSize: 10
                                elide: Text.ElideMiddle
                                Layout.fillWidth: true
                            }
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.selectedFolder = folderRow.modelData.folder
                        }
                    }
                }
            }
        }

        AppCard {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.fillHeight: true
            palette: root.theme
            padding: 14

            RowLayout {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: 34
                spacing: 8

                Icon { name: "folder"; size: 15; color: root.theme.accentText }
                Text {
                    text: root.currentFolderInfo().label
                    color: root.theme.text
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    Layout.maximumWidth: 260
                }
                Item { Layout.fillWidth: true; Layout.minimumWidth: 8 }
                Field {
                    id: instanceSearchField
                    palette: root.theme
                    Layout.preferredWidth: 200
                    Layout.minimumWidth: 120
                    Layout.maximumWidth: 220
                    placeholderText: "搜索实例名称或版本…"
                    onTextChanged: root.searchText = text
                }
            }

            ListView {
                id: list
                anchors.fill: parent
                anchors.topMargin: 44
                clip: true
                spacing: 6
                model: root.filteredItems()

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
                            Image {
                                anchors.centerIn: parent
                                width: 38
                                height: 38
                                source: modelData.icon && modelData.icon.length > 0 ? modelData.icon : "qrc:/assets/blocks/grass.png"
                                sourceSize.width: 64
                                sourceSize.height: 64
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                            }
                        }

                        ColumnLayout {
                            Layout.maximumWidth: 100000
                            Layout.minimumWidth: 100
                            Layout.fillWidth: true
                            spacing: 4
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Text {
                                    text: modelData.name || modelData.id
                                    color: root.theme.text
                                    font.pixelSize: 15
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 60
                                }
                                Text {
                                    visible: (modelData.name || modelData.id) !== modelData.id && row.width > 680
                                    text: modelData.id
                                    color: root.theme.mutedText
                                    font.pixelSize: 12
                                    Layout.minimumWidth: 0
                                }
                                Badge {
                                    visible: modelData.favorite === true
                                    palette: root.theme
                                    text: "已收藏"
                                    tone: "amber"
                                }
                                Badge {
                                    visible: modelData.external === true
                                    palette: root.theme
                                    text: "原目录引用"
                                    tone: "teal"
                                }
                                Badge {
                                    visible: backend.runningInstanceIds.indexOf(modelData.id) >= 0
                                    palette: root.theme
                                    text: "运行中"
                                    tone: "green"
                                }
                                Badge {
                                    visible: root.selectedVersion === modelData.id
                                    palette: root.theme
                                    text: "启动目标"
                                    tone: "accent"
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
                                text: ((modelData.name || modelData.id) !== modelData.id ? (modelData.id + " · ") : "") + (modelData.mainClass || "等待版本信息补全")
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
                            iconName: "package"
                            onClicked: root.openModsDialog(modelData.id)
                        }
                        AppButton {
                            palette: root.theme
                            compact: true
                            variant: "ghost"
                            iconName: "settings"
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
                            visible: root.selectedVersion !== modelData.id
                            palette: root.theme
                            compact: true
                            variant: "ghost"
                            iconName: "check"
                            onClicked: root.versionSelected(modelData.id)
                        }
                        AppButton {
                            palette: root.theme
                            variant: backend.runningInstanceIds.indexOf(modelData.id) >= 0
                                     ? "secondary" : (root.selectedVersion === modelData.id ? "primary" : "secondary")
                            iconName: backend.runningInstanceIds.indexOf(modelData.id) >= 0 ? "square" : "play"
                            text: backend.runningInstanceIds.indexOf(modelData.id) >= 0 ? "终止" : "启动"
                            onClicked: {
                                root.versionSelected(modelData.id)
                                if (backend.runningInstanceIds.indexOf(modelData.id) >= 0) backend.terminateInstance(modelData.id)
                                else backend.launch(modelData.id)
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
                                model: {
                                    backend.pluginManager.uiHub.slotRevision
                                    const items = [
                                    
                                    { action: "favorite", icon: row.modelData.favorite ? "starFilled" : "star", label: row.modelData.favorite ? "取消收藏" : "收藏", danger: false },
                                    { action: "rename", icon: "pencil", label: "重命名", danger: false },
                                    { action: "icon", icon: "cube", label: "更换图标…", danger: false },
                                    { action: "settings", icon: "settings", label: "实例设置…", danger: false },
                                    { action: "copy", icon: "copy", label: "复制实例", danger: false },
                                    { action: "mods", icon: "package", label: "管理 Mod", danger: false },
                                    { action: "export", icon: "package", label: "导出整合包", danger: false },
                                    { action: "backup", icon: "hardDrive", label: "备份与恢复", danger: false },
                                    { action: "tools", icon: "hardDrive", label: "存档 / 截图 / 配置", danger: false },
                                    { action: "repair", icon: "wrench", label: "校验并修复文件", danger: false },
                                    { action: "preview", icon: "terminal", label: "预览启动命令", danger: false },
                                    { action: "script", icon: "terminal", label: "导出启动脚本", danger: false },
                                    { action: "delete", icon: "trash", label: "删除实例", danger: true }
                                    ]
                                    const slots = backend.pluginManager.uiHub.slotItems("instance.menu")
                                    for (let i = 0; i < slots.length; ++i) {
                                        items.push({ action: "__slot__", handle: slots[i].handle,
                                                     icon: slots[i].icon || "plug", label: slots[i].label, danger: false })
                                    }
                                    return items
                                }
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
                                            if (modelData.action === "__slot__") {
                                                backend.pluginManager.uiHub.openSlotDialog(modelData.handle, { instanceId: row.instanceId, pageId: "instances" })
                                            } else {
                                                root.handleRowAction(modelData.action, row.instanceId)
                                            }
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
                    text: root.searchText.length > 0 ? "没有匹配的实例" : "还没有可用的实例"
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
                    onClicked: root.navigateRequested("downloads")
                }
            }
        }
        }
    }

    Dialog {
        id: settingsDialog
        property string instanceId: ""
        property string iconSource: "qrc:/assets/blocks/grass.png"
        property int tabIndex: 0
        property int gcIndex: 0
        readonly property var accountModel: [{id: "", name: "跟随主界面账户（默认）"}].concat(backend.accounts)
        readonly property var gcModel: [
            {label: "跟随全局（当前：" + backend.setting("launch/gcMode", "auto") + "）", value: "auto"},
            {label: "自动 / G1GC（Mojang 调优）", value: "g1"},
            {label: "ZGC（低延迟）", value: "zgc"},
            {label: "不添加 GC 参数", value: "none"}
        ]
        property int accountIndex: 0
        modal: true
        anchors.centerIn: parent
        width: 660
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
            spacing: 10

            RowLayout {

                Layout.fillWidth: true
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
                Item { Layout.fillWidth: true }
                AppButton {
                    palette: root.theme
                    compact: true
                    variant: "ghost"
                    iconName: "close"
                    onClicked: settingsDialog.close()
                }
                }

            RowLayout {
                spacing: 8
                Layout.fillWidth: true
                AppButton {
                    palette: root.theme
                    compact: true
                    variant: settingsDialog.tabIndex === 0 ? "primary" : "ghost"
                    text: "基础设置"
                    onClicked: settingsDialog.tabIndex = 0
                }
                AppButton {
                    palette: root.theme
                    compact: true
                    variant: settingsDialog.tabIndex === 1 ? "primary" : "ghost"
                    text: "高级参数与启动"
                    onClicked: settingsDialog.tabIndex = 1
                }
                Item { Layout.fillWidth: true }
                AppButton {
                    visible: settingsDialog.tabIndex === 1
                    palette: root.theme; compact: true; variant: "secondary"; iconName: "terminal"
                    text: "预览命令"
                    onClicked: root.showLaunchPreview(settingsDialog.instanceId)
                }
                AppButton {
                    visible: settingsDialog.tabIndex === 1
                    palette: root.theme; compact: true; variant: "secondary"; iconName: "save"
                    text: "导出脚本…"
                    onClicked: {
                        scriptExportFolderDialog.targetInstanceId = settingsDialog.instanceId
                        scriptExportFolderDialog.open()
                    }
                }
            }

            StackLayout {
                Layout.fillWidth: true
                currentIndex: settingsDialog.tabIndex

                // Tab 0: 基础设置
                ScrollView {
                    Layout.preferredHeight: 410
                    Layout.fillWidth: true
                    clip: true
                    contentWidth: availableWidth

                    ColumnLayout {
                        width: settingsDialog.availableWidth - 8
                        spacing: 10

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10
                            Text { text: "显示名称"; color: root.theme.secondaryText; font.pixelSize: 13; Layout.preferredWidth: 84 }
                            Field { id: nameField; palette: root.theme; Layout.fillWidth: true; placeholderText: "留空时显示版本号" }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10
                            Text { text: "Java 路径"; color: root.theme.secondaryText; font.pixelSize: 13; Layout.preferredWidth: 84 }
                            Field { id: javaField; palette: root.theme; Layout.fillWidth: true; placeholderText: "留空自动按 Java 区间选择；也可指定 javaw.exe 路径" }
                            AppButton { palette: root.theme; compact: true; text: "浏览…"; onClicked: instanceJavaDialog.open() }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10
                            Text { text: "启动账户"; color: root.theme.secondaryText; font.pixelSize: 13; Layout.preferredWidth: 84 }
                            ComboBox {
                                id: accountCombo
                                model: settingsDialog.accountModel
                                textRole: "name"
                                currentIndex: settingsDialog.accountIndex
                                onActivated: settingsDialog.accountIndex = currentIndex
                                Layout.fillWidth: true
                            }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10
                            Text { text: "图标"; color: root.theme.secondaryText; font.pixelSize: 13; Layout.preferredWidth: 84 }
                            Rectangle {
                                width: 32; height: 32; radius: 8
                                color: root.theme.surfaceAlt
                                Image { anchors.centerIn: parent; width: 24; height: 24; source: settingsDialog.iconSource; fillMode: Image.PreserveAspectFit }
                            }
                            AppButton {
                                palette: root.theme; compact: true; iconName: "cube"; text: "更换图标…"
                                onClicked: root.openIconDialog(settingsDialog.instanceId)
                            }
                            Item { Layout.fillWidth: true }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10
                            Text { text: "内存上限"; color: root.theme.secondaryText; font.pixelSize: 13; Layout.preferredWidth: 84 }
                            Field {
                                id: memoryField; palette: root.theme; Layout.fillWidth: true
                                placeholderText: "留空跟随全局（当前 " + backend.setting("launch/memoryMb", 4096) + " MB）"
                            }
                            Text { text: "MB"; color: root.theme.mutedText; font.pixelSize: 12 }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10
                            Text { text: "窗口尺寸"; color: root.theme.secondaryText; font.pixelSize: 13; Layout.preferredWidth: 84 }
                            Field {
                                id: widthField; palette: root.theme; Layout.fillWidth: true
                                placeholderText: "宽 · 全局 " + backend.setting("launch/width", 854)
                            }
                            Text { text: "×"; color: root.theme.mutedText; font.pixelSize: 13 }
                            Field {
                                id: heightField; palette: root.theme; Layout.fillWidth: true
                                placeholderText: "高 · 全局 " + backend.setting("launch/height", 480)
                            }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Text { text: "版本隔离（独立游戏目录）"; color: root.theme.text; font.pixelSize: 13 }
                                Text { text: "开启：存档/Mod/配置放在独立实例目录；关闭：与版本目录共享 .minecraft 结构（保留各自 natives）"; color: root.theme.mutedText; font.pixelSize: 11; wrapMode: Text.Wrap; Layout.fillWidth: true }
                            }
                            AppSwitch { id: isolatedSwitch; palette: root.theme }
                        }
                        Callout {
                            Layout.fillWidth: true
                            palette: root.theme
                            text: "留空或填 0 表示跟随设置页全局值。关闭版本隔离后关闭隔离前产生的旧存档仍保留在原实例目录中，可手动移回。"
                        }
                    }
                }

                // Tab 1: 高级参数与启动
                ScrollView {
                    id: advancedScroll
                    Layout.preferredHeight: 410
                    Layout.fillWidth: true
                    clip: true
                    contentWidth: availableWidth

                    ColumnLayout {
                        width: advancedScroll.availableWidth
                        spacing: 9

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10
                            Text { text: "垃圾回收器"; color: root.theme.secondaryText; font.pixelSize: 13; Layout.preferredWidth: 84 }
                            ComboBox {
                                model: settingsDialog.gcModel
                                textRole: "label"
                                currentIndex: settingsDialog.gcIndex
                                onActivated: settingsDialog.gcIndex = currentIndex
                                Layout.fillWidth: true
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            Text { text: "自定义 JVM 参数（覆盖全局同名参数，支持 -Xmx 覆盖内存上限）"; color: root.theme.secondaryText; font.pixelSize: 12 }
                            Field { id: jvmArgsField; palette: root.theme; Layout.fillWidth: true; placeholderText: "例如 -XX:+UnlockExperimentalVMOptions -Dsun.java2d.opengl=true" }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            Text { text: "自定义游戏参数（引号感知拆分与去重）"; color: root.theme.secondaryText; font.pixelSize: 12 }
                            Field { id: gameArgsField; palette: root.theme; Layout.fillWidth: true; placeholderText: "例如 --fullscreen 或 --demo" }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            Text { text: "自动进服服务器（1.20.2+ 用 Quick Play，旧版 --server/--port）"; color: root.theme.secondaryText; font.pixelSize: 12 }
                            Field { id: serverAddressField; palette: root.theme; Layout.fillWidth: true; placeholderText: "例如 play.example.com 或 play.example.com:25565，留空不进服" }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            Text { text: "离线自定义皮肤（打包为临时资源包，无需重启即可换肤）"; color: root.theme.secondaryText; font.pixelSize: 12 }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Field { id: offlineSkinField; palette: root.theme; Layout.fillWidth: true; placeholderText: "选择 64×64 PNG 皮肤，留空不启用" }
                                AppButton { palette: root.theme; compact: true; text: "选择…"; onClicked: skinFileDialog.open() }
                                Text { text: "纤细"; color: root.theme.mutedText; font.pixelSize: 12 }
                                AppSwitch { id: slimSkinSwitch; palette: root.theme }
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            RowLayout {
                                Layout.fillWidth: true
                                Text { text: "启动前命令"; color: root.theme.secondaryText; font.pixelSize: 12; Layout.fillWidth: true }
                                Text { text: "等待执行完成"; color: root.theme.mutedText; font.pixelSize: 11 }
                                AppSwitch { id: preLaunchWaitSwitch; palette: root.theme }
                            }
                            Field { id: preLaunchField; palette: root.theme; Layout.fillWidth: true; placeholderText: "例如连接 VPN / 启动加速脚本；失败会中止启动并提示" }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            Text { text: "游戏启动后命令（不阻塞游戏）"; color: root.theme.secondaryText; font.pixelSize: 12 }
                            Field { id: postLaunchField; palette: root.theme; Layout.fillWidth: true; placeholderText: "可选，例如性能监控工具命令" }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 20
                            RowLayout {
                                spacing: 8
                                AppSwitch { id: minimizeSwitch; palette: root.theme }
                                Text { text: "启动后最小化窗口"; color: root.theme.text; font.pixelSize: 12 }
                            }
                            RowLayout {
                                spacing: 8
                                AppSwitch { id: autoCheckSwitch; palette: root.theme }
                                Text { text: "启动前校验文件"; color: root.theme.text; font.pixelSize: 12 }
                            }
                            RowLayout {
                                visible: Qt.platform.os === "windows"
                                spacing: 8
                                AppSwitch { id: dgpuSwitch; palette: root.theme }
                                Text { text: "独显优先"; color: root.theme.text; font.pixelSize: 12 }
                            }
                        }
                        Text { text: "提示：路径含 ! 或 ; 会在启动前拦截并提示；开关类修改在点击“保存”后生效。"; color: root.theme.mutedText; font.pixelSize: 11 }
                    }
                }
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
        id: iconDialog
        property string instanceId: ""
        readonly property var options: backend.instanceIconOptions()
        modal: true
        anchors.centerIn: parent
        width: 560
        padding: 20
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            radius: 12
            color: root.theme.surface
            border.width: 1
            border.color: root.theme.border
        }

        contentItem: ColumnLayout {
            spacing: 12

            RowLayout {

                Layout.fillWidth: true
                spacing: 10
                Rectangle {
                    width: 40
                    height: 40
                    radius: 10
                    color: root.theme.accentSoft
                    Icon { anchors.centerIn: parent; name: "cube"; size: 20; color: root.theme.accentText }
                }
                ColumnLayout {
                    spacing: 2
                    Layout.fillWidth: true
                    Text { text: "更换实例图标"; color: root.theme.text; font.pixelSize: 16; font.weight: Font.Bold }
                    Text {
                        text: iconDialog.instanceId + " · 与 PCL2 图标设置互通"
                        color: root.theme.mutedText
                        font.pixelSize: 12
                        elide: Text.ElideMiddle
                        Layout.fillWidth: true
                    }
                }
                Item { Layout.fillWidth: true }
                AppButton {
                    palette: root.theme
                    compact: true
                    variant: "ghost"
                    iconName: "close"
                    onClicked: iconDialog.close()
                }
                }

            GridLayout {
                columns: 5
                columnSpacing: 8
                rowSpacing: 8
                Layout.fillWidth: true

                Repeater {
                    model: iconDialog.options
                    delegate: Rectangle {
                        id: iconCell
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        height: 100
                        radius: 10
                        color: root.theme.surfaceAlt
                        border.width: iconCellHover.hovered ? 1 : 0
                        border.color: root.theme.accent
                        HoverHandler { id: iconCellHover }

                        readonly property string mainLabel: modelData.label.indexOf("（") > 0 ? modelData.label.split("（")[0] : modelData.label
                        readonly property string subLabel: modelData.label.indexOf("（") > 0 ? modelData.label.split("（")[1].replace("）", "") : ""
                        ColumnLayout {
                            anchors.centerIn: parent
                            spacing: 2
                            width: parent.width - 6
                            Item {
                                Layout.alignment: Qt.AlignHCenter
                                Layout.bottomMargin: 2
                                Layout.preferredWidth: 34
                                Layout.preferredHeight: 34
                                Image {
                                    anchors.fill: parent
                                    visible: modelData.key !== "auto"
                                    source: modelData.source
                                    sourceSize.width: 64
                                    sourceSize.height: 64
                                    fillMode: Image.PreserveAspectFit
                                    smooth: false
                                }
                                Icon {
                                    anchors.centerIn: parent
                                    visible: modelData.key === "auto"
                                    name: "layers"
                                    size: 26
                                    color: root.theme.accentText
                                }
                            }
                            Text {
                                text: iconCell.mainLabel
                                color: root.theme.text
                                font.pixelSize: 12
                                font.weight: Font.Medium
                                horizontalAlignment: Text.AlignHCenter
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            Text {
                                visible: iconCell.subLabel.length > 0
                                text: iconCell.subLabel
                                color: root.theme.mutedText
                                font.pixelSize: 10
                                horizontalAlignment: Text.AlignHCenter
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (backend.setInstanceIcon(iconDialog.instanceId, modelData.key, "")) iconDialog.close()
                            }
                        }
                    }
                }
            }

            Callout {
                palette: root.theme
                Layout.fillWidth: true
                text: "“自动”按版本类型选择（快照用命令方块、远古版本用圆石等）；整合包图标与自定义图片保存在版本目录的 PCL/Logo.png。"
            }
        }

        footer: Item {
            width: iconDialog.availableWidth
            implicitHeight: 40
            RowLayout {
                anchors.right: parent.right
                spacing: 8
                AppButton {
                    palette: root.theme
                    variant: "primary"
                    iconName: "plus"
                    text: "自定义图片…"
                    onClicked: {
                        iconFileDialog.targetInstanceId = iconDialog.instanceId
                        iconFileDialog.open()
                    }
                }
                AppButton {
                    palette: root.theme
                    text: "关闭"
                    onClicked: iconDialog.close()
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

                Layout.fillWidth: true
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
                Item { Layout.fillWidth: true }
                AppButton {
                    palette: root.theme
                    compact: true
                    variant: "ghost"
                    iconName: "close"
                    onClicked: renameDialog.close()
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

                Layout.fillWidth: true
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
                Item { Layout.fillWidth: true }
                AppButton {
                    palette: root.theme
                    compact: true
                    variant: "ghost"
                    iconName: "close"
                    onClicked: deleteDialog.close()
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
                    visible: !backend.isExternalInstance(deleteDialog.instanceId)
                    color: root.theme.secondaryText
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                    Layout.maximumWidth: 100000
                }
                Text {
                    text: "该实例直接引用原目录，删除只会解除引用与版本登记，你的游戏文件夹（存档、Mod 等）不会被改动。"
                    visible: backend.isExternalInstance(deleteDialog.instanceId)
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

    Dialog {
        id: modsDialog
        property string instanceId: ""
        property var mods: []
        property string search: ""
        property var checkedMap: ({})
        readonly property var filtered: {
            const q = String(search === undefined ? "" : search).trim().toLowerCase()
            const list = mods === undefined ? [] : mods
            if (q.length === 0) return list
            const out = []
            for (let i = 0; i < list.length; ++i) {
                const m = list[i]
                if (String(m.name || "").toLowerCase().indexOf(q) >= 0
                    || String(m.file || "").toLowerCase().indexOf(q) >= 0
                    || String(m.description || "").toLowerCase().indexOf(q) >= 0) {
                    out.push(m)
                }
            }
            return out
        }
        readonly property int enabledCount: {
            let n = 0
            for (let i = 0; i < mods.length; ++i) if (mods[i].enabled) ++n
            return n
        }
        readonly property int updateCount: {
            let n = 0
            for (let i = 0; i < mods.length; ++i) if (mods[i].hasUpdate) ++n
            return n
        }
        readonly property var checkedFiles: {
            const out = []
            for (const k in checkedMap) if (checkedMap[k]) out.push(k)
            return out
        }

        function refresh() {
            mods = backend.instanceMods(instanceId)
            const next = {}
            for (let i = 0; i < mods.length; ++i) {
                if (checkedMap[mods[i].file]) next[mods[i].file] = true
            }
            checkedMap = next
        }

        function reloadCached() {
            const list = backend.cachedInstanceMods(instanceId)
            if (list && list.length > 0 || mods.length === 0) mods = list
            else mods = backend.instanceMods(instanceId)
        }

        function toggleCheck(file, val) {
            const c = Object.assign({}, checkedMap)
            c[file] = val
            checkedMap = c
        }

        Connections {
            target: backend
            function onInstanceModsChanged(id) {
                if (id === modsDialog.instanceId) modsDialog.reloadCached()
            }
            function onModUpdatesChanged(id) {
                if (id === modsDialog.instanceId) modsDialog.mods = backend.instanceMods(id)
            }
        }

        modal: true
        anchors.centerIn: parent
        width: 780
        height: 668
        padding: 20
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            radius: 10
            color: root.theme.surface
            border.width: 1
            border.color: root.theme.border
        }

        contentItem: ColumnLayout {
            Layout.maximumWidth: 100000
            spacing: 10

            RowLayout {

                Layout.fillWidth: true
                spacing: 10
                Rectangle {
                    implicitWidth: 36
                    implicitHeight: 36
                    Layout.preferredWidth: 36
                    Layout.preferredHeight: 36
                    radius: 10
                    color: root.theme.accentSoft
                    Icon { anchors.centerIn: parent; name: "package"; size: 18; color: root.theme.accentText }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text { text: "管理 Mod"; color: root.theme.text; font.pixelSize: 16; font.weight: Font.Bold }
                    Text {
                        text: root.instanceLabel(modsDialog.instanceId) + " · 已启用 " + modsDialog.enabledCount + " / " + modsDialog.mods.length
                              + (modsDialog.updateCount > 0 ? " · " + modsDialog.updateCount + " 个可更新" : "")
                        color: root.theme.mutedText
                        font.pixelSize: 12
                        elide: Text.ElideMiddle
                        Layout.fillWidth: true
                    }
                }
                Badge { visible: modsDialog.updateCount > 0; palette: root.theme; text: modsDialog.updateCount + " 个更新"; tone: "amber" }
                Item { Layout.fillWidth: true }
                AppButton {
                    palette: root.theme
                    compact: true
                    variant: "ghost"
                    iconName: "close"
                    onClicked: modsDialog.close()
                }
                }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Field {
                    id: modSearchField
                    Layout.fillWidth: true
                    palette: root.theme
                    placeholderText: "搜索 Mod 名称、文件名或简介"
                    onTextChanged: modsDialog.search = text
                }
                AppButton {
                    palette: root.theme; compact: true; iconName: "plus"; text: "导入 Mod"
                    onClicked: modJarImportDialog.open()
                }
                AppButton {
                    palette: root.theme; compact: true; iconName: "refresh"
                    text: backend.modUpdatesChecking ? "检查中…" : "检查更新"
                    enabled: !backend.modUpdatesChecking
                    onClicked: backend.checkModUpdates(modsDialog.instanceId)
                }
                AppButton {
                    visible: modsDialog.updateCount > 0
                    palette: root.theme; compact: true; variant: "primary"; iconName: "arrowRight"
                    text: "更新全部 (" + modsDialog.updateCount + ")"
                    onClicked: {
                        const files = []
                        for (let i = 0; i < modsDialog.mods.length; ++i)
                            if (modsDialog.mods[i].hasUpdate) files.push(modsDialog.mods[i].file)
                        backend.updateInstanceMods(modsDialog.instanceId, files)
                    }
                }
            }

            AppProgress {
                visible: backend.modUpdatesChecking
                palette: root.theme
                Layout.fillWidth: true
                value: backend.modUpdatesProgress
                running: true
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                AppButton {
                    palette: root.theme; compact: true; variant: "ghost"
                    text: modsDialog.checkedFiles.length === modsDialog.filtered.length && modsDialog.filtered.length > 0 ? "取消全选" : "全选"
                    onClicked: {
                        const c = {}
                        const selectAll = !(modsDialog.checkedFiles.length === modsDialog.filtered.length && modsDialog.filtered.length > 0)
                        for (let i = 0; i < modsDialog.filtered.length; ++i) c[modsDialog.filtered[i].file] = selectAll
                        modsDialog.checkedMap = c
                    }
                }
                Text { text: "已选 " + modsDialog.checkedFiles.length; color: root.theme.mutedText; font.pixelSize: 11 }
                AppButton {
                    palette: root.theme; compact: true; text: "批量启用"
                    enabled: modsDialog.checkedFiles.length > 0
                    onClicked: backend.setModsEnabledBatch(modsDialog.instanceId, modsDialog.checkedFiles, true)
                }
                AppButton {
                    palette: root.theme; compact: true; text: "批量禁用"
                    enabled: modsDialog.checkedFiles.length > 0
                    onClicked: backend.setModsEnabledBatch(modsDialog.instanceId, modsDialog.checkedFiles, false)
                }
                AppButton {
                    palette: root.theme; compact: true; text: "批量删除"
                    enabled: modsDialog.checkedFiles.length > 0
                    onClicked: backend.deleteInstanceModsBatch(modsDialog.instanceId, modsDialog.checkedFiles)
                }
                Item { Layout.fillWidth: true }
                AppButton {
                    palette: root.theme; compact: true; variant: "ghost"; iconName: "folder"; text: "Mod 目录"
                    onClicked: backend.openInstanceModsDir(modsDialog.instanceId)
                }
            }

            RowLayout {
                visible: modsSlotRepeater.count > 0
                Layout.fillWidth: true
                spacing: 6
                Text { text: "插件工具："; color: root.theme.mutedText; font.pixelSize: 11 }
                Repeater {
                    id: modsSlotRepeater
                    model: {
                        backend.pluginManager.uiHub.slotRevision
                        return backend.pluginManager.uiHub.slotItems("mods.toolbar")
                    }
                    AppButton {
                        required property var modelData
                        palette: root.theme; compact: true; variant: "secondary"
                        iconName: modelData.icon || "plug"
                        text: modelData.label
                        onClicked: backend.pluginManager.uiHub.openSlotDialog(modelData.handle, { instanceId: modsDialog.instanceId, pageId: "instances" })
                    }
                }
                Item { Layout.fillWidth: true }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: root.theme.border
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                Text {
                    anchors.centerIn: parent
                    visible: modsDialog.filtered.length === 0
                    text: modsDialog.mods.length === 0 ? "实例还没有安装 Mod\n可点击“导入 Mod”或直接拖入 .jar 文件，也可到下载页搜索"
                                                       : "没有匹配的 Mod"
                    color: root.theme.mutedText
                    font.pixelSize: 13
                    horizontalAlignment: Text.AlignHCenter
                }

                ListView {
                    id: modsList
                    anchors.fill: parent
                    clip: true
                    spacing: 6
                    model: modsDialog.filtered
                    delegate: Rectangle {
                        id: modRow
                        required property var modelData
                        width: modsList.width
                        height: 62
                        radius: 9
                        color: modelData.hasUpdate ? Qt.alpha(root.theme.accent, 0.08) : root.theme.surfaceAlt
                        opacity: modelData.enabled ? 1 : 0.6

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 12
                            spacing: 10

                            CheckBox {
                                checked: modsDialog.checkedMap[modRow.modelData.file] === true
                                onToggled: modsDialog.toggleCheck(modRow.modelData.file, checked)
                            }

                            Rectangle {
                                implicitWidth: 34
                                implicitHeight: 34
                                Layout.preferredWidth: 34
                                Layout.preferredHeight: 34
                                radius: 8
                                color: root.theme.surface
                                border.width: 1
                                border.color: root.theme.border
                                clip: true
                                Image {
                                    anchors.fill: parent
                                    visible: (modRow.modelData.iconFile || "").length > 0
                                    source: visible ? "file://" + modRow.modelData.iconFile : ""
                                    fillMode: Image.PreserveAspectFit
                                    asynchronous: true
                                }
                                Icon {
                                    anchors.centerIn: parent
                                    visible: (modRow.modelData.iconFile || "").length === 0
                                    name: "package"
                                    size: 16
                                    color: root.theme.mutedText
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    Text {
                                        text: modRow.modelData.name + ((modRow.modelData.version || "").length > 0 ? " " + modRow.modelData.version : "")
                                        color: root.theme.text
                                        font.pixelSize: 13
                                        font.weight: Font.DemiBold
                                        elide: Text.ElideRight
                                        Layout.maximumWidth: 340
                                    }
                                    Badge {
                                        visible: !!modRow.modelData.loader && modRow.modelData.loader !== "legacy"
                                        palette: root.theme; text: modRow.modelData.loader || ""; tone: "teal"
                                    }
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: (modRow.modelData.hasUpdate ? ("有更新 → " + (modRow.modelData.updateVersion || "") + " · ") : "") + modRow.modelData.file
                                    color: modRow.modelData.hasUpdate ? root.theme.accentText : root.theme.mutedText
                                    font.pixelSize: 11
                                    elide: Text.ElideMiddle
                                }
                            }

                            AppButton {
                                visible: !!modRow.modelData.hasUpdate
                                palette: root.theme; compact: true; variant: "secondary"
                                text: "更新"
                                onClicked: backend.updateInstanceMods(modsDialog.instanceId, [modRow.modelData.file])
                            }

                            Text {
                                visible: !modRow.modelData.enabled
                                text: "已禁用"
                                color: root.theme.warning
                                font.pixelSize: 11
                            }

                            AppSwitch {
                                palette: root.theme
                                checked: modRow.modelData.enabled
                                onToggled: {
                                    backend.setModEnabled(modsDialog.instanceId, modRow.modelData.file, checked)
                                    // 乐观更新当前行显示，权威列表由 onInstanceModsChanged 刷新
                                    const next = modsDialog.mods.slice()
                                    for (let i = 0; i < next.length; ++i) {
                                        if (next[i].file === modRow.modelData.file) {
                                            const copy = Object.assign({}, next[i])
                                            copy.enabled = checked
                                            copy.file = checked ? copy.file.replace(/\.disabled$/, "") : (copy.file + ".disabled")
                                            next[i] = copy
                                            break
                                        }
                                    }
                                    modsDialog.mods = next
                                }
                            }

                            AppButton {
                                palette: root.theme
                                compact: true
                                variant: "ghost"
                                iconName: "trash"
                                text: ""
                                onClicked: {
                                    backend.deleteInstanceMod(modsDialog.instanceId, modRow.modelData.file)
                                    modsDialog.mods = modsDialog.mods.filter(m => m.file !== modRow.modelData.file)
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    anchors.fill: parent
                    visible: modDrop.containsDrag
                    radius: 10
                    color: Qt.alpha(root.theme.accent, 0.12)
                    border.width: 2
                    border.color: root.theme.accent
                    Text { anchors.centerIn: parent; text: "松开鼠标以导入 Mod (.jar)"; color: root.theme.accentText; font.weight: Font.Bold }
                    DropArea {
                        id: modDrop
                        anchors.fill: parent
                        onDropped: function(drop) {
                            if (drop.urls) backend.installLocalModFiles(modsDialog.instanceId, drop.urls)
                        }
                    }
                }
            }
        }

        footer: Item {
            implicitHeight: 38
            RowLayout {
                anchors.right: parent.right
                spacing: 8
                AppButton {
                    palette: root.theme
                    text: "关闭"
                    onClicked: modsDialog.close()
                }
            }
        }
    }

    Dialog {
        id: toolsDialog
        property string instanceId: ""
        property var worlds: []
        property var shots: []
        property var options: ({})
        readonly property var difficultyModel: [{text: "和平", value: "peaceful"}, {text: "简单", value: "easy"}, {text: "普通", value: "normal"}, {text: "困难", value: "hard"}]
        readonly property var gamemodeModel: [{text: "生存", value: "survival"}, {text: "创造", value: "creative"}, {text: "冒险", value: "adventure"}, {text: "旁观", value: "spectator"}]

        function comboIndex(values, current) {
            const v = String(current === undefined ? "" : current)
            for (let i = 0; i < values.length; ++i) if (values[i].value === v) return i
            return 0
        }

        function refresh() {
            worlds = backend.instanceWorlds(instanceId)
            shots = backend.instanceScreenshots(instanceId)
            options = backend.instanceGameOptions(instanceId)
            // ComboBox 的声明式 currentIndex 会被 model 赋值重置，改为命令式设置
            difficultyCombo.currentIndex = comboIndex(difficultyModel, options.difficulty)
            gamemodeCombo.currentIndex = comboIndex(gamemodeModel, options.gamemode)
        }

        function fmtSize(bytes) {
            const v = Number(bytes) || 0
            if (v >= 1073741824) return (v / 1073741824).toFixed(2) + " GB"
            if (v >= 1048576) return (v / 1048576).toFixed(1) + " MB"
            if (v >= 1024) return (v / 1024).toFixed(0) + " KB"
            return v + " B"
        }

        function fmtTime(ms) {
            return new Date(ms).toLocaleString(Qt.locale("zh-CN"), "yyyy-MM-dd HH:mm")
        }

        modal: true
        anchors.centerIn: parent
        width: 680
        height: 640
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

                Layout.fillWidth: true
                spacing: 10
                Rectangle {
                    implicitWidth: 36
                    implicitHeight: 36
                    Layout.preferredWidth: 36
                    Layout.preferredHeight: 36
                    radius: 10
                    color: root.theme.accentSoft
                    Icon { anchors.centerIn: parent; name: "hardDrive"; size: 18; color: root.theme.accentText }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text { text: "存档 / 截图 / 配置"; color: root.theme.text; font.pixelSize: 16; font.weight: Font.Bold }
                    Text {
                        text: root.instanceLabel(toolsDialog.instanceId)
                        color: root.theme.mutedText
                        font.pixelSize: 12
                        elide: Text.ElideMiddle
                        Layout.fillWidth: true
                    }
                }
                Item { Layout.fillWidth: true }
                AppButton {
                    palette: root.theme
                    compact: true
                    variant: "ghost"
                    iconName: "close"
                    onClicked: toolsDialog.close()
                }
                }

            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true

                ColumnLayout {
                    width: toolsDialog.availableWidth
                    spacing: 14

                    // 存档
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        RowLayout {
                            Layout.fillWidth: true
                            Text { text: "存档"; color: root.theme.text; font.pixelSize: 14; font.weight: Font.Bold }
                            Text { text: "(" + toolsDialog.worlds.length + ")"; color: root.theme.mutedText; font.pixelSize: 12 }
                            Item { Layout.fillWidth: true }
                            AppButton {
                                palette: root.theme
                                compact: true
                                variant: "secondary"
                                iconName: "folder"
                                text: "打开存档目录"
                                onClicked: backend.openInstanceSubDir(toolsDialog.instanceId, "saves")
                            }
                        }

                        Text {
                            visible: toolsDialog.worlds.length === 0
                            text: "还没有存档"
                            color: root.theme.mutedText
                            font.pixelSize: 12
                        }

                        Repeater {
                            model: toolsDialog.worlds
                            delegate: Rectangle {
                                id: worldRow
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: 44
                                radius: 8
                                color: root.theme.surfaceAlt

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 12
                                    spacing: 10
                                    Icon { name: "cube"; size: 16; color: root.theme.secondaryText }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Text {
                                            text: worldRow.modelData.title || worldRow.modelData.name
                                            color: root.theme.text
                                            font.pixelSize: 13
                                            font.weight: Font.DemiBold
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                        Text {
                                            text: (worldRow.modelData.versionName ? ("MC " + worldRow.modelData.versionName + " · ") : "")
                                                  + toolsDialog.fmtSize(worldRow.modelData.size) + " · " + toolsDialog.fmtTime(worldRow.modelData.modified)
                                            color: root.theme.mutedText
                                            font.pixelSize: 11
                                        }
                                    }
                                    AppButton {
                                        palette: root.theme
                                        compact: true
                                        variant: "ghost"
                                        iconName: "trash"
                                        text: ""
                                        onClicked: {
                                            if (backend.deleteWorld(toolsDialog.instanceId, worldRow.modelData.name)) {
                                                toolsDialog.refresh()
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // 截图
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        RowLayout {
                            Layout.fillWidth: true
                            Text { text: "截图"; color: root.theme.text; font.pixelSize: 14; font.weight: Font.Bold }
                            Text { text: "(" + toolsDialog.shots.length + ")"; color: root.theme.mutedText; font.pixelSize: 12 }
                            Item { Layout.fillWidth: true }
                            AppButton {
                                palette: root.theme
                                compact: true
                                variant: "secondary"
                                iconName: "folder"
                                text: "打开截图目录"
                                onClicked: backend.openInstanceSubDir(toolsDialog.instanceId, "screenshots")
                            }
                        }

                        Text {
                            visible: toolsDialog.shots.length === 0
                            text: "游戏内按 F2 截图后会显示在这里"
                            color: root.theme.mutedText
                            font.pixelSize: 12
                        }

                        Flow {
                            visible: toolsDialog.shots.length > 0
                            Layout.fillWidth: true
                            spacing: 8

                            Repeater {
                                model: toolsDialog.shots.slice(0, 12)
                                delegate: Rectangle {
                                    id: shotThumb
                                    required property var modelData
                                    width: 96
                                    height: 88
                                    radius: 8
                                    color: root.theme.surfaceAlt
                                    border.width: 1
                                    border.color: root.theme.border

                                    Image {
                                        anchors.fill: parent
                                        anchors.margins: 3
                                        source: "file://" + backend.instanceDir(toolsDialog.instanceId) + "/screenshots/" + shotThumb.modelData.file
                                        fillMode: Image.PreserveAspectCrop
                                        asynchronous: true
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: backend.openScreenshotFile(toolsDialog.instanceId, shotThumb.modelData.file)
                                    }
                                    Rectangle {
                                        width: 18
                                        height: 18
                                        radius: 9
                                        anchors.top: parent.top
                                        anchors.right: parent.right
                                        anchors.margins: 3
                                        color: root.theme.dark ? Qt.alpha("#000000", 0.55) : Qt.alpha("#ffffff", 0.85)
                                        Icon { anchors.centerIn: parent; name: "trash"; size: 10; color: root.theme.danger }
                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: {
                                                if (backend.deleteScreenshot(toolsDialog.instanceId, shotThumb.modelData.file)) {
                                                    toolsDialog.refresh()
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // 配置
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Text { text: "常用游戏配置（options.txt）"; color: root.theme.text; font.pixelSize: 14; font.weight: Font.Bold }

                        GridLayout {
                            Layout.fillWidth: true
                            columns: 2
                            columnSpacing: 18
                            rowSpacing: 8

                            ColumnLayout {
                                spacing: 3
                                Text { text: "渲染距离"; color: root.theme.text; font.pixelSize: 13 }
                                RowLayout {
                                    spacing: 6
                                    AppSpinBox { id: renderDistanceSpin; palette: root.theme; from: 2; to: 32; value: parseInt(toolsDialog.options.renderDistance) || 12; implicitWidth: 120 }
                                    Text { text: "区块"; color: root.theme.mutedText; font.pixelSize: 12 }
                                }
                            }

                            ColumnLayout {
                                spacing: 3
                                Text { text: "模拟距离"; color: root.theme.text; font.pixelSize: 13 }
                                RowLayout {
                                    spacing: 6
                                    AppSpinBox { id: simulationDistanceSpin; palette: root.theme; from: 5; to: 32; value: parseInt(toolsDialog.options.simulationDistance) || 10; implicitWidth: 120 }
                                    Text { text: "区块"; color: root.theme.mutedText; font.pixelSize: 12 }
                                }
                            }

                            ColumnLayout {
                                spacing: 3
                                Text { text: "最大帧率"; color: root.theme.text; font.pixelSize: 13 }
                                RowLayout {
                                    spacing: 6
                                    AppSpinBox { id: maxFpsSpin; palette: root.theme; from: 10; to: 999; value: parseInt(toolsDialog.options.maxFps) || 120; implicitWidth: 120 }
                                    Text { text: "FPS"; color: root.theme.mutedText; font.pixelSize: 12 }
                                }
                            }

                            ColumnLayout {
                                spacing: 3
                                Text { text: "GUI 缩放（0=自动）"; color: root.theme.text; font.pixelSize: 13 }
                                AppSpinBox { id: guiScaleSpin; palette: root.theme; from: 0; to: 4; value: parseInt(toolsDialog.options.guiScale) || 0; implicitWidth: 120 }
                            }

                            ColumnLayout {
                                spacing: 3
                                Text { text: "难度"; color: root.theme.text; font.pixelSize: 13 }
                                AppComboBox {
                                    id: difficultyCombo
                                    palette: root.theme
                                    implicitWidth: 120
                                    model: toolsDialog.difficultyModel
                                    textRole: "text"
                                }
                            }

                            ColumnLayout {
                                spacing: 3
                                Text { text: "游戏模式"; color: root.theme.text; font.pixelSize: 13 }
                                AppComboBox {
                                    id: gamemodeCombo
                                    palette: root.theme
                                    implicitWidth: 120
                                    model: toolsDialog.gamemodeModel
                                    textRole: "text"
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 14
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Text { text: "失焦自动暂停"; color: root.theme.text; font.pixelSize: 13 }
                            }
                            AppSwitch { id: pauseSwitch; palette: root.theme; checked: String(toolsDialog.options.pauseOnLostFocus) === "true" }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Text { text: "自动跳跃"; color: root.theme.text; font.pixelSize: 13 }
                            }
                            AppSwitch { id: autoJumpSwitch; palette: root.theme; checked: String(toolsDialog.options.autoJump) === "true" }
                        }
                    }
                }
            }
        }

        footer: Item {
            implicitHeight: 38
            RowLayout {
                anchors.right: parent.right
                spacing: 8
                AppButton {
                    palette: root.theme
                    text: "关闭"
                    onClicked: toolsDialog.close()
                }
                AppButton {
                    palette: root.theme
                    variant: "primary"
                    iconName: "save"
                    text: "保存配置"
                    onClicked: {
                        const ok = backend.saveInstanceGameOptions(toolsDialog.instanceId, {
                            "renderDistance": String(renderDistanceSpin.value),
                            "simulationDistance": String(simulationDistanceSpin.value),
                            "maxFps": String(maxFpsSpin.value),
                            "guiScale": String(guiScaleSpin.value),
                            "difficulty": toolsDialog.difficultyModel[difficultyCombo.currentIndex].value,
                            "gamemode": toolsDialog.gamemodeModel[gamemodeCombo.currentIndex].value,
                            "pauseOnLostFocus": pauseSwitch.checked ? "true" : "false",
                            "autoJump": autoJumpSwitch.checked ? "true" : "false"
                        })
                        if (ok) {
                            toolsDialog.close()
                            backend.notify("配置已保存，下次启动游戏生效", false)
                        }
                    }
                }
            }
        }
    }

    // 导出整合包（MCBBS 整合包标准）
    Dialog {
        id: exportDialog
        property string instanceId: ""
        property var packItems: []
        property var checks: ({})
        property string outputDir: ""
        property int formatIndex: 0
        function refresh() {
            formatIndex = 0
            exportDialog.packItems = backend.exportPackItems(exportDialog.instanceId)
            const c = {}
            for (const item of exportDialog.packItems) {
                // Mod / 配置 / 资源包 / 光影包 / 服务器默认勾选；地图与已禁用 Mod 默认不勾选
                c[item.key] = !(item.key === "saves" || item.key === "modsDisabled" || item.key === "screenshots")
            }
            exportDialog.checks = c
            exportDialog.outputDir = backend.dataRoot + "/导出"
            exportNameField.text = root.instanceLabel(exportDialog.instanceId).split("（")[0]
            exportVersionField.text = "1.0.0"
        }

        function fmtSize(bytes) {
            const v = Number(bytes) || 0
            if (v >= 1073741824) return (v / 1073741824).toFixed(2) + " GB"
            if (v >= 1048576) return (v / 1048576).toFixed(1) + " MB"
            if (v >= 1024) return (v / 1024).toFixed(0) + " KB"
            return v + " B"
        }
        modal: true
        anchors.centerIn: parent
        width: 560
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

                Layout.fillWidth: true
                spacing: 10
                Layout.bottomMargin: 2
                Rectangle {
                    implicitWidth: 36
                    implicitHeight: 36
                    Layout.preferredWidth: 36
                    Layout.preferredHeight: 36
                    radius: 10
                    color: root.theme.accentSoft
                    Icon { anchors.centerIn: parent; name: "package"; size: 17; color: root.theme.accentText }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text { text: "导出整合包"; color: root.theme.text; font.pixelSize: 16; font.weight: Font.Bold }
                    Text {
                        text: root.instanceLabel(exportDialog.instanceId) + (exportDialog.formatIndex === 0
                              ? " · Modrinth 标准 .mrpack，PCL2 / HMCL / Modrinth 通用"
                              : " · 经典 MCBBS zip 格式，兼容旧启动器")
                        color: root.theme.mutedText
                        font.pixelSize: 12
                        elide: Text.ElideMiddle
                        Layout.fillWidth: true
                    }
                }
                Item { Layout.fillWidth: true }
                AppButton {
                    palette: root.theme
                    compact: true
                    variant: "ghost"
                    iconName: "close"
                    onClicked: exportDialog.close()
                }
                }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Text { text: "整合包名称"; color: root.theme.secondaryText; font.pixelSize: 13; Layout.preferredWidth: 84 }
                Field {
                    id: exportNameField
                    palette: root.theme
                    Layout.fillWidth: true
                    placeholderText: "整合包名称"
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Text { text: "整合包版本"; color: root.theme.secondaryText; font.pixelSize: 13; Layout.preferredWidth: 84 }
                Field {
                    id: exportVersionField
                    palette: root.theme
                    Layout.fillWidth: true
                    placeholderText: "1.0.0"
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Text { text: "导出格式"; color: root.theme.secondaryText; font.pixelSize: 13; Layout.preferredWidth: 84 }
                ComboBox {
                    model: ["Modrinth .mrpack（推荐，在线链接+离线回退）", "经典 zip（全部打进 overrides）"]
                    currentIndex: exportDialog.formatIndex
                    onActivated: exportDialog.formatIndex = currentIndex
                    Layout.fillWidth: true
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.maximumWidth: 100000
                spacing: 4
                Text { text: "引用内容列表"; color: root.theme.text; font.pixelSize: 14; font.weight: Font.DemiBold }
                Repeater {
                    model: exportDialog.packItems
                    delegate: RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.maximumWidth: 100000
                        spacing: 8
                        CheckBox {
                            id: exportCheck
                            checked: exportDialog.checks[modelData.key] === true
                            onToggled: {
                                const c = Object.assign({}, exportDialog.checks)
                                c[modelData.key] = checked
                                exportDialog.checks = c
                            }
                        }
                        Text {
                            text: modelData.label + (modelData.available
                                ? "（" + modelData.count + " 个文件 · " + exportDialog.fmtSize(modelData.size) + "）"
                                : "（无内容，导出时将自动跳过）")
                            color: modelData.available ? root.theme.text : root.theme.mutedText
                            font.pixelSize: 13
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                            Layout.maximumWidth: 100000
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Text { text: "导出位置"; color: root.theme.secondaryText; font.pixelSize: 13; Layout.preferredWidth: 84 }
                Text {
                    text: exportDialog.outputDir
                    color: root.theme.mutedText
                    font.pixelSize: 12
                    elide: Text.ElideMiddle
                    Layout.fillWidth: true
                    Layout.maximumWidth: 100000
                }
                AppButton {
                    palette: root.theme
                    compact: true
                    text: "选择…"
                    onClicked: exportFolderDialog.open()
                }
            }

            Callout {
                Layout.fillWidth: true
                palette: root.theme
                text: exportDialog.formatIndex === 0
                      ? "Modrinth 格式优先通过 Modrinth 哈希反查在线下载链接；反查不到或离线的 Mod 会自动放入 overrides/mods 保证完整可玩。"
                      : "导出内容按勾选打包进 overrides；体积较大时可先取消勾选地图，导出速度更快。"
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
                    onClicked: exportDialog.close()
                }
                AppButton {
                    palette: root.theme
                    variant: "primary"
                    iconName: "download"
                    text: backend.exportRunning ? "导出中…" : "开始导出"
                    enabled: !backend.exportRunning && exportNameField.text.trim().length > 0
                    onClicked: root.startExport()
                }
            }
        }
    }

    FolderDialog {
        id: exportFolderDialog
        title: "选择导出位置"
        onAccepted: {
            let path = selectedFolder.toString()
            if (path.startsWith("file://")) path = decodeURIComponent(path.slice(7))
            exportDialog.outputDir = path
        }
    }

    // 备份与恢复（存档 / 配置 / Mod）
    Dialog {
        id: backupDialog
        property string instanceId: ""
        property var list: []
        function refresh() {
            backupDialog.list = backend.instanceBackups(backupDialog.instanceId)
        }
        modal: true
        anchors.centerIn: parent
        width: 600
        padding: 20
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            radius: 10
            color: root.theme.surface
            border.width: 1
            border.color: root.theme.border
        }

        contentItem: ColumnLayout {
            spacing: 12

            RowLayout {

                Layout.fillWidth: true
                spacing: 10
                Rectangle {
                    implicitWidth: 36
                    implicitHeight: 36
                    radius: 10
                    color: root.theme.accentSoft
                    Icon { anchors.centerIn: parent; name: "hardDrive"; size: 17; color: root.theme.accentText }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text { text: "备份与恢复"; color: root.theme.text; font.pixelSize: 16; font.weight: Font.Bold }
                    Text {
                        text: root.instanceLabel(backupDialog.instanceId) + " · 备份存档、配置与 Mod；备份 zip 可拷到其他电脑，在 itsl3 中恢复即可迁移"
                        color: root.theme.mutedText
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }
                }
                Item { Layout.fillWidth: true }
                AppButton {
                    palette: root.theme
                    compact: true
                    variant: "ghost"
                    iconName: "close"
                    onClicked: backupDialog.close()
                }
                }

            RowLayout {
                spacing: 8
                AppButton {
                    palette: root.theme
                    variant: "primary"
                    iconName: "hardDrive"
                    text: backend.backupRunning ? "备份中…" : "创建备份"
                    enabled: !backend.backupRunning
                    onClicked: {
                        if (backend.createInstanceBackup(backupDialog.instanceId)) backupDialog.close()
                    }
                }
                Text { text: "包含 saves / config / mods / options.txt / servers.dat"; color: root.theme.mutedText; font.pixelSize: 12; Layout.fillWidth: true }
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 1
                color: root.theme.border
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6
                visible: backupDialog.list.length > 0
                Text { text: "历史备份"; color: root.theme.text; font.pixelSize: 14; font.weight: Font.DemiBold }
                Repeater {
                    model: backupDialog.list
                    delegate: RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 8
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Text {
                                text: modelData.name
                                color: root.theme.text
                                font.pixelSize: 13
                                elide: Text.ElideMiddle
                                Layout.fillWidth: true
                            }
                            Text {
                                text: modelData.created + " · " + (modelData.size / 1048576).toFixed(1) + " MB"
                                color: root.theme.mutedText
                                font.pixelSize: 12
                            }
                        }
                        AppButton {
                            palette: root.theme
                            compact: true
                            text: "恢复"
                            enabled: !backend.backupRunning
                            onClicked: {
                                if (backend.restoreInstanceBackup(backupDialog.instanceId, modelData.path)) backupDialog.close()
                            }
                        }
                        AppButton {
                            palette: root.theme
                            compact: true
                            variant: "ghost"
                            text: "删除"
                            enabled: !backend.backupRunning
                            onClicked: {
                                if (backend.deleteInstanceBackup(backupDialog.instanceId, modelData.name)) backupDialog.refresh()
                            }
                        }
                    }
                }
            }

            Text {
                visible: backupDialog.list.length === 0
                text: "还没有备份。创建备份后，这里会显示历史记录；恢复时会自动先生成一份恢复前备份，防止误覆盖。"
                color: root.theme.mutedText
                font.pixelSize: 13
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
        }
        footer: Item {
            implicitHeight: 42
            RowLayout {
                anchors.right: parent.right
                anchors.rightMargin: 20
                spacing: 8
                AppButton { palette: root.theme; text: "关闭"; onClicked: backupDialog.close() }
            }
        }
    }

    // 导入已有游戏实例（官方启动器 / PCL / HMCL 等的 .minecraft 目录）
    Dialog {
        id: importDialog
        property string gameRoot: ""
        property var games: []
        property string selectedDir: ""
        property string selectedRoot: ""
        property bool linkMode: true
        function refresh() {
            importDialog.gameRoot = ""
            importDialog.games = []
            importDialog.selectedDir = ""
            importDialog.selectedRoot = ""
        }
        function scan() {
            importDialog.games = backend.scanExternalGames(importDialog.gameRoot)
            importDialog.selectedDir = importDialog.games.length > 0 ? importDialog.games[0].dir : ""
            importDialog.selectedRoot = importDialog.games.length > 0 ? importDialog.games[0].root : importDialog.gameRoot
        }
        modal: true
        anchors.centerIn: parent
        width: 640
        padding: 20
        closePolicy: Popup.CloseOnEscape

        background: Rectangle {
            radius: 10
            color: root.theme.surface
            border.width: 1
            border.color: root.theme.border
        }

        contentItem: ColumnLayout {
            spacing: 12

            RowLayout {

                Layout.fillWidth: true
                spacing: 10
                Rectangle {
                    implicitWidth: 36
                    implicitHeight: 36
                    radius: 10
                    color: root.theme.accentSoft
                    Icon { anchors.centerIn: parent; name: "download"; size: 17; color: root.theme.accentText }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text { text: "导入已有游戏"; color: root.theme.text; font.pixelSize: 16; font.weight: Font.Bold }
                    Text {
                        text: "选择官方启动器或 PCL / HMCL 等启动器的 .minecraft 游戏目录，itsl3 会列出其中的版本并连同存档、Mod、配置一起导入"
                        color: root.theme.mutedText
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }
                }
                Item { Layout.fillWidth: true }
                AppButton {
                    palette: root.theme
                    compact: true
                    variant: "ghost"
                    iconName: "close"
                    onClicked: importDialog.close()
                }
                }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Text {
                    text: importDialog.gameRoot === "" ? "未选择游戏目录" : importDialog.gameRoot
                    color: importDialog.gameRoot === "" ? root.theme.mutedText : root.theme.text
                    font.pixelSize: 12
                    elide: Text.ElideMiddle
                    Layout.fillWidth: true
                }
                AppButton {
                    palette: root.theme
                    compact: true
                    text: "选择游戏目录…"
                    onClicked: importFolderDialog.open()
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                visible: importDialog.games.length > 0
                Text { text: "发现 " + importDialog.games.length + " 个版本"; color: root.theme.text; font.pixelSize: 14; font.weight: Font.DemiBold }
                Repeater {
                    model: importDialog.games
                    delegate: Rectangle {
                        required property var modelData
                        readonly property bool selected: importDialog.selectedDir === modelData.dir
                        Layout.fillWidth: true
                        implicitHeight: importRow.implicitHeight + 12
                        radius: 8
                        color: selected ? root.theme.accentSoft : root.theme.card
                        border.width: 1
                        border.color: selected ? root.theme.accentText : root.theme.border
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                importDialog.selectedDir = modelData.dir
                                importDialog.selectedRoot = modelData.root
                            }
                        }
                        RowLayout {
                            id: importRow
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.margins: 8
                            spacing: 8
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1
                                Text {
                                    text: modelData.id + "（" + modelData.loader + " · " + modelData.gameVersion + "）"
                                    color: root.theme.text
                                    font.pixelSize: 13
                                    font.weight: modelData.dir === importDialog.selectedDir ? Font.DemiBold : Font.Normal
                                    elide: Text.ElideMiddle
                                    Layout.fillWidth: true
                                }
                                Text {
                                    text: [modelData.saves ? "存档：" + modelData.saves : "",
                                           modelData.mods ? "Mod：" + modelData.mods : ""].filter(Boolean).join(" · ") || "无存档 / Mod"
                                    color: root.theme.mutedText
                                    font.pixelSize: 12
                                    elide: Text.ElideMiddle
                                    Layout.fillWidth: true
                                }
                            }
                        }
                    }
                }
            }

            Text {
                visible: importDialog.gameRoot !== "" && importDialog.games.length === 0
                text: "没有在该目录及其一级子目录（含 .minecraft）中找到 versions/ 游戏目录。请检查所选文件夹：PCL2 / HMCL 整合包的游戏目录通常叫 .minecraft，里面应包含 versions 子目录。"
                color: root.theme.mutedText
                font.pixelSize: 13
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }

            // 导入方式（发现版本后显示）
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                visible: importDialog.games.length > 0
                Text { text: "导入方式"; color: root.theme.text; font.pixelSize: 13; font.weight: Font.DemiBold }
                RadioButton {
                    checked: importDialog.linkMode
                    onToggled: importDialog.linkMode = checked
                    text: "直接使用原目录（推荐，不复制文件）"
                    contentItem: Text {
                        text: parent.text
                        color: root.theme.text
                        font.pixelSize: 12
                        leftPadding: parent.indicator.width + parent.spacing
                        wrapMode: Text.Wrap
                        verticalAlignment: Text.AlignVCenter
                    }
                }
                Text {
                    text: "游戏照常在你现在的文件夹里运行，存档、Mod 都不挪动，PCL2 等其他启动器可以继续共用这个目录"
                    color: root.theme.mutedText
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                    leftPadding: 26
                }
                RadioButton {
                    checked: !importDialog.linkMode
                    onToggled: importDialog.linkMode = !checked
                    text: "复制到 itsl3（独立一份，互不影响）"
                    contentItem: Text {
                        text: parent.text
                        color: root.theme.text
                        font.pixelSize: 12
                        leftPadding: parent.indicator.width + parent.spacing
                        wrapMode: Text.Wrap
                        verticalAlignment: Text.AlignVCenter
                    }
                }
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
                    onClicked: importDialog.close()
                }
                AppButton {
                    palette: root.theme
                    variant: "primary"
                    text: "导入所选版本"
                    enabled: importDialog.selectedDir !== ""
                    onClicked: {
                        if (backend.importExternalGame(importDialog.selectedDir, importDialog.selectedRoot, importDialog.linkMode)) importDialog.close()
                    }
                }
            }
        }
    }

    // 拖拽本地整合包（.mrpack / .zip）或 Mod（.jar）到实例页即可导入
    DropArea {
        id: pageDropArea
        anchors.fill: parent
        onEntered: function(drag) { if (!modsDialog.opened) root.dropOverlayVisible = drag.hasUrls }
        onExited: root.dropOverlayVisible = false
        onDropped: function(drop) {
            root.dropOverlayVisible = false
            if (modsDialog.opened) return
            if (!drop.urls) return
            for (let i = 0; i < drop.urls.length; ++i) {
                const u = drop.urls[i].toString().toLowerCase()
                if (u.endsWith(".mrpack") || u.endsWith(".zip")) {
                    backend.importModpackFile(drop.urls[i].toString())
                    return
                }
            }
            const jars = []
            for (let j = 0; j < drop.urls.length; ++j) {
                if (drop.urls[j].toString().toLowerCase().endsWith(".jar")) jars.push(drop.urls[j].toString())
            }
            if (jars.length > 0) {
                if (!root.selectedVersion) { backend.notify("请先选择一个实例再拖入 Mod，或将 .jar 拖到 Mod 管理窗口内", true); return }
                backend.installLocalModFiles(root.selectedVersion, jars)
            }
        }
    }
    property bool dropOverlayVisible: false
    Rectangle {
        anchors.fill: parent
        visible: root.dropOverlayVisible
        z: 90
        radius: 12
        color: Qt.alpha(root.theme.accent, 0.12)
        border.width: 2
        border.color: root.theme.accent
        Text {
            anchors.centerIn: parent
            text: "松开以导入整合包（.mrpack / .zip）或 Mod（.jar 导入当前选中实例）"
            color: root.theme.accentText
            font.pixelSize: 16
            font.weight: Font.Bold
        }
    }

    // 启动命令预览弹窗
    Dialog {
        id: cmdPreviewDialog
        property string instanceId: ""
        property string cmdText: ""
        property string javaInfo: ""
        modal: true
        anchors.centerIn: parent
        width: 780
        padding: 20
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        background: Rectangle {
            radius: 10
            color: root.theme.surface
            border.width: 1
            border.color: root.theme.border
        }
        contentItem: ColumnLayout {
            spacing: 10
            RowLayout {
                Layout.fillWidth: true
                spacing: 10
            Text { Layout.fillWidth: true; text: "启动命令预览（" + cmdPreviewDialog.instanceId + "）"; color: root.theme.text; font.pixelSize: 15; font.weight: Font.Bold }
                AppButton {
                    palette: root.theme
                    compact: true
                    variant: "ghost"
                    iconName: "close"
                    onClicked: cmdPreviewDialog.close()
                }
            }
            Text { text: cmdPreviewDialog.javaInfo; color: root.theme.mutedText; font.pixelSize: 11; elide: Text.ElideMiddle; Layout.fillWidth: true }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 250
                radius: 8
                color: root.theme.field
                ScrollView {
                    anchors.fill: parent
                    anchors.margins: 6
                    TextArea {
                        readOnly: true
                        text: cmdPreviewDialog.cmdText
                        wrapMode: TextArea.Wrap
                        color: root.theme.text
                        font.family: root.theme.monoFamily
                        font.pixelSize: 11
                    }
                }
            }
        }
        footer: Item {
            implicitHeight: 38
            RowLayout {
                anchors.right: parent.right
                spacing: 8
                AppButton {
                    palette: root.theme; compact: true; iconName: "copy"; text: "复制命令"
                    onClicked: { backend.copyText(cmdPreviewDialog.cmdText); backend.notify("启动命令已复制到剪贴板", false) }
                }
                AppButton { palette: root.theme; compact: true; variant: "primary"; text: "关闭"; onClicked: cmdPreviewDialog.close() }
            }
        }
    }

    FolderDialog {
        id: importFolderDialog
        title: "选择 .minecraft 游戏目录（其所在文件夹也可以，itsl3 会自动查找其中的游戏目录）"
        onAccepted: {
            // 直接把原始选择交给 C++，由后端完成 URL 解码与 Windows 路径归一化
            importDialog.gameRoot = selectedFolder.toString()
            importDialog.scan()
        }
    }
}
