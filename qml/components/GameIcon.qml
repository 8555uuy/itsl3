import QtQuick

// 游戏图标：直接使用 PCL2 的草方块图标资源（Images/Blocks/Grass.png）
Item {
    id: root
    property real size: 24

    implicitWidth: size
    implicitHeight: size

    Image {
        anchors.fill: parent
        source: "qrc:/assets/blocks/grass.png"
        sourceSize.width: 64
        sourceSize.height: 64
        fillMode: Image.PreserveAspectFit
        smooth: true
        mipmap: true
    }
}
