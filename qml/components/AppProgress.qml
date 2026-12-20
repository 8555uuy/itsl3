import QtQuick

Item {
    id: root
    property var palette
    property real value: 0
    property bool running: false

    implicitHeight: 4

    Rectangle {
        anchors.fill: parent
        radius: height / 2
        clip: true
        color: root.palette ? (root.palette.dark ? "#262b36" : "#e6e9ef") : "#e6e9ef"

        Rectangle {
            id: fill
            height: parent.height
            radius: parent.radius
            width: (root.running && root.value <= 0)
                   ? Math.max(parent.width * 0.28, 12)
                   : Math.max(parent.height, parent.width * Math.min(100, Math.max(0, root.value)) / 100)
            color: root.palette ? root.palette.accent : "#2f6bed"
            Behavior on width { NumberAnimation { duration: root.palette && root.palette.reduceMotion ? 0 : 190; easing.type: Easing.OutCubic } }

            NumberAnimation on x {
                id: slide
                running: root.running && root.value <= 0
                loops: Animation.Infinite
                from: -fill.width
                to: fill.parent.width
                duration: 1200
                easing.type: Easing.InOutQuad
                onRunningChanged: if (!running) fill.x = 0
            }
        }
    }
}
