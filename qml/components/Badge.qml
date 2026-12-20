import QtQuick

Rectangle {
    id: root
    property var palette
    property string text: ""
    property string tone: "neutral"
    property bool small: true

    function toneColors() {
        const p = root.palette
        if (!p) return { bg: "#f2f4f7", fg: "#5b6472" }
        switch (root.tone) {
        case "accent": return { bg: p.accentSoft, fg: p.accentText }
        case "green": return { bg: p.dark ? Qt.alpha(p.success, 0.16) : "#e7f6ec", fg: p.dark ? "#5fd48a" : "#15803d" }
        case "amber": return { bg: p.dark ? Qt.alpha(p.warning, 0.16) : "#fdf2e3", fg: p.dark ? "#f3b45f" : "#b45309" }
        case "violet": return { bg: p.dark ? "rgba(139,124,246,0.18)" : "#efedfd", fg: p.dark ? "#b9b0ff" : "#6147d6" }
        case "teal": return { bg: p.dark ? Qt.alpha(p.success, 0.14) : "#e6f4f2", fg: p.dark ? "#6ecfc4" : "#0f766e" }
        case "danger": return { bg: p.dark ? Qt.alpha(p.danger, 0.16) : "#fdebec", fg: p.dark ? "#ff9094" : "#c92a2f" }
        default: return { bg: p.dark ? "#242932" : "#f0f2f6", fg: p.secondaryText }
        }
    }
    readonly property var tonePair: toneColors()

    visible: text.length > 0
    radius: 6
    implicitHeight: small ? 20 : 22
    implicitWidth: label.implicitWidth + (small ? 14 : 16)
    color: tonePair.bg

    Text {
        id: label
        anchors.centerIn: parent
        text: root.text
        color: root.tonePair.fg
        font.pixelSize: 12
        font.weight: Font.Medium
        verticalAlignment: Text.AlignVCenter
    }
}
