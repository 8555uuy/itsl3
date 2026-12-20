import QtQuick

Item {
    id: root
    property var palette
    property bool checked: false
    signal toggled()

    implicitWidth: 36
    implicitHeight: 20

    Rectangle {
        anchors.fill: parent
        radius: 10
        color: root.checked
               ? (root.palette ? root.palette.accent : "#2f6bed")
               : (root.palette ? (root.palette.dark ? "#3a4150" : "#d5d9e0") : "#d5d9e0")
        Behavior on color { ColorAnimation { duration: root.palette && root.palette.reduceMotion ? 0 : 150 } }

        Rectangle {
            width: 14
            height: 14
            radius: 7
            y: 3
            x: root.checked ? parent.width - width - 3 : 3
            color: "#ffffff"
            antialiasing: true
            Behavior on x { NumberAnimation { duration: root.palette && root.palette.reduceMotion ? 0 : 150; easing.type: Easing.OutCubic } }
        }
    }

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: {
            root.checked = !root.checked
            root.toggled()
        }
    }
}
