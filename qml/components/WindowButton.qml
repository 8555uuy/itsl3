import QtQuick

// 无边框窗口的自绘标题栏按钮（最小化 / 最大化 / 关闭）
Item {
    id: root
    property var palette: null
    property string iconName: "minus"
    property bool danger: false
    signal clicked()

    implicitWidth: 36
    implicitHeight: 30
    opacity: enabled ? 1 : 0.4

    readonly property bool hot: area.containsMouse && root.enabled

    Rectangle {
        anchors.fill: parent
        radius: 8
        color: {
            if (!root.palette || !root.enabled) return "transparent"
            if (root.danger) {
                if (area.pressed && root.hot) return "#c9343a"
                if (root.hot) return "#e5484d"
                return "transparent"
            }
            if (area.pressed && root.hot) return Qt.alpha(root.palette.accent, 0.22)
            if (root.hot) return root.palette.hover
            return "transparent"
        }
        Behavior on color { ColorAnimation { duration: 100 } }
    }

    Icon {
        anchors.centerIn: parent
        name: root.iconName
        size: root.iconName === "close" ? 15 : 14
        weight: 1.8
        color: !root.palette ? "#222222"
             : (root.danger && root.hot ? "#ffffff"
             : (root.hot ? root.palette.text : root.palette.secondaryText))
        scale: area.pressed ? 0.86 : 1
        Behavior on scale { NumberAnimation { duration: 90 } }
        Behavior on color { ColorAnimation { duration: 100 } }
    }

    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
