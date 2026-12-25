import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import "../components"

Item {
    id: root
    property var theme
    property string accentColor: "#2f6bed"
    // 下载速度预设：auto=6/4（默认），stable=2/1（单线程最稳），fast=12/6，custom=用户手改数值
    readonly property string dlPreset: {
        const p = backend.setting("download/parallelFiles", 6)
        const s = backend.setting("download/shardCount", 4)
        if (p === 6 && s === 4) return "auto"
        if (p === 2 && s === 1) return "stable"
        if (p === 12 && s === 6) return "fast"
        return "custom"
    }
    function applyPreset(name) {
        if (name === "auto") { backend.setSetting("download/parallelFiles", 6); backend.setSetting("download/shardCount", 4) }
        else if (name === "stable") { backend.setSetting("download/parallelFiles", 2); backend.setSetting("download/shardCount", 1) }
        else if (name === "fast") { backend.setSetting("download/parallelFiles", 12); backend.setSetting("download/shardCount", 6) }
    }
    function setCustomParallel(v) { backend.setSetting("download/parallelFiles", v) }
    function setCustomShard(v) { backend.setSetting("download/shardCount", v) }

    Component.onCompleted: accentColor = backend.setting("ui/accent", "#2f6bed")

    FileDialog {
        id: wallpaperDialog
        title: "选择背景图片"
        nameFilters: ["图片 (*.png *.jpg *.jpeg *.webp *.bmp)"]
        onAccepted: {
            let path = selectedFile.toString()
            if (path.startsWith("file://")) path = decodeURIComponent(path.slice(7))
            backend.setWallpaper(path)
        }
    }

    FileDialog {
        id: javaFileDialog
        title: "选择 Java 可执行文件"
        nameFilters: ["Java 可执行文件 (*.exe *.bat *.cmd)", "所有文件 (*)"]
        onAccepted: {
            let path = selectedFile.toString()
            if (path.startsWith("file://")) path = decodeURIComponent(path.slice(7))
            backend.selectJava(path)
        }
    }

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

            // 更新与公告
            AppCard {
                Layout.fillWidth: true
                palette: root.theme
                padding: 16

                ColumnLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 0

                    RowLayout {
                        spacing: 10
                        Layout.bottomMargin: 12
                        Rectangle {
                            implicitWidth: 36
                            implicitHeight: 36
                            Layout.preferredWidth: 36
                            Layout.preferredHeight: 36
                            radius: 10
                            color: root.theme.accentSoft
                            Icon { anchors.centerIn: parent; name: "refresh"; size: 18; color: root.theme.accentText }
                        }
                        ColumnLayout {
                            spacing: 1
                            Text { text: "更新与公告"; color: root.theme.text; font.pixelSize: 16; font.weight: Font.Bold }
                            Text { text: "自动检查 GitHub Releases 新版本，并接收启动器公告"; color: root.theme.mutedText; font.pixelSize: 12 }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.maximumWidth: 100000
                        Layout.topMargin: 4
                        Layout.bottomMargin: 10
                        spacing: 12

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.maximumWidth: 100000
                            spacing: 4
                            RowLayout {
                                spacing: 8
                                Text { text: "当前版本"; color: root.theme.text; font.pixelSize: 14 }
                                Badge { palette: root.theme; text: "v" + backend.appVersion; tone: "accent" }
                            }
                            Text {
                                Layout.fillWidth: true
                                text: backend.updateBusy
                                      ? "正在检查更新…"
                                      : (backend.updateStatus.length > 0
                                         ? backend.updateStatus
                                         : "启动时自动检查更新，每 6 小时复查一次")
                                color: root.theme.mutedText
                                font.pixelSize: 12
                                wrapMode: Text.Wrap
                            }
                        }
                        AppButton {
                            palette: root.theme
                            iconName: "refresh"
                            text: "检查更新"
                            enabled: !backend.updateBusy && !backend.updateDownloading
                            onClicked: backend.checkForUpdates(true)
                        }
                    }

                    Rectangle {
                        visible: backend.updateAvailable || backend.updateReady || backend.updateDownloading
                        Layout.fillWidth: true
                        Layout.bottomMargin: 10
                        implicitHeight: updateBoxRow.implicitHeight + 20
                        radius: 9
                        color: root.theme.field
                        border.width: 1
                        border.color: Qt.alpha(root.theme.accent, 0.25)

                        RowLayout {
                            id: updateBoxRow
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 10
                            spacing: 10

                            Rectangle {
                                implicitWidth: 30
                                implicitHeight: 30
                                Layout.preferredWidth: 30
                                Layout.preferredHeight: 30
                                Layout.alignment: Qt.AlignTop
                                radius: 8
                                color: root.theme.accentSoft
                                Icon {
                                    anchors.centerIn: parent
                                    name: backend.updateReady ? "check" : "download"
                                    size: 15
                                    color: root.theme.accentText
                                }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.maximumWidth: 100000
                                spacing: 4

                                RowLayout {
                                    spacing: 7
                                    Text {
                                        text: backend.updateReady
                                              ? "更新 v" + (backend.updateInfo.version || "") + " 已准备好"
                                              : (backend.updateDownloading
                                                 ? "正在下载更新 v" + (backend.updateInfo.version || "")
                                                 : "发现新版本 v" + (backend.updateInfo.version || ""))
                                        color: root.theme.text
                                        font.pixelSize: 14
                                        font.weight: Font.DemiBold
                                    }
                                    Badge {
                                        palette: root.theme
                                        tone: backend.updateReady ? "green" : "accent"
                                        text: backend.updateReady
                                              ? "待安装"
                                              : (backend.updateDownloading
                                                 ? backend.updateProgress + "%"
                                                 : "可更新")
                                    }
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: backend.updateReady
                                          ? "重启启动器即可自动完成安装"
                                          : (backend.updateDownloading
                                             ? backend.updateStatus
                                             : ((backend.updateInfo.notes || "").split("\n")[0] || "点击查看更新说明并下载"))
                                    color: root.theme.mutedText
                                    font.pixelSize: 12
                                    elide: Text.ElideRight
                                }
                                AppProgress {
                                    visible: backend.updateDownloading || backend.updateReady
                                    Layout.fillWidth: true
                                    value: backend.updateReady ? 100 : backend.updateProgress
                                    running: backend.updateDownloading && backend.updateProgress <= 0
                                }
                            }
                            AppButton {
                                palette: root.theme
                                compact: true
                                variant: "secondary"
                                iconName: "download"
                                text: "查看"
                                Layout.alignment: Qt.AlignVCenter
                                onClicked: backend.showUpdateDialog()
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.maximumWidth: 100000
                        Layout.topMargin: 4
                        Layout.bottomMargin: 10
                        spacing: 14
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.maximumWidth: 100000
                            spacing: 2
                            Text { text: "自动检查更新"; color: root.theme.text; font.pixelSize: 14 }
                            Text { text: "启动时与每 6 小时检查 GitHub 上的 update.json"; color: root.theme.mutedText; font.pixelSize: 12 }
                        }
                        AppSwitch {
                            palette: root.theme
                            checked: backend.setting("update/autoCheck", true)
                            onToggled: backend.setSetting("update/autoCheck", checked)
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.maximumWidth: 100000
                        Layout.bottomMargin: 10
                        spacing: 14
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.maximumWidth: 100000
                            spacing: 2
                            Text { text: "自动下载更新"; color: root.theme.text; font.pixelSize: 14 }
                            Text { text: "发现新版本后后台下载并校验 SHA-256，完成后提示重启安装"; color: root.theme.mutedText; font.pixelSize: 12; wrapMode: Text.Wrap; Layout.fillWidth: true }
                        }
                        AppSwitch {
                            palette: root.theme
                            checked: backend.setting("update/autoDownload", true)
                            onToggled: backend.setSetting("update/autoDownload", checked)
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.maximumWidth: 100000
                        Layout.bottomMargin: 10
                        spacing: 9
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.maximumWidth: 100000
                            spacing: 2
                            Text { text: "启动器公告"; color: root.theme.text; font.pixelSize: 14 }
                            Text {
                                Layout.fillWidth: true
                                text: backend.announcementsBusy
                                      ? "正在获取公告…"
                                      : (backend.announcementsStatus.length > 0
                                         ? backend.announcementsStatus + " · 来自仓库 announcements.json"
                                         : "启动时自动获取仓库中的公告")
                                color: root.theme.mutedText
                                font.pixelSize: 12
                                wrapMode: Text.Wrap
                            }
                        }
                        AppButton {
                            palette: root.theme
                            compact: true
                            variant: "secondary"
                            iconName: "message"
                            text: "查看公告"
                            onClicked: backend.showAnnouncements()
                        }
                        AppButton {
                            palette: root.theme
                            compact: true
                            variant: "ghost"
                            iconName: "refresh"
                            text: "刷新"
                            enabled: !backend.announcementsBusy
                            onClicked: backend.checkAnnouncements(true, false)
                        }
                    }

                    Callout {
                        Layout.fillWidth: true
                        Layout.bottomMargin: 2
                        palette: root.theme
                        text: "更新包从 GitHub Releases 下载并校验 SHA-256；自动安装需要程序目录可写（便携目录），安装在 Program Files 时会改为打开发布页。公告与更新清单分别由仓库根目录的 announcements.json 与 update.json 控制。"
                    }
                }
            }

            // AI 能力（全局总开关 + 敏感操作确认）
            AppCard {
                Layout.fillWidth: true
                palette: root.theme
                padding: 16

                ColumnLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 0

                    RowLayout {
                        spacing: 10
                        Layout.bottomMargin: 12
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
                            spacing: 1
                            Text { text: "AI 能力"; color: root.theme.text; font.pixelSize: 16; font.weight: Font.Bold }
                            Text { text: "供具备 ai.request 权限的插件使用；API 地址、模型与密钥由各插件自己的设置项配置"; color: root.theme.mutedText; font.pixelSize: 12 }
                        }
                    }

                    RowLayout {
                        Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        Layout.topMargin: 6
                        Layout.bottomMargin: 10
                        spacing: 14
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Text { text: "启用 AI 功能（全局总开关）"; color: root.theme.text; font.pixelSize: 14 }
                            Text { text: "关闭后所有插件的 ctx.ai.chat 请求都会立即被拒绝，不会发出网络请求（顶栏按钮也可一键开关）"; color: root.theme.mutedText; font.pixelSize: 12; wrapMode: Text.Wrap; Layout.fillWidth: true }
                        }
                        AppSwitch {
                            palette: root.theme
                            checked: backend.pluginManager.aiHub.enabled
                            onToggled: backend.pluginManager.aiHub.setEnabled(checked)
                        }
                    }

                    RowLayout {
                        Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        Layout.topMargin: 6
                        Layout.bottomMargin: 4
                        spacing: 14
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Text { text: "AI 敏感操作执行前弹窗确认"; color: root.theme.text; font.pixelSize: 14 }
                            Text { text: "AI 函数调用链中的敏感工具（插件标记 sensitive）需经你允许才执行；关闭后自动放行。弹窗超时 2 分钟未操作按拒绝处理"; color: root.theme.mutedText; font.pixelSize: 12; wrapMode: Text.Wrap; Layout.fillWidth: true }
                        }
                        AppSwitch {
                            palette: root.theme
                            checked: backend.pluginManager.aiHub.confirmSensitive
                            onToggled: backend.pluginManager.aiHub.setConfirmSensitive(checked)
                        }
                    }
                }
            }

            // 下载与网络
            AppCard {
                Layout.fillWidth: true
                palette: root.theme
                padding: 16

                ColumnLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 0

                    RowLayout {
                        spacing: 10
                        Layout.bottomMargin: 12
                        Rectangle {
                            implicitWidth: 36
                            implicitHeight: 36
                            Layout.preferredWidth: 36
                            Layout.preferredHeight: 36
                            radius: 10
                            color: root.theme.accentSoft
                            Icon { anchors.centerIn: parent; name: "download"; size: 18; color: root.theme.accentText }
                        }
                        ColumnLayout {
                            spacing: 1
                            Text { text: "下载与网络"; color: root.theme.text; font.pixelSize: 16; font.weight: Font.Bold }
                            Text { text: "下载源、并发文件数与单文件分片"; color: root.theme.mutedText; font.pixelSize: 12 }
                        }
                    }

                    RowLayout {
                        Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        Layout.topMargin: 6
                        Layout.bottomMargin: 10
                        spacing: 14
                        Text { text: "下载源"; color: root.theme.text; font.pixelSize: 14; Layout.fillWidth: true }
                        AppComboBox {
                            palette: root.theme
                            Layout.preferredWidth: 250
                            model: [
                                {text: "官方源 + BMCLAPI 自动切换", value: 0},
                                {text: "仅官方源", value: 1},
                                {text: "仅 BMCLAPI", value: 2}
                            ]
                            textRole: "text"
                            Component.onCompleted: currentIndex = backend.setting("download/source", 0)
                            onActivated: backend.setSetting("download/source", model[index].value)
                        }
                    }

                    RowLayout {
                        Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        Layout.topMargin: 10
                        Layout.bottomMargin: 6
                        spacing: 14
                        ColumnLayout {
                            Layout.maximumWidth: 100000
                            spacing: 2
                            Layout.fillWidth: true
                            Text { text: "下载速度"; color: root.theme.text; font.pixelSize: 14 }
                            Text { text: "自动是推荐值；不确定就保持自动，一般不需要手动调整"; color: root.theme.mutedText; font.pixelSize: 12 }
                        }
                        RowLayout {
                            spacing: 6
                            AppButton {
                                palette: root.theme
                                compact: true
                                variant: root.dlPreset === "auto" ? "primary" : "ghost"
                                text: "自动"
                                onClicked: root.applyPreset("auto")
                            }
                            AppButton {
                                palette: root.theme
                                compact: true
                                variant: root.dlPreset === "stable" ? "primary" : "ghost"
                                text: "稳定"
                                onClicked: root.applyPreset("stable")
                            }
                            AppButton {
                                palette: root.theme
                                compact: true
                                variant: root.dlPreset === "fast" ? "primary" : "ghost"
                                text: "高速"
                                onClicked: root.applyPreset("fast")
                            }
                            AppButton {
                                palette: root.theme
                                compact: true
                                variant: "ghost"
                                text: advancedDl.visible ? "收起高级设置" : "高级设置…"
                                onClicked: advancedDl.visible = !advancedDl.visible
                            }
                        }
                    }

                    ColumnLayout {
                        id: advancedDl
                        visible: false
                        Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        Layout.leftMargin: 4
                        spacing: 10

                        Text {
                            text: "高级设置：预设对应的数值。改动后会标记为\"自定义\""
                            color: root.theme.mutedText
                            font.pixelSize: 11
                        }

                        RowLayout {
                            Layout.maximumWidth: 100000
                            Layout.fillWidth: true
                            spacing: 14
                            ColumnLayout {
                                Layout.maximumWidth: 100000
                                spacing: 2
                                Layout.fillWidth: true
                                Text { text: "下载并发文件数"; color: root.theme.text; font.pixelSize: 14 }
                                Text { text: "同时下载的文件数量，范围 1–16，自动 = 6"; color: root.theme.mutedText; font.pixelSize: 12 }
                            }
                            AppSpinBox {
                                palette: root.theme
                                Layout.preferredWidth: 150
                                from: 1
                                to: 16
                                value: backend.setting("download/parallelFiles", 6)
                                onValueModified: root.setCustomParallel(value)
                            }
                        }

                        RowLayout {
                            Layout.maximumWidth: 100000
                            Layout.fillWidth: true
                            spacing: 14
                            ColumnLayout {
                                Layout.maximumWidth: 100000
                                spacing: 2
                                Layout.fillWidth: true
                                Text { text: "单文件分片数"; color: root.theme.text; font.pixelSize: 14 }
                                Text { text: "大于等于 2 MiB 的文件按 Range 分片并发，范围 1–8，1 表示关闭，自动 = 4"; color: root.theme.mutedText; font.pixelSize: 12 }
                            }
                            AppSpinBox {
                                palette: root.theme
                                Layout.preferredWidth: 150
                                from: 1
                                to: 8
                                value: backend.setting("download/shardCount", 4)
                                onValueModified: root.setCustomShard(value)
                            }
                        }

                        Text {
                            visible: root.dlPreset === "custom"
                            text: "当前为自定义数值，可点上方\"自动\"恢复推荐值"
                            color: root.theme.mutedText
                            font.pixelSize: 11
                        }
                    }

                    Callout {
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        palette: root.theme
                        text: "分片失败会自动降级为单线程重试；自动模式下安装前会先测速，优先使用延迟更低的下载源。"
                    }
                }
            }

            // Java 与启动
            AppCard {
                Layout.fillWidth: true
                palette: root.theme
                padding: 16

                ColumnLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 0

                    RowLayout {
                        spacing: 10
                        Layout.bottomMargin: 12
                        Rectangle {
                            implicitWidth: 36
                            implicitHeight: 36
                            Layout.preferredWidth: 36
                            Layout.preferredHeight: 36
                            radius: 10
                            color: root.theme.accentSoft
                            Icon { anchors.centerIn: parent; name: "java"; size: 18; color: root.theme.accentText }
                        }
                        ColumnLayout {
                            spacing: 1
                            Text { text: "Java 与启动"; color: root.theme.text; font.pixelSize: 16; font.weight: Font.Bold }
                            Text { text: "Java 路径、内存上限与游戏窗口尺寸"; color: root.theme.mutedText; font.pixelSize: 12 }
                        }
                    }

                    RowLayout {
                        Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        spacing: 9
                        ColumnLayout {
                            Layout.maximumWidth: 100000
                            Layout.fillWidth: true
                            spacing: 2
                            Text { text: "Java 运行时"; color: root.theme.text; font.pixelSize: 14 }
                            Text { text: "点击选择要使用的 Java；默认“自动选择”会按实例的 MC 版本匹配最合适的版本"; color: root.theme.mutedText; font.pixelSize: 12; wrapMode: Text.Wrap; Layout.fillWidth: true; Layout.maximumWidth: 100000 }
                        }
                        AppButton {
                            palette: root.theme
                            iconName: "refresh"
                            text: backend.javaScanning ? "扫描中…" : "重新扫描"
                            enabled: !backend.javaScanning
                            onClicked: backend.rescanJava()
                        }
                        AppButton {
                            palette: root.theme
                            iconName: "hardDrive"
                            text: "浏览…"
                            onClicked: javaFileDialog.open()
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.maximumWidth: 100000
                        Layout.topMargin: 8
                        spacing: 6

                        Rectangle {
                            id: autoOption
                            readonly property bool selected: backend.javaSelected.length === 0
                            Layout.fillWidth: true
                            Layout.maximumWidth: 100000
                            implicitHeight: 54
                            radius: 10
                            color: autoOption.selected ? root.theme.accentSoft : root.theme.surfaceAlt
                            border.width: autoOption.selected ? 1 : 0
                            border.color: root.theme.accent

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12
                                spacing: 10
                                Rectangle {
                                    implicitWidth: 32
                                    implicitHeight: 32
                                    radius: 8
                                    color: autoOption.selected ? root.theme.accent : root.theme.surface
                                    Icon { anchors.centerIn: parent; name: "sparkle"; size: 16; color: autoOption.selected ? "#ffffff" : root.theme.mutedText }
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.maximumWidth: 100000
                                    spacing: 1
                                    Text { text: "自动选择（推荐）"; color: root.theme.text; font.pixelSize: 14; font.weight: Font.DemiBold }
                                    Text { text: "按实例的 MC 版本匹配最合适的 Java；缺失时启动会自动下载"; color: root.theme.mutedText; font.pixelSize: 12; elide: Text.ElideRight; Layout.fillWidth: true; Layout.maximumWidth: 100000 }
                                }
                                Icon { visible: autoOption.selected; name: "check"; size: 16; color: root.theme.accentText }
                            }
                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.selectJava("") }
                        }

                        Repeater {
                            model: backend.javaList
                            delegate: Rectangle {
                                id: javaItem
                                readonly property bool selected: backend.javaSelected === modelData.path
                                Layout.fillWidth: true
                                Layout.maximumWidth: 100000
                                implicitHeight: 58
                                radius: 10
                                color: javaItem.selected ? root.theme.accentSoft : root.theme.surfaceAlt
                                border.width: javaItem.selected ? 1 : 0
                                border.color: root.theme.accent

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 12
                                    spacing: 10
                                    Rectangle {
                                        implicitWidth: 32
                                        implicitHeight: 32
                                        radius: 8
                                        color: javaItem.selected ? root.theme.accent : root.theme.surface
                                        Icon { anchors.centerIn: parent; name: "java"; size: 16; color: javaItem.selected ? "#ffffff" : root.theme.mutedText }
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        Layout.maximumWidth: 100000
                                        spacing: 1
                                        RowLayout {
                                            spacing: 7
                                            Text { text: "Java " + modelData.major; color: root.theme.text; font.pixelSize: 14; font.weight: Font.DemiBold }
                                            Text { text: modelData.vendor; color: root.theme.mutedText; font.pixelSize: 12 }
                                            Text { text: (modelData.arch || (modelData.is64Bit ? "x64" : "x86")); color: modelData.is64Bit ? root.theme.mutedText : root.theme.warning; font.pixelSize: 11 }
                                            Rectangle {
                                                visible: modelData.managed
                                                implicitWidth: managedLabel.implicitWidth + 12
                                                implicitHeight: 18
                                                radius: 9
                                                color: root.theme.accentSoft
                                                Text { id: managedLabel; anchors.centerIn: parent; text: "启动器下载"; color: root.theme.accentText; font.pixelSize: 10; font.weight: Font.DemiBold }
                                            }
                                            Text { text: modelData.source; color: root.theme.mutedText; font.pixelSize: 11; visible: !modelData.managed }
                                        }
                                        Text { text: "Java " + modelData.version + " · " + modelData.path; color: root.theme.mutedText; font.pixelSize: 12; elide: Text.ElideMiddle; Layout.fillWidth: true; Layout.maximumWidth: 100000 }
                                    }
                                    Icon { visible: javaItem.selected; name: "check"; size: 16; color: root.theme.accentText }
                                }
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.selectJava(modelData.path) }
                            }
                        }

                        Callout {
                            visible: backend.javaList.length === 0 && !backend.javaScanning
                            Layout.fillWidth: true
                            palette: root.theme
                            text: "未检测到可用的 Java。可点击下方按钮自动下载对应版本，或手动安装后点击“重新扫描”。"
                        }
                    }

                    RowLayout {
                        Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        Layout.topMargin: 8
                        spacing: 8
                        ColumnLayout {
                            Layout.maximumWidth: 100000
                            Layout.fillWidth: true
                            spacing: 2
                            Text { text: "下载 Java 运行时"; color: root.theme.text; font.pixelSize: 14 }
                            Text { text: "Eclipse Temurin JRE，保存到数据目录 runtimes 并校验 SHA-256"; color: root.theme.mutedText; font.pixelSize: 12; wrapMode: Text.Wrap; Layout.fillWidth: true; Layout.maximumWidth: 100000 }
                        }
                        Flow {
                            Layout.maximumWidth: 100000
                            spacing: 6
                            AppButton { palette: root.theme; compact: true; text: "Java 8"; enabled: !backend.javaDownloading; onClicked: backend.downloadJava(8) }
                            AppButton { palette: root.theme; compact: true; text: "Java 11"; enabled: !backend.javaDownloading; onClicked: backend.downloadJava(11) }
                            AppButton { palette: root.theme; compact: true; text: "Java 16"; enabled: !backend.javaDownloading; onClicked: backend.downloadJava(16) }
                            AppButton { palette: root.theme; compact: true; text: "Java 17"; enabled: !backend.javaDownloading; onClicked: backend.downloadJava(17) }
                            AppButton { palette: root.theme; compact: true; text: "Java 21"; enabled: !backend.javaDownloading; onClicked: backend.downloadJava(21) }
                        }
                    }

                    ColumnLayout {
                        visible: backend.javaDownloading || backend.javaStatus.length > 0
                        Layout.fillWidth: true
                        Layout.maximumWidth: 100000
                        Layout.topMargin: 8
                        spacing: 6
                        AppProgress { palette: root.theme; Layout.fillWidth: true; value: backend.javaProgress; running: backend.javaDownloading }
                        Text { text: backend.javaStatus; color: backend.javaDownloading ? root.theme.text : root.theme.mutedText; font.pixelSize: 12; wrapMode: Text.Wrap; Layout.fillWidth: true; Layout.maximumWidth: 100000 }
                    }

                    Callout {
                        Layout.fillWidth: true
                        Layout.topMargin: 10
                        palette: root.theme
                        text: "Java 版本建议：1.16.5 及更早使用 Java 8；1.17–1.20.1 使用 Java 17；1.20.2 及以后使用 Java 21。启动前会自动校验所选 Java，版本过低时会明确提示。"
                    }


                    RowLayout {
    Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        Layout.topMargin: 10
                        Layout.bottomMargin: 10
                        spacing: 14
                        ColumnLayout {
                            Layout.maximumWidth: 100000
                            spacing: 2
                            Layout.fillWidth: true
                            Text { text: "启动前检查文件完整性"; color: root.theme.text; font.pixelSize: 14 }
                            Text { text: "启动前逐文件校验游戏文件，缺失或损坏的自动补下（推荐开启，首次启动旧安装会稍慢）"; color: root.theme.mutedText; font.pixelSize: 12; wrapMode: Text.Wrap; Layout.maximumWidth: 100000 }
                        }
                        AppSwitch {
                            palette: root.theme
                            checked: backend.setting("launch/autoCheckFiles", true)
                            onToggled: backend.setSetting("launch/autoCheckFiles", checked)
                        }
                    }

                    RowLayout {
    Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        Layout.topMargin: 10
                        Layout.bottomMargin: 10
                        spacing: 14
                        ColumnLayout {
                            Layout.maximumWidth: 100000
                            spacing: 2
                            Layout.fillWidth: true
                            Text { text: "最大内存"; color: root.theme.text; font.pixelSize: 14 }
                            Text { text: "分配给 JVM 的最大堆内存（MB），每档 512"; color: root.theme.mutedText; font.pixelSize: 12 }
                        }
                        AppSpinBox {
                            palette: root.theme
                            Layout.preferredWidth: 160
                            from: 512
                            to: 32768
                            stepSize: 512
                            value: backend.setting("launch/memoryMb", 4096)
                            onValueModified: backend.setSetting("launch/memoryMb", value)
                        }
                    }


                    RowLayout {
    Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        Layout.topMargin: 10
                        spacing: 14
                        ColumnLayout {
                            Layout.maximumWidth: 100000
                            spacing: 2
                            Layout.fillWidth: true
                            Text { text: "游戏窗口尺寸"; color: root.theme.text; font.pixelSize: 14 }
                            Text { text: "启动时请求的游戏窗口宽度与高度"; color: root.theme.mutedText; font.pixelSize: 12 }
                        }
                        RowLayout {
                            spacing: 7
                            AppSpinBox {
                                palette: root.theme
                                Layout.preferredWidth: 128
                                from: 640
                                to: 3840
                                value: backend.setting("launch/width", 854)
                                onValueModified: backend.setSetting("launch/width", value)
                            }
                            Text { text: "×"; color: root.theme.mutedText; font.pixelSize: 14 }
                            AppSpinBox {
                                palette: root.theme
                                Layout.preferredWidth: 128
                                from: 360
                                to: 2160
                                value: backend.setting("launch/height", 480)
                                onValueModified: backend.setSetting("launch/height", value)
                            }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; Layout.topMargin: 12; Layout.bottomMargin: 4; height: 1; color: root.theme.border }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Text { text: "垃圾回收器（GC）"; color: root.theme.text; font.pixelSize: 14 }
                            Text { text: "默认自动使用 G1GC（含 Mojang 调优参数）；ZGC 需 Java 15+，实例设置可单独覆盖"; color: root.theme.mutedText; font.pixelSize: 12; wrapMode: Text.Wrap; Layout.fillWidth: true }
                        }
                        ComboBox {
                            id: gcCombo
                            Layout.preferredWidth: 180
                            model: [
                                {label: "自动（推荐 G1GC）", value: "auto"},
                                {label: "强制 G1GC", value: "g1"},
                                {label: "ZGC（低延迟）", value: "zgc"},
                                {label: "不添加 GC 参数", value: "none"}
                            ]
                            textRole: "label"
                            currentIndex: {
                                const v = backend.setting("launch/gcMode", "auto")
                                for (let i = 0; i < model.length; ++i) if (model[i].value === v) return i
                                return 0
                            }
                            onActivated: backend.setSetting("launch/gcMode", model[currentIndex].value)
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 10
                        spacing: 5
                        Text { text: "全局自定义 JVM 参数"; color: root.theme.text; font.pixelSize: 14 }
                        Field {
                            Layout.fillWidth: true
                            palette: root.theme
                            placeholderText: "例如 -XX:+UseStringDeduplication（实例设置中的参数可覆盖同名参数）"
                            text: backend.setting("launch/jvmArgs", "")
                            onEditingFinished: backend.setSetting("launch/jvmArgs", text)
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 8
                        spacing: 5
                        Text { text: "全局自定义游戏参数"; color: root.theme.text; font.pixelSize: 14 }
                        Field {
                            Layout.fillWidth: true
                            palette: root.theme
                            placeholderText: "例如 --fullscreen（支持引号包裹含空格的参数，自动去重）"
                            text: backend.setting("launch/gameArgs", "")
                            onEditingFinished: backend.setSetting("launch/gameArgs", text)
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 8
                        spacing: 5
                        Text { text: "默认自动进服地址"; color: root.theme.text; font.pixelSize: 14 }
                        Field {
                            Layout.fillWidth: true
                            palette: root.theme
                            placeholderText: "例如 mc.example.com 或 mc.example.com:25565，留空不自动进服（支持 Quick Play）"
                            text: backend.setting("launch/serverAddress", "")
                            onEditingFinished: backend.setSetting("launch/serverAddress", text)
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 10
                        spacing: 14
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Text { text: "启动游戏时最小化启动器"; color: root.theme.text; font.pixelSize: 14 }
                            Text { text: "游戏进程独立运行并实时写入日志文件，关闭启动器也不会杀死游戏"; color: root.theme.mutedText; font.pixelSize: 12 }
                        }
                        AppSwitch {
                            palette: root.theme
                            checked: backend.setting("launch/minimizeOnStart", false)
                            onToggled: backend.setSetting("launch/minimizeOnStart", checked)
                        }
                    }
                }
            }

            // 外观
            AppCard {
                Layout.fillWidth: true
                palette: root.theme
                padding: 16

                ColumnLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 0

                    RowLayout {
                        spacing: 10
                        Layout.bottomMargin: 12
                        Rectangle {
                            implicitWidth: 36
                            implicitHeight: 36
                            Layout.preferredWidth: 36
                            Layout.preferredHeight: 36
                            radius: 10
                            color: root.theme.accentSoft
                            Icon { anchors.centerIn: parent; name: "sparkle"; size: 18; color: root.theme.accentText }
                        }
                        ColumnLayout {
                            spacing: 1
                            Text { text: "外观"; color: root.theme.text; font.pixelSize: 16; font.weight: Font.Bold }
                            Text { text: "明暗模式、主题色与显示辅助"; color: root.theme.mutedText; font.pixelSize: 12 }
                        }
                    }

                    RowLayout {
    Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        Layout.topMargin: 10
                        Layout.bottomMargin: 10
                        spacing: 14
                        ColumnLayout {
                            Layout.maximumWidth: 100000
                            spacing: 2
                            Layout.fillWidth: true
                            Text { text: "自定义背景"; color: root.theme.text; font.pixelSize: 14 }
                            Text {
                                color: root.theme.mutedText
                                font.pixelSize: 12
                                text: (backend.setting("ui/wallpaper", "") || "").toString().length > 0
                                      ? "已设置背景，卡片保持不透明以保护可读性"
                                      : "选择本地图片铺在主窗口底层"
                            }
                        }
                        AppButton {
                            palette: root.theme
                            compact: true
                            variant: "secondary"
                            iconName: "folder"
                            text: "选择图片"
                            onClicked: wallpaperDialog.open()
                        }
                        AppButton {
                            palette: root.theme
                            compact: true
                            variant: "ghost"
                            iconName: "trash"
                            visible: (backend.setting("ui/wallpaper", "") || "").toString().length > 0
                            text: "清除"
                            onClicked: backend.clearWallpaper()
                        }
                    }

                    RowLayout {
    Layout.maximumWidth: 100000
                        visible: (backend.setting("ui/wallpaper", "") || "").toString().length > 0
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        Layout.bottomMargin: 10
                        spacing: 14
                        ColumnLayout {
                            Layout.maximumWidth: 100000
                            spacing: 2
                            Layout.fillWidth: true
                            Text { text: "背景遮罩"; color: root.theme.text; font.pixelSize: 14 }
                            Text { text: "遮罩越重背景越淡、文字越清晰"; color: root.theme.mutedText; font.pixelSize: 12 }
                        }
                        Slider {
                            id: wallpaperTintSlider
                            from: 0.15
                            to: 0.9
                            stepSize: 0.05
                            value: Number(backend.setting("ui/wallpaperTint", 0.45)) || 0.45
                            implicitWidth: 180
                            onMoved: backend.setSetting("ui/wallpaperTint", value)
                        }
                        Text {
                            text: Math.round(wallpaperTintSlider.value * 100) + "%"
                            color: root.theme.mutedText
                            font.pixelSize: 12
                        }
                    }


                    RowLayout {
    Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        Layout.bottomMargin: 10
                        spacing: 14
                        ColumnLayout {
                            Layout.maximumWidth: 100000
                            spacing: 2
                            Layout.fillWidth: true
                            Text { text: "深色模式"; color: root.theme.text; font.pixelSize: 14 }
                            Text { text: "默认使用浅色主题，可随时切换到深色"; color: root.theme.mutedText; font.pixelSize: 12 }
                        }
                        AppSwitch {
                            palette: root.theme
                            checked: backend.setting("ui/dark", false)
                            onToggled: backend.setSetting("ui/dark", checked)
                        }
                    }


                    RowLayout {
    Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        Layout.topMargin: 10
                        Layout.bottomMargin: 10
                        spacing: 14
                        ColumnLayout {
                            Layout.maximumWidth: 100000
                            spacing: 2
                            Layout.fillWidth: true
                            Text { text: "主题色"; color: root.theme.text; font.pixelSize: 14 }
                            Text { text: "用于按钮、选中态与强调信息"; color: root.theme.mutedText; font.pixelSize: 12 }
                        }
                        RowLayout {
                            spacing: 8
                            Repeater {
                                model: ["#2f6bed", "#1e9bd7", "#0ea89a", "#e06a3b", "#9a5bd6"]
                                Item {
                                    required property string modelData
                                    implicitWidth: 30
                                    implicitHeight: 30
                                    Layout.preferredWidth: 30
                                    Layout.preferredHeight: 30
                                    Rectangle {
                                        anchors.centerIn: parent
                                        width: 24
                                        height: 24
                                        radius: 12
                                        color: modelData
                                        Icon {
                                            anchors.centerIn: parent
                                            visible: root.accentColor === modelData
                                            name: "check"
                                            size: 13
                                            weight: 2.6
                                            color: "#ffffff"
                                        }
                                    }
                                    Rectangle {
                                        visible: root.accentColor === modelData
                                        anchors.centerIn: parent
                                        width: 30
                                        height: 30
                                        radius: 15
                                        color: "transparent"
                                        border.width: 2
                                        border.color: root.theme.text
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            root.accentColor = modelData
                                            backend.setSetting("ui/accent", modelData)
                                        }
                                    }
                                }
                            }
                        }
                    }


                    RowLayout {
    Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        Layout.topMargin: 10
                        Layout.bottomMargin: 10
                        spacing: 14
                        ColumnLayout {
                            Layout.maximumWidth: 100000
                            spacing: 2
                            Layout.fillWidth: true
                            Text { text: "减少动画"; color: root.theme.text; font.pixelSize: 14 }
                            Text { text: "关闭过渡与进度动画，降低干扰"; color: root.theme.mutedText; font.pixelSize: 12 }
                        }
                        AppSwitch {
                            palette: root.theme
                            checked: backend.setting("ui/reduceMotion", false)
                            onToggled: backend.setSetting("ui/reduceMotion", checked)
                        }
                    }


                    RowLayout {
    Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        Layout.topMargin: 10
                        spacing: 14
                        ColumnLayout {
                            Layout.maximumWidth: 100000
                            spacing: 2
                            Layout.fillWidth: true
                            Text { text: "高对比度"; color: root.theme.text; font.pixelSize: 14 }
                            Text { text: "加深文字与边框对比，适合弱光或低视力环境"; color: root.theme.mutedText; font.pixelSize: 12 }
                        }
                        AppSwitch {
                            palette: root.theme
                            checked: backend.setting("ui/highContrast", false)
                            onToggled: backend.setSetting("ui/highContrast", checked)
                        }
                    }
                }
            }

            // 数据与反馈
            AppCard {
                Layout.fillWidth: true
                palette: root.theme
                padding: 16

                ColumnLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 0

                    RowLayout {
                        spacing: 10
                        Layout.bottomMargin: 12
                        Rectangle {
                            implicitWidth: 36
                            implicitHeight: 36
                            Layout.preferredWidth: 36
                            Layout.preferredHeight: 36
                            radius: 10
                            color: root.theme.accentSoft
                            Icon { anchors.centerIn: parent; name: "folder"; size: 18; color: root.theme.accentText }
                        }
                        ColumnLayout {
                            spacing: 1
                            Text { text: "数据与反馈"; color: root.theme.text; font.pixelSize: 16; font.weight: Font.Bold }
                            Text { text: "数据目录与反馈仓库地址"; color: root.theme.mutedText; font.pixelSize: 12 }
                        }
                    }

                    RowLayout {
    Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        Layout.bottomMargin: 10
                        spacing: 9
                        ColumnLayout {
                            Layout.maximumWidth: 100000
                            spacing: 6
                            Layout.fillWidth: true
                            Text { text: "数据目录"; color: root.theme.text; font.pixelSize: 14 }
                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: 38
                                radius: 8
                                color: root.theme.surfaceAlt
                                border.width: 1
                                border.color: root.theme.border
                                Text {
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 12
                                    text: backend.dataRoot
                                    color: root.theme.secondaryText
                                    font.pixelSize: 14
                                    verticalAlignment: Text.AlignVCenter
                                    elide: Text.ElideMiddle
                                }
                            }
                        }
                        AppButton {
                            palette: root.theme
                            iconName: "folder"
                            text: "打开"
                            Layout.alignment: Qt.AlignBottom
                            onClicked: backend.openDataFolder()
                        }
                    }

                    RowLayout {
                        Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        Layout.bottomMargin: 10
                        spacing: 9
                        Field {
                            id: customRootField
                            palette: root.theme
                            Layout.fillWidth: true
                            placeholderText: "自定义数据目录（留空恢复默认）：" + backend.defaultDataRoot()
                            Component.onCompleted: text = backend.customDataRoot()
                        }
                        AppButton {
                            palette: root.theme
                            iconName: "save"
                            text: "应用"
                            onClicked: backend.setCustomDataRoot(customRootField.text)
                        }
                    }

                    RowLayout {
    Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        Layout.bottomMargin: 10
                        spacing: 9
                        ColumnLayout {
                            Layout.maximumWidth: 100000
                            spacing: 6
                            Layout.fillWidth: true
                            Text { text: "GitHub 仓库"; color: root.theme.text; font.pixelSize: 14 }
                            Field {
                                palette: root.theme
                                Layout.fillWidth: true
                                text: backend.setting("feedback/repository", "https://github.com/8555uuy/itsl3")
                                onEditingFinished: backend.setSetting("feedback/repository", text)
                            }
                        }
                    }

                    Callout {
                        Layout.fillWidth: true
                        Layout.topMargin: 2
                        Layout.bottomMargin: 12
                        palette: root.theme
                        text: "安装版使用系统数据目录；在程序旁创建 portable.flag 文件可切换为便携模式。默认目录不可写时会自动回退到可写位置；更改数据目录后需重启启动器生效。"
                    }

                    RowLayout {
                        Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        AppButton {
                            palette: root.theme
                            iconName: "external"
                            text: "打开项目发布页"
                            onClicked: backend.openUrl(backend.setting("feedback/repository", "https://github.com/8555uuy/itsl3") + "/releases")
                        }
                    }
                }
            }

            Item { Layout.preferredHeight: 6 }
        }
    }
}
