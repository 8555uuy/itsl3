import QtQuick
import QtQuick.Layouts

Rectangle {
    id: root
    property var palette
    property string icon: "info"
    property string text: ""

    radius: 9
    color: palette ? (palette.dark ? palette.surfaceAlt : "#f5f6f9") : "#f5f6f9"
    border.width: 0
    implicitHeight: content.implicitHeight + 20

    RowLayout {
        Layout.maximumWidth: 100000
        id: content
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 10
        spacing: 9

        Icon {
            name: root.icon
            size: 15
            color: root.palette ? root.palette.mutedText : "#8f97a5"
            Layout.alignment: Qt.AlignTop
            Layout.topMargin: 1
        }
        Text {
            text: root.text
            color: root.palette ? root.palette.secondaryText : "#5b6472"
            font.pixelSize: 13
            lineHeight: 1.4
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
    }
}
