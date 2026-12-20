import QtQuick
import QtQuick.Controls

Pane {
    id: root
    property var palette
    property int radius: 12
    property bool tinted: false
    property bool flat: false
    padding: 16

    background: Item {
        // 两层向下偏移的柔和阴影 + 1px 发丝描边，保证白卡在浅灰底上边界清晰
        Rectangle {
            visible: !root.flat
            anchors.fill: parent
            anchors.topMargin: 2
            anchors.bottomMargin: -5
            anchors.leftMargin: -1
            anchors.rightMargin: -1
            radius: root.radius + 3
            color: root.palette && root.palette.dark ? Qt.rgba(0, 0, 0, 0.30)
                                                     : Qt.rgba(0.09, 0.12, 0.20, 0.034)
        }
        Rectangle {
            visible: !root.flat
            anchors.fill: parent
            anchors.topMargin: 1
            anchors.bottomMargin: -2
            radius: root.radius + 1
            color: root.palette && root.palette.dark ? Qt.rgba(0, 0, 0, 0.24)
                                                     : Qt.rgba(0.09, 0.12, 0.20, 0.04)
        }
        Rectangle {
            anchors.fill: parent
            radius: root.radius
            color: root.palette
                   ? (root.tinted
                      ? root.palette.blend(root.palette.surface, root.palette.accent, root.palette.dark ? 0.08 : 0.025)
                      : root.palette.surface)
                   : "#ffffff"
            border.width: 1
            border.color: root.palette ? root.palette.border : "#e6e9ef"
        }
    }
}
