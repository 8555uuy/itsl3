import QtQuick
import QtQuick.Controls

Item {
    id: root
    property var palette
    property string icon: ""
    property alias text: input.text
    property alias placeholderText: input.placeholderText
    property alias echoMode: input.echoMode
    readonly property bool focused: input.activeFocus
    signal accepted()
    signal editingFinished()
    signal textEdited(string newText)

    implicitHeight: 36
    implicitWidth: 200

    Rectangle {
        anchors.fill: parent
        radius: 8
        color: input.activeFocus
               ? (root.palette ? root.palette.surface : "#ffffff")
               : (hover.hovered
                  ? (root.palette ? root.palette.hover : "#e9ecf1")
                  : (root.palette ? root.palette.field : "#f2f4f7"))
        border.width: 1
        border.color: input.activeFocus
                      ? (root.palette ? root.palette.accent : "#2f6bed")
                      : "transparent"
        Behavior on color { ColorAnimation { duration: root.palette && root.palette.reduceMotion ? 0 : 110 } }
        Behavior on border.color { ColorAnimation { duration: root.palette && root.palette.reduceMotion ? 0 : 110 } }
    }

    HoverHandler { id: hover }

    Icon {
        visible: root.icon.length > 0
        name: root.icon
        size: 15
        color: root.palette ? root.palette.mutedText : "#8f97a5"
        anchors.left: parent.left
        anchors.leftMargin: 11
        anchors.verticalCenter: parent.verticalCenter
    }

    TextField {
        id: input
        anchors.fill: parent
        leftPadding: root.icon.length > 0 ? 33 : 12
        rightPadding: 12
        topPadding: 0
        bottomPadding: 0
        verticalAlignment: TextInput.AlignVCenter
        color: root.palette ? root.palette.text : "#1b1f27"
        placeholderTextColor: root.palette ? root.palette.mutedText : "#8f97a5"
        selectionColor: root.palette ? Qt.alpha(root.palette.accent, 0.25) : "#99c"
        selectedTextColor: root.palette ? root.palette.text : "#000000"
        font.pixelSize: 14
        selectByMouse: true
        background: Item { }
        onAccepted: root.accepted()
        onEditingFinished: root.editingFinished()
        onTextEdited: root.textEdited(text)
    }
}
