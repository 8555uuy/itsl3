import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

Item {
    id: root
    property var theme
    property var repository
    property string selectedVersion: ""
    property int tab: 0
    property string filterText: ""
    property string filterType: "全部"
    property string loaderGame: ""
    property string loaderKind: "fabric"
    property string detailId: ""
    property string detailType: "release"
    property string detailUrl: ""
    property string pendingLoaderGame: ""
    property string pendingLoaderKind: ""

    function openVersionDetail(item) {
        root.detailId = item.id || ""
        root.detailType = item.type || "release"
        root.detailUrl = item.url || ""
    }

    function closeVersionDetail() {
        root.detailId = ""
    }

    function isVersionInstalled(id) {
        const list = root.repository.installed
        for (let i = 0; i < list.length; ++i) {
            if (list[i].id === id) return true
        }
        return false
    }

    function confirmVersionDetail(loaderKind) {
        if (root.repository.busy) return
        const id = root.detailId
        const url = root.detailUrl
        const type = root.detailType
        root.closeVersionDetail()
        if (loaderKind.length === 0) {
            root.repository.installVersion(id, url, type)
            return
        }
        if (root.isVersionInstalled(id)) {
            root.repository.installLoader(id, loaderKind)
            return
        }
        // 未安装原版：先下载原版，完成后再自动安装所选加载器
        root.pendingLoaderGame = id
        root.pendingLoaderKind = loaderKind
        root.repository.installVersion(id, url, type)
    }

    Connections {
        target: root.repository
        function onInstallFinished(success, message) {
            if (root.pendingLoaderKind.length === 0) return
            const game = root.pendingLoaderGame
            const kind = root.pendingLoaderKind
            root.pendingLoaderGame = ""
            root.pendingLoaderKind = ""
            if (success) root.repository.installLoader(game, kind)
        }
    }

    VersionDetailView {
        id: versionDetail
        anchors.fill: parent
        visible: root.detailId.length > 0
        z: 10
        theme: root.theme
        repository: root.repository
        versionId: root.detailId
        versionType: root.detailType
        versionUrl: root.detailUrl
        onBackRequested: root.closeVersionDetail()
        onConfirmRequested: function(loaderKind) { root.confirmVersionDetail(loaderKind) }
    }

    function filteredVersions() {
        const result = []
        const keyword = root.filterText.toLowerCase()
        for (const item of root.repository.versions) {
            if (root.filterType !== "全部" && item.type !== root.filterType) continue
            if (keyword && item.id.toLowerCase().indexOf(keyword) < 0) continue
            result.push(item)
            if (result.length >= 300) break
        }
        return result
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
        visible: root.detailId.length === 0

        // 顶部标签：版本下载 / Mod 搜索
        RowLayout {
            Layout.maximumWidth: 100000
            Layout.fillWidth: true
            spacing: 12

            Rectangle {
                implicitHeight: 40
                implicitWidth: tabSegRow.implicitWidth + 8
                radius: 10
                color: root.theme.field

                RowLayout {
                    id: tabSegRow
                    anchors.centerIn: parent
                    spacing: 2
                    Repeater {
                        model: [
                            {label: "版本下载", value: 0, icon: "download"},
                            {label: "Mod", value: 1, icon: "mod"},
                            {label: "光影", value: 2, icon: "sparkle"},
                            {label: "整合包", value: 3, icon: "package"}
                        ]
                        Rectangle {
                            implicitHeight: 32
                            implicitWidth: tabInner.implicitWidth + 30
                            radius: 8
                            color: root.tab === modelData.value ? root.theme.surface : "transparent"
                            border.width: root.tab === modelData.value ? 1 : 0
                            border.color: root.theme.border

                            RowLayout {
                                id: tabInner
                                anchors.centerIn: parent
                                spacing: 7
                                Icon {
                                    name: modelData.icon
                                    size: 15
                                    color: root.tab === modelData.value ? root.theme.accentText : root.theme.secondaryText
                                }
                                Text {
                                    text: modelData.label
                                    color: root.tab === modelData.value ? root.theme.accentText : root.theme.secondaryText
                                    font.pixelSize: 14
                                    font.weight: root.tab === modelData.value ? Font.DemiBold : Font.Normal
                                }
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    root.tab = modelData.value
                                    if (modelData.value === 1) modPage.ensureLoaded()
                                    else if (modelData.value === 2) shaderPage.ensureLoaded()
                                    else if (modelData.value === 3) packPage.ensureLoaded()
                                }
                            }
                        }
                    }
                }
            }

            Item { Layout.fillWidth: true }

            AppButton {
                visible: root.tab === 0
                palette: root.theme
                compact: true
                variant: "ghost"
                iconName: "refresh"
                text: "刷新版本"
                enabled: !root.repository.busy
                onClicked: root.repository.refreshVersions()
            }
        }

        StackLayout {
            Layout.maximumWidth: 100000
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: root.tab

            // 版本下载
            ColumnLayout {
                Layout.maximumWidth: 100000
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 16

                // 搜索与筛选工具栏
                RowLayout {
                    Layout.maximumWidth: 100000
                    Layout.fillWidth: true
                    spacing: 12

                    Field {
                        id: searchField
                        palette: root.theme
                        icon: "search"
                        Layout.fillWidth: true
                        placeholderText: "搜索版本号，例如 1.20.1 或 24w"
                        onTextChanged: root.filterText = text
                    }

                    Rectangle {
                        implicitHeight: 40
                        implicitWidth: segRow.implicitWidth + 8
                        radius: 10
                        color: root.theme.field

                        RowLayout {
                            id: segRow
                            anchors.fill: parent
                            anchors.leftMargin: 4
                            anchors.rightMargin: 4
                            spacing: 2
                            Repeater {
                                model: [
                                    {label: "全部", value: "全部"},
                                    {label: "正式版", value: "release"},
                                    {label: "快照", value: "snapshot"},
                                    {label: "远古版", value: "old_alpha"}
                                ]
                                Rectangle {
                                    implicitHeight: 32
                                    implicitWidth: segLabel.implicitWidth + 26
                                    radius: 8
                                    color: root.filterType === modelData.value ? root.theme.surface : "transparent"
                                    border.width: root.filterType === modelData.value ? 1 : 0
                                    border.color: root.theme.border
                                    Text {
                                        id: segLabel
                                        anchors.centerIn: parent
                                        text: modelData.label
                                        color: root.filterType === modelData.value ? root.theme.accentText : root.theme.secondaryText
                                        font.pixelSize: 14
                                        font.weight: root.filterType === modelData.value ? Font.DemiBold : Font.Normal
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: root.filterType = modelData.value
                                    }
                                }
                            }
                        }
                    }
                }

                // 加载器安装
                AppCard {
                    Layout.fillWidth: true
                    palette: root.theme
                    padding: 16
                    RowLayout {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        spacing: 13

                        Rectangle {
                            implicitWidth: 40
                            implicitHeight: 40
                            Layout.preferredWidth: 40
                            Layout.preferredHeight: 40
                            radius: 10
                            color: root.theme.accentSoft
                            Icon { anchors.centerIn: parent; name: "layers"; size: 20; color: root.theme.accentText }
                        }
                        ColumnLayout {
                            spacing: 2
                            Text { text: "安装加载器"; color: root.theme.text; font.pixelSize: 15; font.weight: Font.Bold }
                            Text { text: "Fabric / Quilt / Forge / NeoForge · 需先安装对应原版版本"; color: root.theme.mutedText; font.pixelSize: 12 }
                        }
                        Item { Layout.fillWidth: true }
                        Field {
                            id: loaderGameField
                            palette: root.theme
                            Layout.preferredWidth: 190
                            placeholderText: "原版版本号，如 1.20.1"
                            text: root.loaderGame
                            onTextChanged: root.loaderGame = text
                        }
                        AppComboBox {
                            palette: root.theme
                            Layout.preferredWidth: 132
                            model: [{text: "Fabric", value: "fabric"}, {text: "Quilt", value: "quilt"}, {text: "Forge", value: "forge"}, {text: "NeoForge", value: "neoforge"}]
                            textRole: "text"
                            onActivated: root.loaderKind = model[index].value
                        }
                        AppButton {
                            palette: root.theme
                            variant: "primary"
                            iconName: "plus"
                            text: "安装"
                            enabled: !root.repository.busy && root.loaderGame.length > 0
                            onClicked: root.repository.installLoader(root.loaderGame.trim(), root.loaderKind)
                        }
                    }
                }

                // 下载进度
                AppCard {
                    visible: root.repository.busy
                    Layout.fillWidth: true
                    palette: root.theme
                    padding: 16

                    ColumnLayout {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        spacing: 10

                        Item {
                            Layout.fillWidth: true
                            implicitHeight: Math.max(38, busyInfo.implicitHeight)

                            RowLayout {
                                id: busyInfo
                                anchors.left: parent.left
                                anchors.right: busyActions.left
                                anchors.rightMargin: 12
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 12

                                Rectangle {
                                    Layout.preferredWidth: 34
                                    Layout.preferredHeight: 34
                                    radius: 9
                                    color: root.repository.paused
                                           ? Qt.alpha(root.theme.warning, 0.15)
                                           : root.theme.accentSoft
                                    Icon {
                                        anchors.centerIn: parent
                                        name: root.repository.paused ? "pause" : "download"
                                        size: 17
                                        color: root.repository.paused ? root.theme.warning : root.theme.accentText
                                    }
                                }
                                ColumnLayout {
                                    Layout.maximumWidth: 100000
                                    Layout.fillWidth: true
                                    spacing: 3
                                    Text {
                                        text: root.repository.status
                                        color: root.theme.text
                                        font.pixelSize: 14
                                        font.weight: Font.Medium
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    RowLayout {
                                        spacing: 12
                                        Text {
                                            text: "文件 " + root.repository.completedFiles + " / " + root.repository.totalFiles
                                            color: root.theme.secondaryText
                                            font.pixelSize: 12
                                        }
                                        Text {
                                            visible: root.repository.speed.length > 0
                                            text: "速度 " + root.repository.speed
                                            color: root.theme.secondaryText
                                            font.pixelSize: 12
                                        }
                                        Text {
                                            text: root.repository.progress + "%"
                                            color: root.theme.accentText
                                            font.pixelSize: 12
                                            font.weight: Font.DemiBold
                                        }
                                    }
                                }
                            }

                            RowLayout {
                                id: busyActions
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 8

                                AppButton {
                                    visible: root.repository.canPause
                                    palette: root.theme
                                    compact: true
                                    iconName: "pause"
                                    text: "暂停"
                                    onClicked: root.repository.pause()
                                }
                                AppButton {
                                    visible: root.repository.paused
                                    palette: root.theme
                                    compact: true
                                    variant: "primary"
                                    iconName: "play"
                                    text: "继续"
                                    onClicked: root.repository.resume()
                                }
                                AppButton {
                                    visible: root.repository.busy
                                    palette: root.theme
                                    compact: true
                                    variant: "danger"
                                    iconName: "close"
                                    text: "取消"
                                    onClicked: root.repository.cancel()
                                }
                            }
                        }

                        AppProgress {
                            palette: root.theme
                            Layout.fillWidth: true
                            value: root.repository.progress
                            running: root.repository.busy && !root.repository.paused
                        }

                        RowLayout {
                            Layout.maximumWidth: 100000
                            visible: root.repository.sourceRanking.length > 0
                            Layout.fillWidth: true
                            spacing: 7
                            Icon { name: "bolt"; size: 14; color: root.theme.mutedText }
                            Text {
                                text: "下载源测速：" + root.repository.sourceRanking
                                color: root.theme.secondaryText
                                font.pixelSize: 12
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                        }
                    }
                }

                // 下载队列：当前内容任务 + 排队中的安装
                AppCard {
                    visible: (backend.contentQueue || []).length > 0 || backend.contentBusy
                    Layout.fillWidth: true
                    palette: root.theme
                    padding: 14

                    ColumnLayout {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10
                            Rectangle {
                                implicitWidth: 32
                                implicitHeight: 32
                                Layout.preferredWidth: 32
                                Layout.preferredHeight: 32
                                radius: 8
                                color: root.theme.accentSoft
                                Icon { anchors.centerIn: parent; name: "download"; size: 16; color: root.theme.accentText }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Text { text: "下载队列"; color: root.theme.text; font.pixelSize: 14; font.weight: Font.Bold }
                                Text {
                                    text: backend.contentBusy ? backend.contentStatus : "当前没有进行中的内容任务"
                                    color: root.theme.mutedText
                                    font.pixelSize: 12
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                            }
                        }

                        Repeater {
                            model: backend.contentQueue || []
                            delegate: Rectangle {
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: 40
                                radius: 8
                                color: root.theme.surfaceAlt

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 12
                                    spacing: 10
                                    Icon {
                                        name: modelData.kind === "modpack" ? "cube" : "package"
                                        size: 15
                                        color: root.theme.secondaryText
                                    }
                                    Text {
                                        text: modelData.title + ((modelData.instanceId || "").length > 0 ? " → " + modelData.instanceId : "")
                                        color: root.theme.text
                                        font.pixelSize: 13
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    Text {
                                        text: "排队中"
                                        color: root.theme.mutedText
                                        font.pixelSize: 12
                                    }
                                    AppButton {
                                        palette: root.theme
                                        compact: true
                                        variant: "ghost"
                                        iconName: "close"
                                        text: ""
                                        onClicked: backend.cancelQueuedContent(index)
                                    }
                                }
                            }
                        }
                    }
                }

                // 版本列表
                AppCard {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    palette: root.theme
                    padding: 12

                    ListView {
                        id: list
                        anchors.fill: parent
                        clip: true
                        spacing: 4
                        model: root.filteredVersions()

                        delegate: Rectangle {
                            required property var modelData
                            width: ListView.view.width
                            height: 64
                            radius: 10
                            color: hover.hovered ? root.theme.surfaceAlt : "transparent"
                            HoverHandler { id: hover }
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 10
                                spacing: 13

                                Rectangle {
                                    implicitWidth: 40
                                    implicitHeight: 40
                                    Layout.preferredWidth: 40
                                    Layout.preferredHeight: 40
                                    radius: 10
                                    color: root.theme.surface
                                    border.width: 1
                                    border.color: root.theme.border
                                    GameIcon { anchors.centerIn: parent; size: 28 }
                                }

                                ColumnLayout {
                                    Layout.maximumWidth: 100000
                                    Layout.fillWidth: true
                                    spacing: 3
                                    Text {
                                        text: modelData.id
                                        color: root.theme.text
                                        font.pixelSize: 14
                                        font.weight: Font.DemiBold
                                    }
                                    RowLayout {
                                        spacing: 8
                                        Badge {
                                            palette: root.theme
                                            text: root.typeLabel(modelData.type)
                                            tone: root.typeTone(modelData.type)
                                        }
                                        Text {
                                            text: (modelData.releaseTime || "").slice(0, 10)
                                            color: root.theme.mutedText
                                            font.pixelSize: 12
                                        }
                                    }
                                }

                                AppButton {
                                    id: installButton
                                    palette: root.theme
                                    compact: true
                                    iconName: "download"
                                    text: "安装"
                                    enabled: !root.repository.busy
                                    onClicked: root.repository.installVersion(modelData.id, modelData.url, modelData.type)
                                }
                            }
                            MouseArea {
                                anchors.fill: parent
                                anchors.rightMargin: installButton.width + 14
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.openVersionDetail(modelData)
                            }
                        }
                    }

                    Column {
                        anchors.centerIn: parent
                        visible: list.count === 0
                        spacing: 10

                        Rectangle {
                            width: 60
                            height: 60
                            radius: 12
                            color: root.theme.surfaceAlt
                            anchors.horizontalCenter: parent.horizontalCenter
                            Icon { anchors.centerIn: parent; name: "download"; size: 26; color: root.theme.mutedText }
                        }
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: root.repository.busy ? "正在准备下载队列…" : "没有符合条件的版本"
                            color: root.theme.text
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                        }
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: "调整搜索关键词或类型筛选，或点击“刷新版本”重新拉取清单。"
                            color: root.theme.secondaryText
                            font.pixelSize: 13
                        }
                    }
                }
            }

            // Mod / 光影 / 整合包（Modrinth 下载中心，PCL2 式分类）
            ContentPage {
                id: modPage
                Layout.fillWidth: true
                Layout.fillHeight: true
                theme: root.theme
                kind: "mod"
                active: root.tab === 1
                preferInstance: root.selectedVersion
                embedded: true
            }
            ContentPage {
                id: shaderPage
                Layout.fillWidth: true
                Layout.fillHeight: true
                theme: root.theme
                kind: "shader"
                active: root.tab === 2
                preferInstance: root.selectedVersion
                embedded: true
            }
            ContentPage {
                id: packPage
                Layout.fillWidth: true
                Layout.fillHeight: true
                theme: root.theme
                kind: "modpack"
                active: root.tab === 3
                preferInstance: root.selectedVersion
                embedded: true
            }
        }
    }
}
