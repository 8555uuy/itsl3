import QtQuick
import QtQuick.Controls

Button {
    id: root
    property var palette
    property string iconName: ""
    property bool selected: false

    readonly property bool reduceMotion: palette ? palette.reduceMotion : false
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    leftPadding: 10
    rightPadding: 10
    topPadding: 0
    bottomPadding: 0
    implicitHeight: 38
    implicitWidth: parent ? parent.width : 160

    contentItem: Item {
        implicitHeight: 38
        Row {
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: parent.left
            anchors.leftMargin: 10
            spacing: 10
            Icon {
                name: root.iconName
                size: 18
                weight: root.selected ? 2.2 : 1.9
                color: root.selected
                       ? (root.palette ? root.palette.accentText : "#2f6bed")
                       : (root.palette ? root.palette.secondaryText : "#5b6472")
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                text: root.text
                color: root.selected
                       ? (root.palette ? root.palette.accentText : "#2f6bed")
                       : (root.palette ? root.palette.text : "#1b1f27")
                font.pixelSize: 14
                font.weight: root.selected ? Font.DemiBold : Font.Normal
                verticalAlignment: Text.AlignVCenter
            }
        }
    }

    background: Item {
        Rectangle {
            anchors.fill: parent
            radius: 9
            color: root.selected
                   ? (root.palette ? root.palette.accentSoft : "#eaf1ff")
                   : ((root.hovered || root.activeFocus)
                      ? (root.palette ? root.palette.hover : "#e9ecf1")
                      : "transparent")
            Behavior on color { ColorAnimation { duration: root.reduceMotion ? 0 : 110 } }
        }
        // 选中态左侧短竖条
        Rectangle {
            visible: root.selected
            width: 3
            height: 16
            radius: 1.5
            color: root.palette ? root.palette.accent : "#2f6bed"
            anchors.left: parent.left
            anchors.leftMargin: 2
            anchors.verticalCenter: parent.verticalCenter
        }
    }
}
