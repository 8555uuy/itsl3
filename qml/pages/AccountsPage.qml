import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

Item {
    id: root
    property var theme

    Dialog {
        id: confirmDialog
        property string accountId: ""
        modal: true
        anchors.centerIn: parent
        width: 380
        padding: 18
        closePolicy: Popup.CloseOnEscape

        background: Rectangle {
            radius: 8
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
                    color: Qt.alpha(root.theme.danger, 0.12)
                    Icon { anchors.centerIn: parent; name: "trash"; size: 16; color: root.theme.danger }
                }
                Text { text: "删除账号"; color: root.theme.text; font.pixelSize: 16; font.weight: Font.Bold }
                Item { Layout.fillWidth: true }
                AppButton {
                    palette: root.theme
                    compact: true
                    variant: "ghost"
                    iconName: "close"
                    onClicked: confirmDialog.close()
                }
                }
            Text {
                text: "只会删除启动器内保存的账号与本地凭据，是否继续？"
                color: root.theme.secondaryText
                font.pixelSize: 14
                lineHeight: 1.35
                wrapMode: Text.Wrap
                Layout.fillWidth: true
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
                    onClicked: confirmDialog.close()
                }
                AppButton {
                    palette: root.theme
                    variant: "danger"
                    iconName: "trash"
                    text: "确认删除"
                    onClicked: {
                        backend.removeAccount(confirmDialog.accountId)
                        confirmDialog.close()
                    }
                }
            }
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

            // 账号列表
            AppCard {
                Layout.fillWidth: true
                palette: root.theme
                padding: 16

                ColumnLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 10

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
                            Icon { anchors.centerIn: parent; name: "user"; size: 18; color: root.theme.accentText }
                        }
                        ColumnLayout {
                            spacing: 1
                            Text { text: "账号列表"; color: root.theme.text; font.pixelSize: 16; font.weight: Font.Bold }
                            Text { text: "选择一个账号作为当前启动身份"; color: root.theme.mutedText; font.pixelSize: 12 }
                        }
                        Item { Layout.fillWidth: true }
                        Badge { palette: root.theme; text: backend.accounts.length + " 个账号"; tone: "neutral" }
                    }

                    Text {
                        visible: backend.accounts.length === 0
                        text: "还没有账号，可在下方使用微软正版登录、创建离线账号或配置皮肤站外置登录。"
                        color: root.theme.secondaryText
                        font.pixelSize: 14
                        Layout.topMargin: 6
                    }

                    Repeater {
                        model: backend.accounts

                        delegate: Rectangle {
                            required property var modelData
                            Layout.fillWidth: true
                            implicitHeight: 72
                            radius: 10
                            color: backend.currentAccountId === modelData.id ? root.theme.accentSoft : root.theme.surfaceAlt
                            border.width: 0

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 13
                                anchors.rightMargin: 12
                                spacing: 11

                                AccountAvatar {
                                    palette: root.theme
                                    name: modelData.name || ""
                                    avatarFile: modelData.avatarFile || ""
                                    size: 40
                                    background: backend.currentAccountId === modelData.id ? root.theme.surface : root.theme.accentSoft
                                    Layout.preferredWidth: 40
                                    Layout.preferredHeight: 40
                                }
                                ColumnLayout {
                                    Layout.maximumWidth: 100000
                                    spacing: 2
                                    Layout.fillWidth: true
                                    RowLayout {
                                        spacing: 8
                                        Text {
                                            text: modelData.name
                                            color: root.theme.text
                                            font.pixelSize: 14
                                            font.weight: Font.DemiBold
                                        }
                                        Badge {
                                            palette: root.theme
                                            text: modelData.type === "offline" ? "离线账号" : (modelData.type === "microsoft" ? "微软正版" : "外置登录")
                                            tone: modelData.type === "offline" ? "neutral" : (modelData.type === "microsoft" ? "green" : "violet")
                                        }
                                    }
                                    Text {
                                        text: modelData.type === "offline" ? "本地 UUID · 无需联网验证"
                                            : (modelData.type === "microsoft" ? "Minecraft Java Edition · 正版登录" : "authlib-injector 外置认证")
                                        color: root.theme.secondaryText
                                        font.pixelSize: 12
                                    }
                                }
                                Badge {
                                    visible: backend.currentAccountId === modelData.id
                                    palette: root.theme
                                    text: "当前使用"
                                    tone: "accent"
                                    small: false
                                }
                                AppButton {
                                    visible: backend.currentAccountId !== modelData.id
                                    palette: root.theme
                                    compact: true
                                    text: "选择"
                                    onClicked: backend.selectAccount(modelData.id)
                                }
                                AppButton {
                                    palette: root.theme
                                    compact: true
                                    variant: "danger"
                                    iconName: "trash"
                                    text: "删除"
                                    onClicked: {
                                        confirmDialog.accountId = modelData.id
                                        confirmDialog.open()
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // 微软正版登录
            AppCard {
                Layout.fillWidth: true
                palette: root.theme
                padding: 16

                ColumnLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 11

                    RowLayout {
                        spacing: 10
                        Rectangle {
                            implicitWidth: 36
                            implicitHeight: 36
                            Layout.preferredWidth: 36
                            Layout.preferredHeight: 36
                            radius: 10
                            color: root.theme.accentSoft
                            Icon { anchors.centerIn: parent; name: "shield"; size: 18; color: root.theme.accentText }
                        }
                        ColumnLayout {
                            spacing: 1
                            Text { text: "微软正版登录"; color: root.theme.text; font.pixelSize: 16; font.weight: Font.Bold }
                            Text { text: "Minecraft Java Edition · 微软 OAuth 设备码登录"; color: root.theme.mutedText; font.pixelSize: 12 }
                        }
                        Item { Layout.fillWidth: true }
                        Badge {
                            palette: root.theme
                            text: backend.microsoftLogin.active ? "等待验证" : "正版"
                            tone: backend.microsoftLogin.active ? "amber" : "green"
                        }
                    }

                    Text {
                        visible: !backend.microsoftLogin.active && (backend.microsoftLogin.error || "").length > 0
                        Layout.fillWidth: true
                        text: backend.microsoftLogin.error || ""
                        color: root.theme.danger
                        font.pixelSize: 13
                        wrapMode: Text.Wrap
                    }

                    Rectangle {
                        visible: backend.microsoftLogin.active
                        Layout.fillWidth: true
                        Layout.maximumWidth: 100000
                        implicitHeight: msColumn.implicitHeight + 28
                        radius: 10
                        color: root.theme.surfaceAlt
                        border.width: 1
                        border.color: root.theme.border

                        ColumnLayout {
                            id: msColumn
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 14
                            spacing: 10

                            Text {
                                Layout.fillWidth: true
                                text: "在浏览器打开微软验证页面，并输入下面的设备码："
                                color: root.theme.secondaryText
                                font.pixelSize: 13
                                wrapMode: Text.Wrap
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10

                                Rectangle {
                                    implicitHeight: 50
                                    implicitWidth: msCode.implicitWidth + 32
                                    radius: 8
                                    color: root.theme.surface
                                    border.width: 1
                                    border.color: root.theme.border

                                    Text {
                                        id: msCode
                                        anchors.centerIn: parent
                                        text: backend.microsoftLogin.userCode || "········"
                                        color: root.theme.text
                                        font.pixelSize: 26
                                        font.weight: Font.Bold
                                        font.letterSpacing: 3
                                        font.family: "Consolas"
                                    }
                                }
                                AppButton {
                                    palette: root.theme
                                    compact: true
                                    text: "复制代码"
                                    onClicked: backend.copyText(backend.microsoftLogin.userCode || "")
                                }
                                Item { Layout.fillWidth: true }
                                AppButton {
                                    palette: root.theme
                                    variant: "primary"
                                    iconName: "external"
                                    text: "打开验证页面"
                                    onClicked: backend.openUrl(backend.microsoftLogin.verificationUri || "")
                                }
                                AppButton {
                                    palette: root.theme
                                    text: "取消"
                                    onClicked: backend.cancelMicrosoftLogin()
                                }
                            }

                            Text {
                                Layout.fillWidth: true
                                text: backend.microsoftLogin.message || "等待浏览器完成验证…"
                                color: root.theme.mutedText
                                font.pixelSize: 12
                                wrapMode: Text.Wrap
                            }
                        }
                    }

                    Callout {
                        Layout.fillWidth: true
                        palette: root.theme
                        icon: "shield"
                        text: "无需在启动器内输入微软密码；登录后自动读取正版档案与皮肤头像，令牌在 Windows 上使用 DPAPI 加密保存，启动时若临近过期会自动续期。"
                    }

                    RowLayout {
                        Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        Item { Layout.fillWidth: true }
                        AppButton {
                            visible: !backend.microsoftLogin.active
                            palette: root.theme
                            variant: "primary"
                            iconName: "shield"
                            text: "开始微软登录"
                            onClicked: backend.startMicrosoftLogin()
                        }
                    }
                }
            }

            // 创建离线账号
            AppCard {
                Layout.fillWidth: true
                palette: root.theme
                padding: 16

                ColumnLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 10

                    RowLayout {
                        spacing: 10
                        Rectangle {
                            implicitWidth: 36
                            implicitHeight: 36
                            Layout.preferredWidth: 36
                            Layout.preferredHeight: 36
                            radius: 10
                            color: root.theme.accentSoft
                            Icon { anchors.centerIn: parent; name: "plus"; size: 18; color: root.theme.accentText }
                        }
                        ColumnLayout {
                            spacing: 1
                            Text { text: "创建离线账号"; color: root.theme.text; font.pixelSize: 16; font.weight: Font.Bold }
                            Text { text: "用于单人游戏与离线测试，玩家名会生成固定的本地 UUID"; color: root.theme.mutedText; font.pixelSize: 12 }
                        }
                    }

                    RowLayout {
                        Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        spacing: 9
                        Field {
                            id: offlineName
                            palette: root.theme
                            Layout.fillWidth: true
                            placeholderText: "玩家名，3–16 位字母、数字或下划线，例如 Steve_2026"
                            onAccepted: backend.addOfflineAccount(text)
                        }
                        AppButton {
                            palette: root.theme
                            variant: "primary"
                            iconName: "plus"
                            text: "创建并选择"
                            onClicked: backend.addOfflineAccount(offlineName.text)
                        }
                    }

                    Callout {
                        Layout.fillWidth: true
                        palette: root.theme
                        text: "离线账号不能进入开启正版验证的服务器；需要联网验证时请使用外置登录。"
                    }
                }
            }

            // 皮肤站外置登录
            AppCard {
                Layout.fillWidth: true
                palette: root.theme
                padding: 16

                ColumnLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 11

                    RowLayout {
                        spacing: 10
                        Rectangle {
                            implicitWidth: 36
                            implicitHeight: 36
                            Layout.preferredWidth: 36
                            Layout.preferredHeight: 36
                            radius: 10
                            color: root.theme.accentSoft
                            Icon { anchors.centerIn: parent; name: "lock"; size: 18; color: root.theme.accentText }
                        }
                        ColumnLayout {
                            spacing: 1
                            Text { text: "皮肤站外置登录"; color: root.theme.text; font.pixelSize: 16; font.weight: Font.Bold }
                            Text { text: "authlib-injector 协议 · 适用于 LittleSkin 等皮肤站"; color: root.theme.mutedText; font.pixelSize: 12 }
                        }
                    }

                    GridLayout {
    Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        columns: 2
                        columnSpacing: 12
                        rowSpacing: 10

                        ColumnLayout {
                            Layout.maximumWidth: 100000
                            Layout.fillWidth: true
                            spacing: 6
                            Text { text: "认证服务器"; color: root.theme.secondaryText; font.pixelSize: 12; font.weight: Font.DemiBold }
                            Field {
                                id: server
                                palette: root.theme
                                Layout.fillWidth: true
                                placeholderText: "https://littleskin.cn/api/yggdrasil"
                            }
                        }
                        ColumnLayout {
                            Layout.maximumWidth: 100000
                            Layout.fillWidth: true
                            spacing: 6
                            Text { text: "用户名 / 邮箱"; color: root.theme.secondaryText; font.pixelSize: 12; font.weight: Font.DemiBold }
                            Field {
                                id: username
                                palette: root.theme
                                Layout.fillWidth: true
                                placeholderText: "皮肤站登录邮箱或用户名"
                            }
                        }
                        ColumnLayout {
                            Layout.maximumWidth: 100000
                            Layout.fillWidth: true
                            spacing: 6
                            Text { text: "密码"; color: root.theme.secondaryText; font.pixelSize: 12; font.weight: Font.DemiBold }
                            Field {
                                id: password
                                palette: root.theme
                                Layout.fillWidth: true
                                echoMode: TextInput.Password
                                placeholderText: "仅用于本次认证，不会保存"
                            }
                        }
                        ColumnLayout {
                            Layout.maximumWidth: 100000
                            Layout.fillWidth: true
                            spacing: 6
                            Text { text: "authlib-injector.jar"; color: root.theme.secondaryText; font.pixelSize: 12; font.weight: Font.DemiBold }
                            Field {
                                id: authlib
                                palette: root.theme
                                Layout.fillWidth: true
                                placeholderText: "填写 jar 的完整本地路径"
                            }
                        }
                    }

                    Callout {
                        Layout.fillWidth: true
                        palette: root.theme
                        icon: "shield"
                        text: "密码仅用于本次认证，不会保存；令牌在 Windows 上使用 DPAPI 加密。需要自行准备与皮肤站匹配的 authlib-injector。"
                    }

                    RowLayout {
                        Layout.maximumWidth: 100000
                        Layout.fillWidth: true
                        Item { Layout.fillWidth: true }
                        AppButton {
                            palette: root.theme
                            variant: "primary"
                            iconName: "lock"
                            text: "登录并添加账号"
                            onClicked: {
                                backend.authenticateExternal(server.text, username.text, password.text, authlib.text)
                                password.text = ""
                            }
                        }
                    }
                }
            }

            Item { Layout.preferredHeight: 6 }
        }
    }
}
