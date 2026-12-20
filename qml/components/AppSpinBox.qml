import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    property var palette
    property int from: 0
    property int to: 100
    property int stepSize: 1
    property int value: 0
    property bool editable: true
    signal valueModified()

    implicitWidth: 136
    implicitHeight: 36

    function apply(candidate) {
        const next = Math.max(from, Math.min(to, candidate))
        if (next === value) return
        value = next
        valueModified()
    }

    Rectangle {
        anchors.fill: parent
        radius: 8
        color: root.palette ? root.palette.field : "#f2f4f7"
        border.width: 1
        border.color: input.activeFocus
                      ? (root.palette ? root.palette.accent : "#2f6bed")
                      : "transparent"
    }

    RowLayout {
        Layout.maximumWidth: 100000
        anchors.fill: parent
        anchors.leftMargin: 3
        anchors.rightMargin: 3
        spacing: 0

        Rectangle {
            Layout.preferredWidth: 26
            Layout.preferredHeight: 26
            Layout.alignment: Qt.AlignVCenter
            radius: 6
            color: minusHover.hovered ? (root.palette ? root.palette.hover : "#e9ecf1") : "transparent"
            Icon {
                anchors.centerIn: parent
                name: "minus"
                size: 13
                color: root.palette ? root.palette.secondaryText : "#5b6472"
            }
            HoverHandler { id: minusHover }
            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.apply(root.value - root.stepSize) }
        }

        TextInput {
            id: input
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignCenter
            horizontalAlignment: TextInput.AlignHCenter
            verticalAlignment: TextInput.AlignVCenter
            text: root.value
            color: root.palette ? root.palette.text : "#1b1f27"
            font.pixelSize: 14
            font.weight: Font.DemiBold
            readOnly: !root.editable
            selectByMouse: true
            selectionColor: root.palette ? Qt.alpha(root.palette.accent, 0.25) : "#99c"
            validator: IntValidator { bottom: root.from; top: root.to }
            onActiveFocusChanged: if (activeFocus) input.selectAll()
            onEditingFinished: {
                const parsed = parseInt(input.text, 10)
                if (!isNaN(parsed)) root.apply(parsed)
                input.text = root.value
            }
            Connections {
                target: root
                function onValueChanged() { input.text = root.value }
            }
        }

        Rectangle {
            Layout.preferredWidth: 26
            Layout.preferredHeight: 26
            Layout.alignment: Qt.AlignVCenter
            radius: 6
            color: plusHover.hovered ? (root.palette ? root.palette.hover : "#e9ecf1") : "transparent"
            Icon {
                anchors.centerIn: parent
                name: "plus"
                size: 13
                color: root.palette ? root.palette.secondaryText : "#5b6472"
            }
            HoverHandler { id: plusHover }
            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.apply(root.value + root.stepSize) }
        }
    }
}
