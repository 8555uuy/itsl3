import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

Item {
    id: root
    property var theme
    property bool embedded: true
    property string kind: "mod"
    property string projectId: ""
    property var entry: ({})
    property string selectedInstance: ""

    property string expandedKey: ""
    property string versionFilter: "全部"

    readonly property var detail: backend.contentDetail && backend.contentDetail.id ? backend.contentDetail : ({})
    readonly property var versions: backend.contentVersions || []
    readonly property bool loading: backend.contentDetailBusy
    readonly property string detailError: backend.contentDetail.error || ""
    readonly property string title: detail.title || entry.title || ""
    readonly property string slug: detail.slug || entry.slug || ""
    readonly property string description: detail.description || entry.description || ""
    readonly property string iconSource: detail.icon || entry.icon || ""
    readonly property string author: detail.author || entry.author || ""
    readonly property string sourceName: detail.source || entry.source || backend.contentSource || "modrinth"
    readonly property bool isCurseforge: sourceName === "curseforge"
    readonly property string instanceGame: selectedInstance.length > 0 ? backend.instanceGameVersion(selectedInstance) : ""
    readonly property string instanceModLoader: selectedInstance.length > 0 ? backend.instanceLoader(selectedInstance) : ""
    readonly property string kindLabel: kind === "shader" ? "光影" : kind === "modpack" ? "整合包" : "Mod"
    readonly property string kindTone: kind === "shader" ? "violet" : kind === "modpack" ? "amber" : "green"

    function compareGameVersions(a, b) {
        const pa = String(a).split(/[.\-+_ ]/)
        const pb = String(b).split(/[.\-+_ ]/)
        const len = Math.max(pa.length, pb.length)
        for (let i = 0; i < len; ++i) {
            const xa = pa[i] === undefined ? -1 : parseInt(pa[i], 10)
            const xb = pb[i] === undefined ? -1 : parseInt(pb[i], 10)
            const na = isNaN(xa) ? -1 : xa
            const nb = isNaN(xb) ? -1 : xb
            if (na !== nb) return nb - na
        }
        return String(b).localeCompare(String(a))
    }

    readonly property var filters: {
        void versions
        const seen = []
        for (const v of versions) {
            for (const g of (v.gameVersions || [])) {
                if (seen.indexOf(g) < 0) seen.push(g)
            }
        }
        seen.sort(compareGameVersions)
        const out = ["全部"]
        const preferred = root.instanceGame
        if (preferred.length > 0 && seen.indexOf(preferred) >= 0) out.push(preferred)
        for (const g of seen) {
            if (g !== preferred) out.push(g)
            if (out.length >= 40) break
        }
        return out
    }

    readonly property var groups: {
        void versions
        const filter = versionFilter
        const map = {}
        const order = []
        for (const v of versions) {
            const games = v.gameVersions || []
            if (filter !== "全部" && games.indexOf(filter) < 0) continue
            let key = ""
            if (root.instanceGame.length > 0 && games.indexOf(root.instanceGame) >= 0) key = root.instanceGame
            if (!key) key = games.length > 0 ? games[0] : "其他"
            if (!map[key]) { map[key] = []; order.push(key) }
            map[key].push(v)
        }
        order.sort(compareGameVersions)
        const out = []
        for (const key of order) out.push({key: key, items: map[key]})
        return out
    }

    signal backRequested()

    function formatCount(count) {
        const n = Number(count || 0)
        if (n >= 100000000) return (n / 100000000).toFixed(1) + " 亿"
        if (n >= 10000) return (n / 10000).toFixed(1) + " 万"
        return String(n)
    }

    function formatSize(bytes) {
        const n = Number(bytes || 0)
        if (n >= 1048576) return (n / 1048576).toFixed(2) + " MiB"
        if (n >= 1024) return (n / 1024).toFixed(1) + " KiB"
        return n + " B"
    }

    function formatDate(iso) {
        return (iso || "").slice(0, 10)
    }

    function versionTypeLabel(type) {
        if (type === "release") return "正式版"
        if (type === "beta") return "Beta"
        if (type === "alpha") return "Alpha"
        return type || ""
    }

    function versionTone(type) {
        if (type === "release") return "green"
        if (type === "beta") return "amber"
        return "neutral"
    }

    function compatible(version) {
        const games = version.gameVersions || []
        if (root.instanceGame.length > 0 && games.indexOf(root.instanceGame) < 0) return false
        if (root.kind !== "mod") return true
        const loaders = (version.loaders || []).map(function(l) { return String(l).toLowerCase() })
        const loader = root.instanceModLoader.toLowerCase()
        if (loader === "quilt") return loaders.indexOf("quilt") >= 0 || loaders.indexOf("fabric") >= 0
        if (loader === "neoforge") {
            if (loaders.indexOf("neoforge") >= 0) return true
            // NeoForge 1.20.1 兼容 Forge 47.x 模组
            return root.instanceGame === "1.20.1" && loaders.indexOf("forge") >= 0
        }
        return loaders.indexOf(loader) >= 0
    }

    function loadersText(version) {
        return (version.loaders || []).map(function(l) { return String(l).toUpperCase() }).join(" · ")
    }

    function filteredText(version) {
        return (version.gameVersions || []).slice(0, 3).join(", ")
    }

    function projectUrl() {
        const slugPart = encodeURIComponent(root.slug || root.projectId)
        if (root.isCurseforge) {
            const type = root.kind === "shader" ? "shaderpacks" : root.kind === "modpack" ? "modpacks" : "mc-mods"
            return "https://www.curseforge.com/minecraft/" + type + "/" + slugPart
        }
        const type = root.kind === "shader" ? "shader" : root.kind === "modpack" ? "modpack" : "mod"
        return "https://modrinth.com/" + type + "/" + slugPart
    }

    function projectUrlLabel() {
        return root.isCurseforge ? "在 CurseForge 查看" : "在 Modrinth 查看"
    }

    function openModrinth() {
        if (root.slug.length > 0 || root.projectId.length > 0) backend.openUrl(projectUrl())
    }

    onProjectIdChanged: {
        if (projectId.length > 0) {
            expandedKey = ""
            versionFilter = "全部"
        }
    }

    function isExpanded(key) {
        if (expandedKey === "__none__") return false
        if (expandedKey.length > 0) return expandedKey === key
        return key === instanceGame && instanceGame.length > 0 && !backend.contentDetailBusy
    }

    Rectangle {
        anchors.fill: parent
        color: root.theme.background

        ColumnLayout {
            anchors.fill: parent
            anchors.leftMargin: root.embedded ? 0 : 28
            anchors.rightMargin: root.embedded ? 0 : 28
            anchors.topMargin: 2
            anchors.bottomMargin: root.embedded ? 0 : 20
            spacing: 12

            // 顶栏：返回 + 名称 + 目标实例
            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                AppButton {
                    palette: root.theme
                    variant: "ghost"
                    compact: true
                    iconName: "chevronLeft"
                    text: "返回"
                    onClicked: root.backRequested()
                }
                Text {
                    text: root.title
                    color: root.theme.text
                    font.pixelSize: 18
                    font.weight: Font.Bold
                    elide: Text.ElideRight
                    Layout.maximumWidth: 420
                }
                Badge {
                    palette: root.theme
                    text: root.kindLabel
                    tone: root.kindTone
                    small: false
                }
                Item { Layout.fillWidth: true }
                Text {
                    visible: root.kind !== "modpack" && root.selectedInstance.length > 0
                    text: "目标实例：" + root.selectedInstance + (backend.instanceSummary(root.selectedInstance).length > 0
                                                                 ? "（" + backend.instanceSummary(root.selectedInstance) + "）" : "")
                    color: root.theme.mutedText
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    Layout.maximumWidth: 420
                }
                AppButton {
                    palette: root.theme
                    variant: "ghost"
                    compact: true
                    iconName: "close"
                    onClicked: root.backRequested()
                }
            }

            ScrollView {
                id: scroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: availableWidth

                Column {
                    width: scroll.availableWidth
                    spacing: 12

                    // 项目信息卡
                    AppCard {
                        width: parent.width
                        palette: root.theme
                        padding: 16
                        ColumnLayout {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            spacing: 12

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 15
                                Rectangle {
                                    Layout.preferredWidth: 64
                                    Layout.preferredHeight: 64
                                    radius: 12
                                    color: root.theme.surfaceAlt
                                    border.width: 1
                                    border.color: root.theme.border
                                    clip: true
                                    Image {
                                        id: projectIcon
                                        anchors.fill: parent
                                        anchors.margins: 7
                                        source: root.iconSource
                                        sourceSize: Qt.size(52, 52)
                                        fillMode: Image.PreserveAspectFit
                                        asynchronous: true
                                        visible: status === Image.Ready
                                    }
                                    Icon {
                                        anchors.centerIn: parent
                                        visible: projectIcon.status !== Image.Ready
                                        name: root.kind === "shader" ? "sparkle" : root.kind === "modpack" ? "package" : "mod"
                                        size: 27
                                        color: root.theme.mutedText
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 5

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8
                                        Text {
                                            text: root.title
                                            color: root.theme.text
                                            font.pixelSize: 19
                                            font.weight: Font.Bold
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                        Text {
                                            visible: root.author.length > 0
                                            text: "by " + root.author
                                            color: root.theme.mutedText
                                            font.pixelSize: 12
                                        }
                                    }

                                    RowLayout {
                                        visible: (root.detail.categories || []).length > 0
                                        spacing: 6
                                        Repeater {
                                            model: (root.detail.categories || []).slice(0, 5)
                                            Badge {
                                                palette: root.theme
                                                text: modelData
                                                tone: "neutral"
                                            }
                                        }
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: root.description || (root.loading ? "正在读取项目信息…" : "暂无简介")
                                        color: root.theme.secondaryText
                                        font.pixelSize: 13
                                        wrapMode: Text.Wrap
                                        maximumLineCount: 3
                                        elide: Text.ElideRight
                                        lineHeight: 1.35
                                    }
                                }
                            }

                            // 元信息
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 16
                                Icon { name: "download"; size: 13; color: root.theme.mutedText }
                                Text {
                                    text: "下载量 " + root.formatCount(root.detail.downloads !== undefined ? root.detail.downloads : (root.entry.downloads || 0))
                                    color: root.theme.mutedText
                                    font.pixelSize: 12
                                }
                                Icon { name: "clock"; size: 13; color: root.theme.mutedText }
                                Text {
                                    text: root.detail.updated ? "更新于 " + root.formatDate(root.detail.updated) : "更新时间未知"
                                    color: root.theme.mutedText
                                    font.pixelSize: 12
                                }
                                Icon { name: "layers"; size: 13; color: root.theme.mutedText }
                                Text {
                                    Layout.fillWidth: true
                                    text: root.detail.gameVersions && root.detail.gameVersions.length > 0
                                          ? "支持 " + root.detail.gameVersions.slice(0, 6).join(" / ")
                                            + (root.detail.gameVersions.length > 6 ? " 等 " + root.detail.gameVersions.length + " 个版本" : "")
                                          : (root.loading ? "读取支持版本…" : "支持版本未知")
                                    color: root.theme.mutedText
                                    font.pixelSize: 12
                                    elide: Text.ElideRight
                                }
                                Badge { palette: root.theme; text: root.isCurseforge ? "CurseForge" : "Modrinth"; tone: root.isCurseforge ? "amber" : "accent" }
                            }

                            // 操作按钮
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                AppButton {
                                    palette: root.theme
                                    compact: true
                                    iconName: "external"
                                    text: root.projectUrlLabel()
                                    onClicked: root.openModrinth()
                                }
                                AppButton {
                                    palette: root.theme
                                    compact: true
                                    iconName: "copy"
                                    text: "复制名称"
                                    onClicked: backend.copyText(root.title)
                                }
                                Item { Layout.fillWidth: true }
                                AppButton {
                                    visible: root.kind !== "modpack"
                                    palette: root.theme
                                    variant: "primary"
                                    iconName: "download"
                                    text: "安装适配当前实例的版本"
                                    enabled: root.selectedInstance.length > 0 && !backend.contentBusy && !backend.repository.busy
                                    onClicked: {
                                        if (root.kind === "shader") {
                                            backend.installShader(root.projectId, root.title, root.selectedInstance, root.sourceName)
                                        } else {
                                            backend.installMod(root.projectId, root.title, root.selectedInstance, root.sourceName)
                                        }
                                    }
                                }
                                AppButton {
                                    visible: root.kind === "modpack"
                                    palette: root.theme
                                    variant: "primary"
                                    iconName: "download"
                                    text: "安装整合包"
                                    enabled: !backend.contentBusy && !backend.repository.busy
                                    onClicked: backend.installModpack(root.projectId, root.title, root.slug, root.sourceName)
                                }
                            }
                        }
                    }

                    // 安装状态 / 错误
                    Rectangle {
                        width: parent.width
                        visible: root.detailError.length > 0 || backend.contentBusy || (backend.contentStatus.length > 0 && root.loading === false)
                        implicitHeight: statusRow.implicitHeight + 20
                        radius: 10
                        color: root.detailError.length > 0 ? Qt.alpha(root.theme.danger, 0.1)
                               : backend.contentBusy ? root.theme.accentSoft : root.theme.surfaceAlt
                        RowLayout {
                            id: statusRow
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            spacing: 9
                            Icon {
                                name: root.detailError.length > 0 ? "circleAlert" : backend.contentBusy ? "download" : "info"
                                size: 15
                                color: root.detailError.length > 0 ? root.theme.danger
                                       : backend.contentBusy ? root.theme.accentText : root.theme.mutedText
                            }
                            Text {
                                Layout.fillWidth: true
                                text: root.detailError.length > 0 ? "项目详情加载失败：" + root.detailError
                                      : backend.contentStatus.length > 0 ? backend.contentStatus : "正在处理…"
                                color: root.theme.text
                                font.pixelSize: 13
                                elide: Text.ElideRight
                            }
                            AppProgress {
                                visible: backend.contentBusy
                                palette: root.theme
                                Layout.preferredWidth: 110
                                running: true
                            }
                        }
                    }

                    // 版本筛选
                    Rectangle {
                        width: parent.width
                        visible: root.filters.length > 1
                        implicitHeight: 46
                        radius: 10
                        color: root.theme.surface
                        border.width: 1
                        border.color: root.theme.border

                        Flickable {
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            contentWidth: chipsRow.implicitWidth
                            contentHeight: height
                            clip: true
                            flickableDirection: Flickable.HorizontalFlick
                            boundsBehavior: Flickable.StopAtBounds

                            RowLayout {
                                id: chipsRow
                                height: parent.height
                                spacing: 6
                                Repeater {
                                    model: root.filters
                                    Rectangle {
                                        required property string modelData
                                        readonly property bool selected: root.versionFilter === modelData
                                        implicitWidth: chipLabel.implicitWidth + 24
                                        implicitHeight: 30
                                        radius: 15
                                        color: selected ? root.theme.accent : (chipHover.hovered ? root.theme.hover : "transparent")
                                        HoverHandler { id: chipHover }
                                        Text {
                                            id: chipLabel
                                            anchors.centerIn: parent
                                            text: modelData
                                            color: selected ? "#ffffff" : root.theme.secondaryText
                                            font.pixelSize: 13
                                            font.weight: selected ? Font.DemiBold : Font.Normal
                                        }
                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: root.versionFilter = modelData
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // 版本列表（按 MC 版本分组，可展开）
                    Rectangle {
                        width: parent.width
                        visible: root.groups.length > 0
                        implicitHeight: groupsColumn.implicitHeight + 12
                        radius: 12
                        color: root.theme.surface
                        border.width: 1
                        border.color: root.theme.border

                        Column {
                            id: groupsColumn
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 6
                            spacing: 2

                            Repeater {
                                model: root.groups
                                Column {
                                    required property var modelData
                                    width: groupsColumn.width
                                    spacing: 0

                                    Rectangle {
                                        width: parent.width
                                        height: 50
                                        radius: 9
                                        color: groupHover.hovered ? root.theme.surfaceAlt : "transparent"
                                        HoverHandler { id: groupHover }
                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 12
                                            anchors.rightMargin: 12
                                            spacing: 10
                                            Rectangle {
                                                Layout.preferredWidth: 30
                                                Layout.preferredHeight: 30
                                                radius: 8
                                                color: root.theme.accentSoft
                                                Icon {
                                                    anchors.centerIn: parent
                                                    name: "cube"
                                                    size: 15
                                                    color: root.theme.accentText
                                                }
                                            }
                                            Text {
                                                text: modelData.key
                                                color: root.theme.text
                                                font.pixelSize: 14
                                                font.weight: Font.DemiBold
                                            }
                                            Text {
                                                text: modelData.items.length + " 个版本"
                                                color: root.theme.mutedText
                                                font.pixelSize: 12
                                            }
                                            Item { Layout.fillWidth: true }
                                            Icon {
                                                name: root.isExpanded(modelData.key) ? "chevronDown" : "chevronRight"
                                                size: 17
                                                color: root.theme.mutedText
                                            }
                                        }
                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: root.expandedKey = root.isExpanded(modelData.key) ? "__none__" : modelData.key
                                        }
                                    }

                                    Column {
                                        width: parent.width
                                        visible: root.isExpanded(modelData.key)
                                        spacing: 4

                                        Repeater {
                                            model: modelData.items
                                            Rectangle {
                                                required property var modelData
                                                readonly property bool ok: root.compatible(modelData)
                                                width: groupsColumn.width
                                                height: 64
                                                radius: 9
                                                color: root.theme.surfaceAlt
                                                opacity: ok ? 1 : 0.72

                                                RowLayout {
                                                    anchors.fill: parent
                                                    anchors.leftMargin: 12
                                                    anchors.rightMargin: 10
                                                    spacing: 10

                                                    ColumnLayout {
                                                        Layout.fillWidth: true
                                                        spacing: 3
                                                        RowLayout {
                                                            spacing: 7
                                                            Text {
                                                                text: modelData.name
                                                                color: root.theme.text
                                                                font.pixelSize: 14
                                                                font.weight: Font.DemiBold
                                                                elide: Text.ElideRight
                                                                Layout.maximumWidth: 360
                                                            }
                                                            Badge {
                                                                palette: root.theme
                                                                text: root.versionTypeLabel(modelData.type)
                                                                tone: root.versionTone(modelData.type)
                                                            }
                                                            Badge {
                                                                palette: root.theme
                                                                text: root.loadersText(modelData)
                                                                tone: "accent"
                                                            }
                                                            Badge {
                                                                visible: !ok
                                                                palette: root.theme
                                                                text: "与当前实例不兼容"
                                                                tone: "danger"
                                                            }
                                                        }
                                                        Text {
                                                            Layout.fillWidth: true
                                                            text: (modelData.filename || "未知文件") + " · " + root.formatSize(modelData.size)
                                                                  + " · " + root.formatDate(modelData.date)
                                                                  + " · MC " + root.filteredText(modelData)
                                                            color: root.theme.mutedText
                                                            font.pixelSize: 12
                                                            elide: Text.ElideRight
                                                        }
                                                    }

                                                    AppButton {
                                                        visible: root.kind !== "modpack"
                                                        palette: root.theme
                                                        compact: true
                                                        variant: "primary"
                                                        iconName: "download"
                                                        text: "安装"
                                                        enabled: ok && root.selectedInstance.length > 0
                                                        onClicked: backend.installContentVersion(root.kind, root.projectId,
                                                                                                modelData.id || modelData.fileId || "", root.title,
                                                                                                root.selectedInstance,
                                                                                                root.sourceName)
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // 加载中 / 空状态
                    Column {
                        width: parent.width
                        visible: root.loading && root.versions.length === 0
                        spacing: 8
                        topPadding: 20
                        bottomPadding: 20
                        Icon {
                            anchors.horizontalCenter: parent.horizontalCenter
                            name: "download"
                            size: 26
                            color: root.theme.mutedText
                        }
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: "正在加载 " + root.title + " 的版本列表…"
                            color: root.theme.secondaryText
                            font.pixelSize: 13
                        }
                    }
                    Text {
                        width: parent.width
                        visible: !root.loading && root.groups.length === 0 && root.detailError.length === 0
                        horizontalAlignment: Text.AlignHCenter
                        topPadding: 14
                        bottomPadding: 14
                        text: root.versionFilter === "全部" ? "该项目暂无可展示的版本" : "没有支持 Minecraft " + root.versionFilter + " 的版本"
                        color: root.theme.mutedText
                        font.pixelSize: 13
                    }
                }
            }
        }
    }
}
