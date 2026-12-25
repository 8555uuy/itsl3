import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import "../components"

Item {
    id: root
    property var theme
    property string pageId: "market"
    signal navigateRequested(string pageId)

    readonly property var market: backend.pluginManager.marketplace
    readonly property var pm: backend.pluginManager

    property string searchText: ""
    property string filterCategory: "all"
    property string sortBy: "default"
    property bool onlyInstalled: false

    function buildFiltered(entries, query, cat, sortMode, onlyInst) {
        const q = (query || "").trim().toLowerCase()
        let list = []
        for (let i = 0; i < (entries || []).length; ++i) {
            const e = entries[i]
            if (cat === "featured" && e.featured !== true) continue
            if (cat !== "all" && cat !== "featured" && (e.category || "tools") !== cat) continue
            if (onlyInst && e.installed !== true) continue
            if (q.length > 0) {
                const hay = ((e.name || "") + " " + (e.id || "") + " " + (e.author || "") + " "
                             + (e.description || "") + " " + ((e.tags || []).join(" ")) + " "
                             + (e.categoryLabel || "")).toLowerCase()
                if (hay.indexOf(q) === -1) continue
            }
            list.push(e)
        }
        if (sortMode === "name") {
            list.sort(function (a, b) { return String(a.name || "").localeCompare(String(b.name || "")) })
        } else if (sortMode === "update") {
            list.sort(function (a, b) {
                const au = a.hasUpdate === true ? 1 : 0, bu = b.hasUpdate === true ? 1 : 0
                return bu - au
            })
        }
        return list
    }

    function updateCount() {
        let n = 0
        const list = market.entries || []
        for (let i = 0; i < list.length; ++i)
            if (list[i].hasUpdate === true && list[i].compatible !== false) ++n
        return n
    }

    Component.onCompleted: {
        if ((market.entries || []).length === 0 && !market.busy) market.refresh()
    }

    FileDialog {
        id: localPkgDialog
        title: "选择 .itslpack 插件包"
        nameFilters: ["itsl3 插件包 (*.itslpack *.zip)", "所有文件 (*)"]
        onAccepted: pm.installLocalPluginPackage(selectedFile.toString())
    }

    // ---------------- 详情弹窗 ----------------
    Dialog {
        id: detailDialog
        parent: Overlay.overlay
        property var entry: ({})
        property string readmeText: ""
        property bool readmeLoading: false
        property int tabIndex: 0

        function openFor(e) {
            entry = e || ({})
            readmeText = ""
            readmeLoading = true
            tabIndex = 0
            open()
            market.fetchReadme(entry.id || "")
        }

        Connections {
            target: root.market
            function onReadmeReady(id, md) {
                if (id === detailDialog.entry.id) {
                    detailDialog.readmeText = md
                    detailDialog.readmeLoading = false
                }
            }
        }

        modal: true
        anchors.centerIn: parent
        width: Math.min(760, parent ? parent.width - 60 : 760)
        height: Math.min(660, parent ? parent.height - 48 : 660)
        padding: 0
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            radius: 16
            color: root.theme.surface
            border.width: 1
            border.color: root.theme.border
        }

        contentItem: ColumnLayout {
            spacing: 0

            ColumnLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 22
                Layout.rightMargin: 22
                Layout.topMargin: 20
                Layout.bottomMargin: 14
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12
                    Rectangle {
                        implicitWidth: 48
                        implicitHeight: 48
                        Layout.preferredWidth: 48
                        Layout.preferredHeight: 48
                        radius: 12
                        color: root.theme.accentSoft
                        Icon { anchors.centerIn: parent; name: detailDialog.entry.icon || "plug"; size: 24; color: root.theme.accentText }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3
                        RowLayout {
                            spacing: 8
                            Text { text: detailDialog.entry.name || ""; color: root.theme.text; font.pixelSize: 19; font.weight: Font.Bold }
                            Badge { palette: root.theme; visible: detailDialog.entry.official === true; text: "官方"; tone: "green" }
                            Badge { palette: root.theme; visible: detailDialog.entry.featured === true; text: "精选"; tone: "violet" }
                        }
                        Text {
                            text: "v" + (detailDialog.entry.version || "") + " · 作者 " + (detailDialog.entry.author || "未知")
                                  + " · 来源 " + (detailDialog.entry.sourceName || "")
                            color: root.theme.mutedText
                            font.pixelSize: 12
                        }
                    }
                    Item { Layout.fillWidth: true }
                    AppButton {
                        palette: root.theme
                        compact: true
                        variant: "ghost"
                        iconName: "close"
                        onClicked: detailDialog.close()
                    }
                    }

                RowLayout {
                    spacing: 8
                    Text {
                        Layout.fillWidth: true
                        text: detailDialog.entry.description || ""
                        color: root.theme.secondaryText
                        font.pixelSize: 13
                        wrapMode: Text.Wrap
                    }
                }

                RowLayout {
                    spacing: 8
                    AppButton {
                        palette: root.theme
                        compact: true
                        variant: detailDialog.entry.installed && !detailDialog.entry.hasUpdate ? "secondary" : "primary"
                        iconName: detailDialog.entry.installed ? "refresh" : "plus"
                        text: detailDialog.entry.hasUpdate ? ("更新到 v" + detailDialog.entry.version)
                              : (detailDialog.entry.installed ? "重新安装 / 覆盖" : "安装此插件")
                        enabled: !pm.installBusy && detailDialog.entry.compatible !== false
                        onClicked: {
                            market.installPlugin(detailDialog.entry.id)
                            detailDialog.close()
                        }
                    }
                    AppButton {
                        palette: root.theme
                        compact: true
                        variant: "secondary"
                        iconName: "external"
                        visible: (detailDialog.entry.repository || "").length > 0
                        text: "项目仓库"
                        onClicked: Qt.openUrlExternally(detailDialog.entry.repository)
                    }

                    Text {
                        visible: detailDialog.entry.compatible === false
                        text: "需要 itsl3 " + (detailDialog.entry.minAppVersion || "") + "+"
                        color: root.theme.danger
                        font.pixelSize: 12
                    }
                    Item { Layout.fillWidth: true }
                    AppButton {
                        palette: root.theme
                        compact: true
                        variant: "secondary"
                        text: "关闭"
                        onClicked: detailDialog.close()
                    }
                }
            }

            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: root.theme.border }

            RowLayout {
                Layout.leftMargin: 22
                Layout.topMargin: 10
                spacing: 8
                AppButton {
                    palette: root.theme; compact: true
                    variant: detailDialog.tabIndex === 0 ? "primary" : "ghost"
                    text: "功能介绍"
                    onClicked: detailDialog.tabIndex = 0
                }
                AppButton {
                    palette: root.theme; compact: true
                    variant: detailDialog.tabIndex === 1 ? "primary" : "ghost"
                    text: "权限申请（" + (detailDialog.entry.permissionDetails || []).length + "）"
                    onClicked: detailDialog.tabIndex = 1
                }
                Item { Layout.fillWidth: true }
            }

            ScrollView {
                id: detailScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: 22
                Layout.topMargin: 10
                contentWidth: availableWidth
                clip: true

                ColumnLayout {
                    width: detailScroll.availableWidth
                    spacing: 10

                    Text {
                        visible: detailDialog.tabIndex === 0
                        Layout.fillWidth: true
                        textFormat: Text.MarkdownText
                        text: detailDialog.readmeLoading ? "正在加载介绍…"
                              : (detailDialog.readmeText || "该插件暂未提供介绍文档。")
                        color: root.theme.text
                        font.pixelSize: 13
                        wrapMode: Text.Wrap
                        onLinkActivated: function(link) { Qt.openUrlExternally(link) }
                    }

                    ColumnLayout {
                        visible: detailDialog.tabIndex === 1
                        Layout.fillWidth: true
                        spacing: 8
                        Repeater {
                            model: detailDialog.entry.permissionDetails || []
                            delegate: Rectangle {
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: permInfo.implicitHeight + 20
                                radius: 9
                                color: modelData.riskLevel === "high"
                                       ? Qt.alpha(root.theme.danger, root.theme.dark ? 0.13 : 0.07)
                                       : root.theme.field
                                RowLayout {
                                    id: permInfo
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.margins: 10
                                    spacing: 10
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Text { text: modelData.title || ""; color: root.theme.text; font.pixelSize: 13; font.weight: Font.Medium }
                                        Text { text: modelData.description || ""; color: root.theme.mutedText; font.pixelSize: 11; wrapMode: Text.Wrap; Layout.fillWidth: true }
                                    }
                                    Badge {
                                        palette: root.theme
                                        text: modelData.riskLevel === "high" ? "高危" : (modelData.riskLevel === "sensitive" ? "敏感" : "普通")
                                        tone: modelData.riskLevel === "high" ? "danger" : (modelData.riskLevel === "sensitive" ? "amber" : "neutral")
                                    }
                                }
                            }
                        }
                        Text {
                            visible: (detailDialog.entry.permissionDetails || []).length === 0
                            text: "此插件不申请任何特殊权限。"
                            color: root.theme.mutedText
                            font.pixelSize: 12
                        }
                    }
                }
            }
        }
    }

    // ---------------- 插件源管理弹窗 ----------------
    Dialog {
        id: sourcesDialog
        parent: Overlay.overlay
        property string addError: ""

        modal: true
        anchors.centerIn: parent
        width: Math.min(660, parent ? parent.width - 60 : 660)
        height: Math.min(560, parent ? parent.height - 60 : 560)
        padding: 0
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            radius: 16
            color: root.theme.surface
            border.width: 1
            border.color: root.theme.border
        }

        contentItem: ColumnLayout {
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 22
                Layout.rightMargin: 22
                Layout.topMargin: 20
                spacing: 12
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Text {
                        Layout.fillWidth: true
                        text: "插件源管理"
                        color: root.theme.text
                        font.pixelSize: 18
                        font.weight: Font.Bold
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "官方源不可删除。添加第三方源后会在其合并插件列表（plugins.json）时合并进市场；支持源级 Ed25519 公钥自动验签。"
                        color: root.theme.mutedText
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }
                }
                AppButton {
                    palette: root.theme
                    compact: true
                    variant: "ghost"
                    iconName: "close"
                    onClicked: sourcesDialog.close()
                }
            }

            ScrollView {
                id: srcScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.leftMargin: 22
                Layout.rightMargin: 22
                contentWidth: availableWidth
                clip: true
                ColumnLayout {
                    width: srcScroll.availableWidth
                    spacing: 8
                    Repeater {
                        model: root.market.sources
                        delegate: Rectangle {
                            required property var modelData
                            Layout.fillWidth: true
                            implicitHeight: 62
                            radius: 10
                            color: root.theme.field
                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 12
                                spacing: 10
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    RowLayout {
                                        spacing: 6
                                        Text { text: modelData.name; color: root.theme.text; font.pixelSize: 14; font.weight: Font.Medium }
                                        Badge { palette: root.theme; visible: modelData.builtin === true; text: "内置"; tone: "green" }
                                        Badge { palette: root.theme; visible: (modelData.publicKey || "").length === 64; text: "公钥验签"; tone: "teal" }
                                    }
                                    Text { text: modelData.url; color: root.theme.mutedText; font.pixelSize: 11; elide: Text.ElideRight; Layout.fillWidth: true }
                                }
                                AppSwitch {
                                    palette: root.theme
                                    checked: modelData.enabled !== false
                                    onToggled: root.market.setSourceEnabled(modelData.url, checked)
                                }
                                AppButton {
                                    palette: root.theme; compact: true; variant: "danger"
                                    visible: modelData.builtin !== true
                                    text: "删除"
                                    onClicked: root.market.removeSource(modelData.url)
                                }
                            }
                        }
                    }
                }
            }

            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: root.theme.border }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 22
                Layout.rightMargin: 22
                Layout.bottomMargin: 18
                spacing: 8
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Field { id: srcName; palette: root.theme; Layout.fillWidth: true; placeholderText: "源名称（如 社区插件源）" }
                    Field { id: srcUrl; palette: root.theme; Layout.preferredWidth: 280; placeholderText: "https://…/plugins.json" }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Field { id: srcPub; palette: root.theme; Layout.fillWidth: true; placeholderText: "可选：源 Ed25519 公钥（64 位 hex），用于验证插件签名" }
                    AppButton {
                        palette: root.theme
                        variant: "primary"
                        iconName: "plus"
                        text: "添加源"
                        onClicked: {
                            const res = root.market.addSource(srcName.text, srcUrl.text, srcPub.text)
                            sourcesDialog.addError = res.ok ? "" : (res.error || "添加失败")
                            if (res.ok) { srcName.text = ""; srcUrl.text = ""; srcPub.text = "" }
                        }
                    }
                }
                Text {
                    visible: sourcesDialog.addError.length > 0
                    text: sourcesDialog.addError
                    color: root.theme.danger
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 22
                Layout.rightMargin: 22
                Layout.bottomMargin: 16
                Item { Layout.fillWidth: true }
                AppButton { palette: root.theme; variant: "primary"; text: "完成"; onClicked: sourcesDialog.close() }
            }
        }
    }

    // ---------------- 页面主体 ----------------
    ScrollView {
        id: scroll
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            x: 28
            y: 2
            width: scroll.availableWidth - 56
            spacing: 14

            AppCard {
                Layout.fillWidth: true
                palette: root.theme
                padding: 18

                ColumnLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 14

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 14
                        Rectangle {
                            implicitWidth: 46
                            implicitHeight: 46
                            Layout.preferredWidth: 46
                            Layout.preferredHeight: 46
                            radius: 12
                            color: root.theme.accentSoft
                            Icon { anchors.centerIn: parent; name: "package"; size: 24; color: root.theme.accentText }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 3
                            RowLayout {
                                spacing: 8
                                Text { text: "插件市场"; color: root.theme.text; font.pixelSize: 20; font.weight: Font.Bold }
                                Badge { palette: root.theme; text: "DSH 扩展生态"; tone: "accent" }
                            }
                            Text {
                                text: "发现与安装 DSH/Cordis 风格插件 · 多源聚合 · SHA-256 与 Ed25519 签名保护"
                                color: root.theme.mutedText
                                font.pixelSize: 12
                                wrapMode: Text.Wrap
                            }
                        }
                        AppButton {
                            palette: root.theme
                            variant: "secondary"
                            iconName: "settings"
                            text: "插件源"
                            onClicked: sourcesDialog.open()
                        }
                        AppButton {
                            palette: root.theme
                            variant: "secondary"
                            iconName: "plus"
                            text: "本地安装"
                            onClicked: localPkgDialog.open()
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        Field {
                            id: searchField
                            palette: root.theme
                            Layout.fillWidth: true
                            placeholderText: "搜索插件名称、标签、作者或功能…"
                            onTextChanged: root.searchText = text
                        }
                        AppComboBox {
                            id: sortCombo
                            palette: root.theme
                            Layout.preferredWidth: 136
                            model: [
                                { label: "综合推荐", value: "default" },
                                { label: "可更新优先", value: "update" },
                                { label: "按名称排序", value: "name" }
                            ]
                            textRole: "label"
                            onActivated: function(index) { root.sortBy = model[index].value }
                        }
                        AppButton {
                            palette: root.theme
                            variant: root.onlyInstalled ? "primary" : "secondary"
                            iconName: "check"
                            text: "仅看已装"
                            onClicked: root.onlyInstalled = !root.onlyInstalled
                        }
                        AppButton {
                            palette: root.theme
                            variant: "primary"
                            iconName: "refresh"
                            text: market.busy ? "刷新中…" : "刷新市场"
                            enabled: !market.busy
                            onClicked: market.refresh()
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: market.status + (market.lastUpdatedText ? " · 更新于 " + market.lastUpdatedText : ""); color: root.theme.mutedText; font.pixelSize: 11; Layout.fillWidth: true; elide: Text.ElideRight }
                        Text { text: "已安装 " + root.pm.plugins.length + " 个"; color: root.theme.mutedText; font.pixelSize: 11 }
                    }
                }
            }

            // 分类胶囊与标签
            Flow {
                Layout.fillWidth: true
                spacing: 8
                Repeater {
                    model: root.market.categoryItems
                    delegate: Rectangle {
                        required property var modelData
                        readonly property bool active: root.filterCategory === modelData.key
                        implicitHeight: 32
                        implicitWidth: chipLabel.implicitWidth + 26
                        radius: 16
                        color: active ? root.theme.accent : root.theme.surface
                        border.width: 1
                        border.color: active ? root.theme.accent : root.theme.border
                        Text {
                            id: chipLabel
                            anchors.centerIn: parent
                            text: modelData.label + " " + modelData.count
                            color: parent.active ? "#ffffff" : root.theme.secondaryText
                            font.pixelSize: 12
                            font.weight: parent.active ? Font.DemiBold : Font.Normal
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.filterCategory = modelData.key
                        }
                    }
                }
            }

            // 可更新提示条
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 46
                visible: root.updateCount() > 0
                radius: 10
                color: root.theme.accentSoft
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    spacing: 10
                    Icon { name: "sparkle"; size: 16; color: root.theme.accentText }
                    Text { text: "有 " + root.updateCount() + " 个已安装插件有新版本可用"; color: root.theme.text; font.pixelSize: 13; Layout.fillWidth: true }
                    AppButton {
                        palette: root.theme; compact: true; variant: "primary"
                        text: "一键全部更新"
                        onClicked: root.market.installUpdates()
                    }
                }
            }

            Text {
                Layout.fillWidth: true
                text: "找到 " + gridModel.model.length + " 个插件"
                color: root.theme.mutedText
                font.pixelSize: 12
            }

            GridLayout {
                id: gridModel
                readonly property var model: root.buildFiltered(root.market.entries, root.searchText,
                                                                 root.filterCategory, root.sortBy, root.onlyInstalled)
                Layout.fillWidth: true
                columns: scroll.availableWidth > 1020 ? 2 : 1
                columnSpacing: 12
                rowSpacing: 12

                Repeater {
                    model: gridModel.model
                    delegate: AppCard {
                        id: itemCard
                        required property var modelData
                        readonly property var e: modelData
                        palette: root.theme
                        padding: 16
                        Layout.fillWidth: true
                        implicitHeight: 212

                        ColumnLayout {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10
                                Rectangle {
                                    implicitWidth: 40
                                    implicitHeight: 40
                                    Layout.preferredWidth: 40
                                    Layout.preferredHeight: 40
                                    radius: 10
                                    color: root.theme.accentSoft
                                    Icon { anchors.centerIn: parent; name: itemCard.e.icon || "plug"; size: 20; color: root.theme.accentText }
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    RowLayout {
                                        spacing: 6
                                        Text { text: itemCard.e.name || ""; color: root.theme.text; font.pixelSize: 15; font.weight: Font.Bold; elide: Text.ElideRight; Layout.maximumWidth: 220 }
                                        Badge { palette: root.theme; visible: itemCard.e.official === true; text: "官方"; tone: "green" }
                                        Badge { palette: root.theme; visible: itemCard.e.featured === true; text: "精选"; tone: "violet" }
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: "v" + (itemCard.e.version || "") + " · " + (itemCard.e.author || "") + " · " + (itemCard.e.categoryLabel || "")
                                        color: root.theme.mutedText
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                    }
                                }
                                Badge {
                                    palette: root.theme
                                    visible: itemCard.e.installed === true
                                    text: itemCard.e.hasUpdate ? "可更新" : "已安装"
                                    tone: itemCard.e.hasUpdate ? "amber" : "teal"
                                }
                            }

                            Text {
                                Layout.fillWidth: true
                                text: itemCard.e.description || "暂无简介"
                                color: root.theme.secondaryText
                                font.pixelSize: 12
                                wrapMode: Text.Wrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                                height: 34
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                Repeater {
                                    model: (itemCard.e.tags || []).slice(0, 3)
                                    delegate: Rectangle {
                                        required property string modelData
                                        implicitHeight: 20
                                        implicitWidth: tagText.implicitWidth + 12
                                        radius: 5
                                        color: root.theme.field
                                        Text { id: tagText; anchors.centerIn: parent; text: modelData; color: root.theme.mutedText; font.pixelSize: 10 }
                                    }
                                }
                                Text {
                                    visible: itemCard.e.compatible === false
                                    text: "需 itsl3 " + (itemCard.e.minAppVersion || "") + "+"
                                    color: root.theme.danger
                                    font.pixelSize: 11
                                }
                                Item { Layout.fillWidth: true }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                Layout.topMargin: 2
                                spacing: 8
                                AppButton {
                                    palette: root.theme; compact: true; variant: "ghost"
                                    text: "详情"
                                    onClicked: detailDialog.openFor(itemCard.e)
                                }
                                Item { Layout.fillWidth: true }
                                Text { text: itemCard.e.sourceName || ""; color: root.theme.mutedText; font.pixelSize: 11; elide: Text.ElideRight; Layout.maximumWidth: 140 }
                                AppButton {
                                    palette: root.theme
                                    compact: true
                                    variant: (!itemCard.e.installed || itemCard.e.hasUpdate) ? "primary" : "secondary"
                                    iconName: itemCard.e.installed && !itemCard.e.hasUpdate ? "refresh" : "plus"
                                    text: itemCard.e.hasUpdate ? "更新"
                                          : (itemCard.e.installed ? "重装" : "安装")
                                    enabled: !pm.installBusy && itemCard.e.compatible !== false
                                    onClicked: root.market.installPlugin(itemCard.e.id)
                                }
                            }
                        }
                    }
                }
            }

            AppCard {
                Layout.fillWidth: true
                visible: gridModel.model.length === 0
                palette: root.theme
                padding: 32
                ColumnLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 10
                    Icon { name: "search"; size: 30; color: root.theme.mutedText; Layout.alignment: Qt.AlignHCenter }
                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: market.busy ? "正在加载插件列表…"
                              : ((market.entries || []).length === 0 ? "暂未获取到市场插件，可尝试刷新或导入本地插件包" : "没有匹配的插件")
                        color: root.theme.text
                        font.pixelSize: 14
                    }
                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        spacing: 8
                        AppButton {
                            palette: root.theme; variant: "secondary"; text: "清空筛选"
                            visible: (market.entries || []).length > 0
                            onClicked: { root.searchText = ""; searchField.text = ""; root.filterCategory = "all"; root.onlyInstalled = false }
                        }
                        AppButton {
                            palette: root.theme; variant: "primary"; text: "导入本地插件包"
                            onClicked: localPkgDialog.open()
                        }
                    }
                }
            }

            // 管理入口跳转卡片
            AppCard {
                Layout.fillWidth: true
                palette: root.theme
                padding: 14
                RowLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 10
                    Icon { name: "plug"; size: 18; color: root.theme.accentText }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1
                        Text { text: "已安装插件的管理（启停、权限、配置、熔断恢复）"; color: root.theme.text; font.pixelSize: 13; font.weight: Font.DemiBold }
                        Text { text: "市场负责发现与安装；插件启停与卸载请到「插件管理」页操作"; color: root.theme.mutedText; font.pixelSize: 11 }
                    }
                    AppButton {
                        palette: root.theme; variant: "secondary"; compact: true
                        text: "前往插件管理"
                        onClicked: root.navigateRequested("plugins")
                    }
                }
            }

            Item { implicitHeight: 12 }
        }
    }
}
