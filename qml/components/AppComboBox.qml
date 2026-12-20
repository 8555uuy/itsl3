import QtQuick
import QtQuick.Controls

ComboBox {
    id: control
    property var palette

    readonly property bool reduceMotion: palette ? palette.reduceMotion : false
    implicitHeight: 36
    implicitWidth: 180
    hoverEnabled: true
    leftPadding: 12
    rightPadding: 30
    topPadding: 0
    bottomPadding: 0

    background: Rectangle {
        radius: 8
        color: !control.enabled
               ? (control.palette ? control.palette.field : "#f2f4f7")
               : (control.popup.visible
                  ? (control.palette ? control.palette.surface : "#ffffff")
                  : (control.hovered
                     ? (control.palette ? control.palette.hover : "#e9ecf1")
                     : (control.palette ? control.palette.field : "#f2f4f7")))
        border.width: 1
        border.color: control.popup.visible || control.activeFocus
                      ? (control.palette ? control.palette.accent : "#2f6bed")
                      : "transparent"
        Behavior on color { ColorAnimation { duration: control.reduceMotion ? 0 : 110 } }
        Behavior on border.color { ColorAnimation { duration: control.reduceMotion ? 0 : 110 } }
    }

    contentItem: Text {
        text: control.displayText
        color: control.enabled
               ? (control.palette ? control.palette.text : "#1b1f27")
               : (control.palette ? control.palette.mutedText : "#8f97a5")
        font.pixelSize: 14
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    indicator: Icon {
        name: "chevronDown"
        size: 15
        color: control.palette ? control.palette.mutedText : "#8f97a5"
        x: control.width - width - 11
        y: control.topPadding + (control.availableHeight - height) / 2
        rotation: control.popup.visible ? 180 : 0
        Behavior on rotation { NumberAnimation { duration: control.reduceMotion ? 0 : 140; easing.type: Easing.OutCubic } }
    }

    delegate: ItemDelegate {
        id: del
        required property var modelData
        required property int index
        width: control.width - 8
        height: 32
        highlighted: control.highlightedIndex === index
        hoverEnabled: true
        contentItem: Text {
            text: (typeof modelData === "object" && modelData !== null)
                  ? (control.textRole ? modelData[control.textRole] : modelData.text)
                  : modelData
            color: control.palette ? (highlighted ? control.palette.accentText : control.palette.text) : "#1b1f27"
            font.pixelSize: 14
            font.weight: highlighted ? Font.Medium : Font.Normal
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: 6
            color: highlighted ? (control.palette ? control.palette.accentSoft : "#eaf1ff") : "transparent"
        }
    }

    popup: Popup {
        y: control.height + 4
        width: control.width
        implicitHeight: Math.min(contentItem.implicitHeight + 8, 300)
        padding: 4
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: control.popup.visible ? control.delegateModel : null
            currentIndex: control.highlightedIndex
            spacing: 1
            ScrollIndicator.vertical: ScrollIndicator { }
        }
        background: Rectangle {
            radius: 10
            color: control.palette ? control.palette.surface : "#ffffff"
            border.width: 1
            border.color: control.palette ? control.palette.border : "#e8ebf0"
        }
    }
}
