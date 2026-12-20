import QtQuick
import QtQuick.Controls

Button {
    id: root
    property var palette
    property string variant: "secondary"
    property string iconName: ""
    property bool compact: false
    property bool large: false

    readonly property bool iconOnly: text.length === 0 && iconName.length > 0
    readonly property bool dark: palette ? palette.dark : false
    readonly property bool reduceMotion: palette ? palette.reduceMotion : false
    readonly property color accent: palette ? palette.accent : "#2f6bed"

    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    leftPadding: iconOnly ? 0 : (large ? 18 : compact ? 10 : 13)
    rightPadding: iconOnly ? 0 : (large ? 18 : compact ? 10 : 13)
    topPadding: 0
    bottomPadding: 0
    implicitHeight: large ? 44 : compact ? 30 : 36
    implicitWidth: iconOnly ? implicitHeight : implicitContentWidth + leftPadding + rightPadding
    opacity: enabled ? 1 : 0.42
    scale: down ? 0.98 : 1.0

    Behavior on scale { NumberAnimation { duration: root.reduceMotion ? 0 : 80; easing.type: Easing.OutCubic } }

    function bgColor() {
        if (!palette) return "#eef0f4"
        if (variant === "primary")
            return down ? Qt.darker(accent, 1.1) : hovered ? Qt.darker(accent, 1.05) : accent
        if (variant === "danger")
            return down ? Qt.alpha(palette.danger, dark ? 0.3 : 0.18)
                        : hovered ? Qt.alpha(palette.danger, dark ? 0.2 : 0.12)
                                  : Qt.alpha(palette.danger, dark ? 0.14 : 0.07)
        if (variant === "ghost")
            return hovered ? palette.surfaceAlt : "transparent"
        // secondary：浅底色文字按钮，不使用蓝色填充
        return hovered || down ? palette.hover : palette.surfaceAlt
    }

    function fgColor() {
        if (!palette) return "#222222"
        if (variant === "primary") return "#ffffff"
        if (variant === "danger") return dark ? "#ff9094" : "#c92a2f"
        if (variant === "ghost") return hovered ? palette.text : palette.secondaryText
        return palette.text
    }

    contentItem: Item {
        implicitWidth: inner.implicitWidth
        implicitHeight: inner.implicitHeight
        Row {
            id: inner
            anchors.centerIn: parent
            spacing: root.text.length > 0 && root.iconName.length > 0 ? 7 : 0
            Icon {
                visible: root.iconName.length > 0
                name: root.iconName
                color: root.fgColor()
                size: root.large ? 17 : root.compact ? 14 : 16
                weight: 2.0
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                visible: root.text.length > 0
                text: root.text
                color: root.fgColor()
                font.pixelSize: root.large ? 15 : root.compact ? 13 : 14
                font.weight: root.variant === "primary" ? Font.DemiBold : Font.Medium
                verticalAlignment: Text.AlignVCenter
            }
        }
    }

    background: Item {
        // 主按钮下方带一层极淡的主题色光晕，让唯一蓝色按钮有落点
        Rectangle {
            visible: root.variant === "primary" && root.enabled
            anchors.fill: parent
            anchors.topMargin: 3
            anchors.bottomMargin: -4
            anchors.leftMargin: 3
            anchors.rightMargin: -3
            radius: 10
            color: Qt.alpha(root.accent, root.dark ? 0.34 : 0.22)
        }
        Rectangle {
            anchors.fill: parent
            radius: 8
            color: root.bgColor()
            border.width: 1
            border.color: root.activeFocus
                          ? (root.palette ? root.palette.accent : "#2f6bed")
                          : (root.variant === "secondary" && root.palette ? root.palette.border : "transparent")
            Behavior on color { ColorAnimation { duration: root.reduceMotion ? 0 : 110 } }
        }
    }
}
