import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

Item {
    id: root
    property var theme
    property bool embedded: false
    property string kind: "mod"
    property string preferInstance: ""
    property bool active: false
    property string selectedInstance: ""
    property var instanceOptions: []
    property string selectedSource: "modrinth"
    readonly property var sourceOptions: [
        {label: "Modrinth", value: "modrinth"},
        {label: "CurseForge", value: "curseforge"}
    ]
    property string detailProjectId: ""
    property var detailEntry: ({})

    function openContentDetail(item) {
        root.detailEntry = {
            id: item.id || "",
            title: item.title || "",
            slug: item.slug || "",
            description: item.description || "",
            icon: item.icon || "",
            author: item.author || "",
            downloads: item.downloads || 0,
            source: item.source || "modrinth"
        }
        root.detailProjectId = item.id || ""
        backend.openContentDetail(root.kind, item.id || "", item.source || "modrinth")
    }

    function closeContentDetail() {
        root.detailProjectId = ""
        backend.closeContentDetail()
    }

    ContentDetailView {
        anchors.fill: parent
        visible: root.detailProjectId.length > 0
        z: 10
        theme: root.theme
        embedded: root.embedded
        kind: root.kind
        projectId: root.detailProjectId
        entry: root.detailEntry
        selectedInstance: root.selectedInstance
        onBackRequested: root.closeContentDetail()
    }

    readonly property var results: backend.contentResults[root.kind] || []
    readonly property bool needsInstance: root.kind !== "modpack"
    readonly property string emptyTitle: backend.contentBusy ? "正在加载热门内容…"
                                      : root.kind === "mod" ? "没有找到匹配的 Mod"
                                      : root.kind === "shader" ? "没有找到匹配的光影"
                                      : "没有找到匹配的整合包"
    readonly property string emptyHint: root.kind === "mod"
        ? "支持 Modrinth 中英文搜索（如“机械动力”）与 CurseForge 关键词搜索；粘贴 CurseForge 链接、数字 ID 或输入 cf:slug 可直接解析项目。选好目标实例后点“安装”会自动匹配版本并安装前置依赖。"
        : root.kind === "shader"
        ? "可切换 Modrinth / CurseForge 搜索光影，或粘贴 CurseForge 链接直接解析；安装后会放到目标实例的 shaderpacks 目录（需 Iris 或 OptiFine）。"
        : "可切换 Modrinth / CurseForge 搜索整合包；安装会自动下载整合包、安装对应游戏版本与加载器并创建实例。"

    function searchPlaceholder() {
        if (root.kind === "mod") return "搜索 Mod 关键词（支持中文），或粘贴 CurseForge 链接 / 数字 ID / cf:slug"
        if (root.kind === "shader") return "搜索光影，例如 Complementary、BSL，或粘贴 CurseForge 链接"
        return "搜索整合包，例如 Fabulously Optimized，或粘贴 CurseForge 链接"
    }

    function reloadInstances() {
        const list = backend.repository.installed
        const out = []
        for (let i = 0; i < list.length; ++i) {
            const item = list[i]
            const label = (item.name && item.name.length > 0 ? item.name : item.id)
                    + (item.name && item.name !== item.id ? " · " + item.id : "")
            out.push({label: label, value: item.id})
        }
        instanceOptions = out
        syncSelectedInstance()
    }

    function syncSelectedInstance() {
        const list = backend.repository.installed
        if (list.length === 0) {
            selectedInstance = ""
            instanceBox.currentIndex = -1
            return
        }
        let chosen = selectedInstance
        let found = false
        for (let i = 0; i < list.length; ++i) {
            if (list[i].id === chosen) { found = true; break }
        }
        if (!found && preferInstance.length > 0) {
            for (let i = 0; i < list.length; ++i) {
                if (list[i].id === preferInstance) { chosen = preferInstance; found = true; break }
            }
        }
        if (!found) chosen = list[0].id
        selectedInstance = chosen
        for (let i = 0; i < instanceOptions.length; ++i) {
            if (instanceOptions[i].value === chosen) {
                instanceBox.currentIndex = i
                return
            }
        }
    }

    function searchNow() {
        backend.searchContentFrom(root.kind, queryField.text, root.selectedSource)
    }

    function refreshIfNeeded() {
        if (root.results.length === 0 && !backend.contentBusy) searchNow()
    }

    function ensureLoaded() {
        refreshIfNeeded()
    }

    Component.onCompleted: reloadInstances()
    onPreferInstanceChanged: syncSelectedInstance()
    onActiveChanged: if (active) refreshIfNeeded()

    Connections {
        target: backend.repository
        function onInstalledChanged() { root.reloadInstances() }
    }

    function downloadText(count) {
        if (count >= 100000000) return (count / 100000000).toFixed(1) + " 亿"
        if (count >= 10000) return (count / 10000).toFixed(1) + " 万"
        return String(count)
    }

    ColumnLayout {
        Layout.maximumWidth: 100000
        anchors.fill: parent
        anchors.leftMargin: embedded ? 0 : 28
        anchors.rightMargin: embedded ? 0 : 28
        anchors.topMargin: embedded ? 0 : 2
        anchors.bottomMargin: embedded ? 0 : 24
        spacing: 14
        visible: root.detailProjectId.length === 0

        RowLayout {
            Layout.maximumWidth: 100000
            Layout.fillWidth: true
            spacing: 12

            AppComboBox {
                id: sourceBox
                palette: root.theme
                Layout.preferredWidth: 138
                model: root.sourceOptions
                textRole: "label"
                currentIndex: 0
                onActivated: root.selectedSource = root.sourceOptions[sourceBox.currentIndex].value
            }
            Field {
                id: queryField
                palette: root.theme
                icon: "search"
                Layout.fillWidth: true
                placeholderText: root.searchPlaceholder()
                onAccepted: root.searchNow()
            }
            AppButton {
                palette: root.theme
                variant: "primary"
                iconName: "search"
                text: "搜索"
                enabled: !backend.contentBusy
                onClicked: root.searchNow()
            }
        }


        RowLayout {
            Layout.maximumWidth: 100000
            Layout.fillWidth: true
            visible: root.needsInstance
            spacing: 12
            Text {
                text: "目标实例"
                color: root.theme.secondaryText
                font.pixelSize: 13
            }
            AppComboBox {
                id: instanceBox
                palette: root.theme
                Layout.preferredWidth: 300
                model: root.instanceOptions
                textRole: "label"
                enabled: root.instanceOptions.length > 0 && !backend.contentBusy
                onActivated: {
                    const option = root.instanceOptions[instanceBox.currentIndex]
                    if (option) root.selectedInstance = option.value
                }
            }
            Text {
                visible: root.selectedInstance.length > 0
                text: backend.instanceSummary(root.selectedInstance)
                color: root.theme.mutedText
                font.pixelSize: 12
            }
            Item { Layout.fillWidth: true }
        }

        Callout {
            Layout.fillWidth: true
            palette: root.theme
            visible: root.needsInstance && backend.repository.installed.length === 0
            text: root.kind === "shader"
                  ? "还没有已安装的实例，请先到“版本下载”安装游戏版本后再来安装光影。"
                  : "还没有已安装的实例，请先到“版本下载”安装原版并装好 Fabric / Quilt / Forge / NeoForge 加载器，再回来安装 Mod。"
        }

        AppCard {
            Layout.fillWidth: true
            Layout.fillHeight: true
            palette: root.theme
            padding: 12

            ColumnLayout {
                anchors.fill: parent
                spacing: 8

                Rectangle {
                    visible: backend.contentBusy || backend.contentStatus.length > 0
                    Layout.fillWidth: true
                    implicitHeight: statusRow.implicitHeight + 16
                    radius: 9
                    color: backend.contentBusy ? root.theme.accentSoft : root.theme.surfaceAlt

                    RowLayout {
                        id: statusRow
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 9
                        Icon {
                            name: backend.contentBusy ? "download" : "info"
                            size: 15
                            color: backend.contentBusy ? root.theme.accentText : root.theme.mutedText
                        }
                        Text {
                            Layout.fillWidth: true
                            text: backend.contentStatus
                            color: root.theme.text
                            font.pixelSize: 13
                            elide: Text.ElideRight
                        }
                        AppProgress {
                            visible: backend.contentBusy
                            palette: root.theme
                            Layout.preferredWidth: 120
                            running: true
                        }
                    }
                }

                ListView {
                    id: resultsList
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 6
                    model: root.results

                    delegate: Rectangle {
                        id: card
                        required property var modelData
                        width: ListView.view.width
                        height: 104
                        radius: 10
                        color: hover.hovered ? root.theme.surfaceAlt : "transparent"

                        Behavior on color { ColorAnimation { duration: root.theme.reduceMotion ? 0 : 120 } }
                        HoverHandler { id: hover }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 14
                            spacing: 15

                            Rectangle {
                                Layout.preferredWidth: 58
                                Layout.preferredHeight: 58
                                radius: 11
                                color: root.theme.surface
                                border.width: 1
                                border.color: root.theme.border
                                clip: true

                                Image {
                                    id: modIcon
                                    anchors.fill: parent
                                    anchors.margins: 6
                                    source: modelData.icon || ""
                                    sourceSize: Qt.size(46, 46)
                                    fillMode: Image.PreserveAspectFit
                                    asynchronous: true
                                    visible: status === Image.Ready
                                }
                                Icon {
                                    anchors.centerIn: parent
                                    visible: modIcon.status !== Image.Ready
                                    name: root.kind === "shader" ? "sparkle" : root.kind === "modpack" ? "package" : "mod"
                                    size: 24
                                    color: root.theme.mutedText
                                }
                            }

                            ColumnLayout {
                                Layout.maximumWidth: 100000
                                Layout.fillWidth: true
                                spacing: 4

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8
                                    Text {
                                        text: modelData.title
                                        color: root.theme.text
                                        font.pixelSize: 15
                                        font.weight: Font.DemiBold
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    Text {
                                        visible: (modelData.author || "").length > 0
                                        text: modelData.author || ""
                                        color: root.theme.mutedText
                                        font.pixelSize: 12
                                        elide: Text.ElideRight
                                    }
                                }
                                Text {
                                    text: modelData.description || "暂无简介"
                                    color: root.theme.secondaryText
                                    font.pixelSize: 13
                                    lineHeight: 1.3
                                    wrapMode: Text.Wrap
                                    maximumLineCount: 2
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                                RowLayout {
                                    spacing: 7
                                    Icon { name: "download"; size: 13; color: root.theme.mutedText }
                                    Text {
                                        text: "下载量 " + root.downloadText(modelData.downloads || 0)
                                        color: root.theme.mutedText
                                        font.pixelSize: 12
                                    }
                                    Badge {
                                        palette: root.theme
                                        text: modelData.source === "curseforge" ? "CurseForge" : root.kind === "shader" ? "光影" : root.kind === "modpack" ? "整合包" : "Mod"
                                        tone: modelData.source === "curseforge" ? "amber" : root.kind === "shader" ? "violet" : root.kind === "modpack" ? "amber" : "green"
                                    }
                                }
                            }

                            AppButton {
                                id: quickInstallButton
                                palette: root.theme
                                variant: "primary"
                                compact: true
                                iconName: "download"
                                text: root.kind === "modpack" ? "安装整合包" : "安装"
                                enabled: root.kind === "modpack" ? !backend.repository.busy && !backend.contentBusy
                                                                 : root.selectedInstance.length > 0
                                onClicked: {
                                    const source = modelData.source || "modrinth"
                                    if (root.kind === "modpack") {
                                        backend.installModpack(modelData.id, modelData.title, modelData.slug || "", source)
                                    } else if (root.kind === "shader") {
                                        backend.installShader(modelData.id, modelData.title, root.selectedInstance, source)
                                    } else {
                                        backend.installMod(modelData.id, modelData.title, root.selectedInstance, source)
                                    }
                                }
                            }
                        }
                        MouseArea {
                            anchors.fill: parent
                            anchors.rightMargin: quickInstallButton.width + 28
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.openContentDetail(modelData)
                        }
                    }
                }

                Column {
                    Layout.alignment: Qt.AlignHCenter
                    visible: resultsList.count === 0
                    spacing: 10

                    Rectangle {
                        width: 64
                        height: 64
                        radius: 12
                        color: root.theme.surfaceAlt
                        anchors.horizontalCenter: parent.horizontalCenter
                        Icon {
                            anchors.centerIn: parent
                            name: root.kind === "shader" ? "sparkle" : root.kind === "modpack" ? "package" : "mod"
                            size: 28
                            color: root.theme.mutedText
                        }
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: root.emptyTitle
                        color: root.theme.text
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                    }
                    Text {
                        width: 460
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        lineHeight: 1.35
                        text: root.emptyHint
                        color: root.theme.secondaryText
                        font.pixelSize: 13
                    }
                }
            }
        }
    }
}
