import QtQuick

// 圆形账号头像：显示 Backend 从皮肤站下载并裁剪好的本地缓存图，无头像时回退首字母
Item {
    id: root
    property var palette
    property string name: ""
    property string avatarFile: ""
    property int size: 22
    property color background: palette ? palette.accentSoft : "#eaf1ff"

    implicitWidth: size
    implicitHeight: size

    readonly property bool hasAvatar: avatarFile.length > 0 && portrait.status === Image.Ready

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: root.background
    }

    Image {
        id: portrait
        anchors.fill: parent
        visible: root.hasAvatar
        asynchronous: true
        cache: false
        source: root.avatarFile
        sourceSize.width: Math.max(96, root.size * 2)
        sourceSize.height: Math.max(96, root.size * 2)
        fillMode: Image.PreserveAspectFit
    }

    Text {
        anchors.centerIn: parent
        visible: !root.hasAvatar
        text: (root.name || "?").slice(0, 1).toUpperCase()
        color: root.palette ? root.palette.accentText : "#2f6bed"
        font.pixelSize: Math.max(10, Math.round(root.size * 0.42))
        font.weight: Font.Bold
    }
}
