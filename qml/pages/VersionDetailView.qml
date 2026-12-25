import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

Item {
    id: root
    property var theme
    property var repository
    property string versionId: ""
    property string versionType: "release"
    property string versionUrl: ""
    property string selectedLoader: ""
    property int sourceMode: 0

    readonly property var availability: root.repository ? root.repository.loaderAvailability : ({})
    readonly property bool probeBusy: root.repository ? root.repository.loaderProbeBusy : false
    readonly property var loaders: [
        {kind: "", name: "不安装（原版）", icon: "cube", hint: "纯净的 Minecraft，无任何模组加载器"},
        {kind: "forge", name: "Forge", icon: "wrench", hint: ""},
        {kind: "neoforge", name: "NeoForge", icon: "bolt", hint: ""},
        {kind: "fabric", name: "Fabric", icon: "layers", hint: ""},
        {kind: "quilt", name: "Quilt", icon: "layers", hint: ""},
        {kind: "optifine", name: "OptiFine", icon: "sparkle", hint: "暂不支持此版本"}
    ]
    readonly property var sourceOptions: [
        {value: 0, title: "自动选择（智能测速）", desc: "自动测速并优先使用更快的下载源，失败时自动切换备用源"},
        {value: 1, title: "直连 Mojang", desc: "只使用 Mojang 官方源，不使用镜像"},
        {value: 2, title: "仅使用镜像", desc: "只使用 BMCLAPI 镜像源"}
    ]

    signal backRequested()
    signal confirmRequested(string loaderKind)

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

    function loaderAvailable(kind) {
        if (kind === "" || kind === "optifine") return kind === ""
        const value = root.availability[kind]
        return value === undefined || value !== "none"
    }

    function loaderStatus(item) {
        if (item.kind === "") return item.hint
        if (item.kind === "optifine") return "暂不支持此版本（可在光影页安装 Iris / OptiFine）"
        const value = root.availability[item.kind]
        if (value === undefined || value === "") return "正在检测可用版本…"
        if (value === "none") return "暂不支持此版本"
        if (value === "error") return "版本检测失败，仍可尝试安装"
        return item.name + " " + value + " 可用"
    }

    function refreshProbe() {
        if (!root.repository || root.versionId.length === 0) return
        root.repository.probeLoaders(root.versionId)
    }

    function refreshSource() {
        root.sourceMode = Number(backend.setting("download/source", 0))
    }

    onVersionIdChanged: {
        if (versionId.length > 0) {
            selectedLoader = ""
            refreshSource()
            refreshProbe()
        }
    }

    Rectangle {
        anchors.fill: parent
        color: root.theme.background

        ColumnLayout {
            anchors.fill: parent
            anchors.leftMargin: 28
            anchors.rightMargin: 28
            anchors.topMargin: 6
            anchors.bottomMargin: 20
            spacing: 14

            // 顶部：返回 + 版本标题
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                AppButton {
                    palette: root.theme
                    variant: "ghost"
                    compact: true
                    iconName: "chevronLeft"
                    text: "返回"
                    onClicked: root.backRequested()
                }
                Item { Layout.fillWidth: true }
                Text {
                    text: "版本详情"
                    color: root.theme.mutedText
                    font.pixelSize: 12
                }
                AppButton {
                    palette: root.theme
                    variant: "ghost"
                    compact: true
                    iconName: "close"
                    onClicked: root.backRequested()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 14
                Rectangle {
                    Layout.preferredWidth: 52
                    Layout.preferredHeight: 52
                    radius: 13
                    color: root.theme.surface
                    border.width: 1
                    border.color: root.theme.border
                    GameIcon { anchors.centerIn: parent; size: 38 }
                }
                ColumnLayout {
                    spacing: 4
                    RowLayout {
                        spacing: 8
                        Text {
                            text: root.versionId
                            color: root.theme.text
                            font.pixelSize: 24
                            font.weight: Font.Bold
                        }
                        Badge {
                            palette: root.theme
                            text: root.typeLabel(root.versionType)
                            tone: root.typeTone(root.versionType)
                        }
                    }
                    Text {
                        text: root.versionUrl.length > 0 ? "Minecraft 版本详情 · 选择下载源与模组加载器" : "Minecraft 版本详情"
                        color: root.theme.secondaryText
                        font.pixelSize: 13
                    }
                }
                Item { Layout.fillWidth: true }
                ColumnLayout {
                    spacing: 2
                    visible: root.selectedLoader.length > 0 && root.selectedLoader !== "optifine"
                    Text {
                        text: "所选加载器"
                        color: root.theme.mutedText
                        font.pixelSize: 11
                        Layout.alignment: Qt.AlignRight
                    }
                    Text {
                        text: {
                            for (const item of root.loaders) {
                                if (item.kind === root.selectedLoader) {
                                    const value = root.availability[item.kind]
                                    return item.name + (value && value !== "none" && value !== "error" && value !== "" ? " " + value : "")
                                }
                            }
                            return ""
                        }
                        color: root.theme.accentText
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        Layout.alignment: Qt.AlignRight
                    }
                }
            }

            ScrollView {
                id: scroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: availableWidth

                ColumnLayout {
                    width: scroll.availableWidth
                    spacing: 14

                    // 下载源
                    AppCard {
                        Layout.fillWidth: true
                        palette: root.theme
                        padding: 16
                        ColumnLayout {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            spacing: 10
                            RowLayout {
                                spacing: 8
                                Icon { name: "wifi"; size: 16; color: root.theme.accentText }
                                Text { text: "下载源"; color: root.theme.text; font.pixelSize: 15; font.weight: Font.Bold }
                                Text {
                                    text: "当前：" + (root.sourceMode === 1 ? "直连 Mojang" : root.sourceMode === 2 ? "仅使用镜像" : "自动选择")
                                    color: root.theme.mutedText
                                    font.pixelSize: 12
                                }
                            }
                            Repeater {
                                model: root.sourceOptions
                                Rectangle {
                                    required property var modelData
                                    readonly property bool selected: root.sourceMode === modelData.value
                                    Layout.fillWidth: true
                                    implicitHeight: 58
                                    radius: 10
                                    color: selected ? root.theme.accentSoft
                                                    : (sourceHover.hovered ? root.theme.surfaceAlt : root.theme.surface)
                                    border.width: selected ? 1.5 : 1
                                    border.color: selected ? root.theme.accent : root.theme.border
                                    HoverHandler { id: sourceHover }
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 14
                                        anchors.rightMargin: 14
                                        spacing: 12
                                        Rectangle {
                                            Layout.preferredWidth: 18
                                            Layout.preferredHeight: 18
                                            radius: 9
                                            color: "transparent"
                                            border.width: selected ? 5.5 : 1.5
                                            border.color: selected ? root.theme.accent : root.theme.mutedText
                                        }
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 2
                                            Text {
                                                text: modelData.title
                                                color: root.theme.text
                                                font.pixelSize: 14
                                                font.weight: Font.DemiBold
                                            }
                                            Text {
                                                text: modelData.desc
                                                color: root.theme.secondaryText
                                                font.pixelSize: 12
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true
                                            }
                                        }
                                        Icon {
                                            visible: selected
                                            name: "check"
                                            size: 17
                                            color: root.theme.accentText
                                        }
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            backend.setSetting("download/source", modelData.value)
                                            root.sourceMode = modelData.value
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // 模组加载器
                    AppCard {
                        Layout.fillWidth: true
                        palette: root.theme
                        padding: 16
                        ColumnLayout {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            spacing: 10
                            RowLayout {
                                spacing: 8
                                Icon { name: "layers"; size: 16; color: root.theme.accentText }
                                Text { text: "模组加载器"; color: root.theme.text; font.pixelSize: 15; font.weight: Font.Bold }
                                Item { Layout.fillWidth: true }
                                Text {
                                    visible: root.probeBusy
                                    text: "正在检测各加载器可用版本…"
                                    color: root.theme.mutedText
                                    font.pixelSize: 12
                                }
                            }
                            Repeater {
                                model: root.loaders
                                Rectangle {
                                    required property var modelData
                                    readonly property bool available: root.loaderAvailable(modelData.kind)
                                    readonly property bool selected: root.selectedLoader === modelData.kind
                                    Layout.fillWidth: true
                                    implicitHeight: 66
                                    radius: 10
                                    opacity: available ? 1 : 0.55
                                    color: selected ? root.theme.accentSoft
                                                    : (loaderHover.hovered && available ? root.theme.surfaceAlt : root.theme.surface)
                                    border.width: selected ? 1.5 : 1
                                    border.color: selected ? root.theme.accent : root.theme.border
                                    HoverHandler { id: loaderHover }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 13
                                        anchors.rightMargin: 14
                                        spacing: 13
                                        Rectangle {
                                            Layout.preferredWidth: 40
                                            Layout.preferredHeight: 40
                                            radius: 10
                                            color: selected ? root.theme.surface : root.theme.surfaceAlt
                                            border.width: 1
                                            border.color: selected ? root.theme.accent : root.theme.border
                                            Icon {
                                                anchors.centerIn: parent
                                                name: modelData.icon
                                                size: 21
                                                color: modelData.kind === "" ? root.theme.secondaryText
                                                     : modelData.kind === "forge" ? "#d97706"
                                                     : modelData.kind === "neoforge" ? "#ea580c"
                                                     : modelData.kind === "fabric" ? "#a98467"
                                                     : modelData.kind === "quilt" ? "#8b5cf6"
                                                     : root.theme.mutedText
                                            }
                                        }
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 3
                                            Text {
                                                text: modelData.name
                                                color: root.theme.text
                                                font.pixelSize: 14
                                                font.weight: Font.DemiBold
                                            }
                                            Text {
                                                Layout.fillWidth: true
                                                text: root.loaderStatus(modelData)
                                                color: !available ? root.theme.mutedText
                                                     : (root.availability[modelData.kind] === undefined || root.availability[modelData.kind] === "")
                                                       ? root.theme.mutedText : root.theme.secondaryText
                                                font.pixelSize: 12
                                                elide: Text.ElideRight
                                            }
                                        }
                                        Icon {
                                            visible: selected
                                            name: "check"
                                            size: 18
                                            color: root.theme.accentText
                                        }
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        enabled: available
                                        cursorShape: available ? Qt.PointingHandCursor : Qt.ArrowCursor
                                        onClicked: root.selectedLoader = modelData.kind
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // 底部操作栏
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 60
                radius: 12
                color: root.theme.surface
                border.width: 1
                border.color: root.theme.border

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    spacing: 12

                    Text {
                        Layout.fillWidth: true
                        text: {
                            if (root.repository && root.repository.busy) return "当前有下载任务进行中，请先等待完成"
                            if (root.selectedLoader === "optifine") return "OptiFine 暂不支持此版本"
                            if (root.selectedLoader.length > 0) {
                                for (const item of root.loaders) {
                                    if (item.kind === root.selectedLoader) {
                                        const base = "将安装 " + root.versionId + " + " + item.name
                                        const installed = root.repository && root.repository.installed.some(function(v) { return v.id === root.versionId })
                                        return base + (installed ? "" : "（会先自动下载原版）")
                                    }
                                }
                            }
                            return "将安装原版 Minecraft " + root.versionId
                        }
                        color: root.theme.secondaryText
                        font.pixelSize: 13
                        elide: Text.ElideRight
                    }
                    AppButton {
                        palette: root.theme
                        compact: false
                        text: "取消"
                        onClicked: root.backRequested()
                    }
                    AppButton {
                        palette: root.theme
                        variant: "primary"
                        iconName: "download"
                        text: "确认下载"
                        enabled: !(root.repository && root.repository.busy)
                                 && (root.selectedLoader === "" || root.selectedLoader === "optifine"
                                     ? root.selectedLoader === ""
                                     : root.loaderAvailable(root.selectedLoader)
                                        && root.availability[root.selectedLoader] !== "")
                        onClicked: root.confirmRequested(root.selectedLoader)
                    }
                }
            }
        }
    }
}
