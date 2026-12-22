import QtQuick

// 关闭窗口时的“玻璃碎裂”动画：
// 1. 由 C++ 抓取窗口快照，以关闭按钮为撞击点生成放射状裂纹，切成三角碎片并预渲染成贴图
// 2. 碎片先停在原位（亮起切边裂纹），随后按抛物线四散、旋转、淡出
// 3. 动画期间隐藏原界面，碎片缝隙露出真实桌面；结束后通知外部关闭窗口
Item {
    id: root
    visible: false
    property var appWindow: null
    property Item hideTarget: null
    property point impact: Qt.point(0, 0)
    property bool busy: false
    property real elapsed: 0
    property var shards: []
    property real gravity: 1900

    readonly property real totalTime: 1.16

    signal finished()

    Repeater {
        id: shardRepeater
        model: root.shards
        delegate: Image {
            id: shard
            required property var modelData
            required property int index

            // 本碎片起飞后的局部时间（延迟未到前停在原位）
            readonly property real t: {
                const v = root.elapsed - modelData.delay
                return v > 0 ? v : 0
            }
            readonly property real fade: {
                const v = 1 - (t - 0.64) / 0.4
                return v > 1 ? 1 : (v < 0 ? 0 : v)
            }

            source: modelData.url
            x: modelData.bx + modelData.vx * t
            y: modelData.by + modelData.vy * t + 0.5 * root.gravity * t * t
            width: modelData.bw
            height: modelData.bh
            rotation: modelData.spin * t
            transformOrigin: Item.Center
            opacity: fade
            cache: false
            smooth: true
            mipmap: true
        }
    }

    // 撞击点的白色闪光，很快淡出
    Image {
        id: glow
        source: "image://shatter/glow"
        width: 460
        height: 460
        x: root.impact.x - width / 2
        y: root.impact.y - height / 2
        opacity: 0
        visible: opacity > 0
        cache: false
        smooth: true
    }

    // 动画期间吞掉所有输入，避免误触背后的界面
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.AllButtons
        onWheel: function(wheel) { wheel.accepted = true }
    }

    // 裂纹亮起后停顿一小会儿再开始飞散（计时从暂停结束才开始，首帧渲染较慢也不吃停顿）
    Timer {
        id: holdTimer
        interval: 120
        onTriggered: anim.restart()
    }

    NumberAnimation {
        id: anim
        target: root
        property: "elapsed"
        from: 0
        to: root.totalTime
        duration: root.totalTime * 1000
        easing.type: Easing.Linear
        onFinished: {
            root.busy = false
            root.finished()
        }
    }

    NumberAnimation {
        id: glowAnim
        target: glow
        property: "opacity"
        from: 0.95
        to: 0
        duration: 300
        easing.type: Easing.OutQuad
    }

    function play(origin) {
        if (busy) return
        busy = true
        impact = origin
        elapsed = 0
        shards = []
        glow.opacity = 0
        anim.stop()
        holdTimer.stop()
        const list = appWindow ? glassShatter.prepare(appWindow, origin.x, origin.y) : []
        if (!list || list.length === 0) {
            busy = false
            finished()
            return
        }
        shards = list
        visible = true
        // 隐藏原界面，只留碎片快照，让缝隙透出真实桌面
        if (hideTarget) hideTarget.visible = false
        glowAnim.restart()
        holdTimer.restart()
    }
}
