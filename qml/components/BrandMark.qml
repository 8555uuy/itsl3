import QtQuick
import QtQuick.Shapes

// 品牌标志：六棱柱（正面六边形 + 偏移的背面形成棱柱厚度），内部一条斜杠 "/"
Item {
    id: root
    property color color: "#ffffff"
    property color cutColor: "#2f6bed"

    implicitWidth: 22
    implicitHeight: 22

    Shape {
        width: 32
        height: 32
        scale: Math.min(root.width, root.height) / 32
        transformOrigin: Item.TopLeft
        antialiasing: true

        // 棱柱背面（向右上偏移，形成厚度）
        ShapePath {
            fillColor: Qt.rgba(root.color.r, root.color.g, root.color.b, 0.42)
            strokeWidth: 0
            PathSvg { path: "M19.2 3.7 L27.9 8.7 L27.9 18.7 L19.2 23.7 L10.5 18.7 L10.5 8.7 Z" }
        }

        // 棱柱正面
        ShapePath {
            fillColor: root.color
            strokeWidth: 0
            PathSvg { path: "M15 6.5 L23.66 11.5 L23.66 21.5 L15 26.5 L6.34 21.5 L6.34 11.5 Z" }
        }

        // 正面的斜杠
        ShapePath {
            fillColor: "transparent"
            strokeColor: root.cutColor
            strokeWidth: 3.3
            capStyle: ShapePath.RoundCap
            PathSvg { path: "M18.8 11.4 L11.2 21.6" }
        }
    }
}
