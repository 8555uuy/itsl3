import QtQuick
import QtQuick.Controls

// 承载一个声明式视图（按 handle 从 PluginUiHub 拉取组件树并响应定向更新信号）
Item {
    id: root

    property var palette
    property var uiHub
    property string handle: ""
    property var rootData: ({})
    property var refs: ({})

    function refreshTree() {
        rootData = (uiHub && handle.length > 0) ? uiHub.viewTree(handle) : ({})
    }

    function registerRef(key, node) {
        refs[key] = node
    }

    function unregisterRef(key, node) {
        if (!node || refs[key] === node)
            delete refs[key]
    }

    function fireCallback(cbId, args) {
        if (uiHub && handle.length > 0 && cbId)
            uiHub.triggerEvent(handle, cbId, args || [])
    }

    onHandleChanged: {
        refs = ({})
        refreshTree()
    }
    Component.onCompleted: refreshTree()

    Connections {
        target: root.uiHub
        ignoreUnknownSignals: true

        function onViewTreeChanged(changedHandle) {
            if (changedHandle === root.handle) root.refreshTree()
        }
        function onNodePatched(changedHandle, key, props) {
            if (changedHandle !== root.handle) return
            const target = root.refs[key]
            if (target) target.applyPatch(props)
        }
        function onLogAppended(changedHandle, key, line, maxLines) {
            if (changedHandle !== root.handle) return
            const target = root.refs[key]
            if (target) target.appendLogLine(line, maxLines)
        }
    }

    ScrollView {
        id: pageScroll
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

        PluginUiNode {
            width: pageScroll.availableWidth
            palette: root.palette
            viewRoot: root
            nodeData: root.rootData
        }
    }

    Text {
        visible: !root.rootData || !root.rootData.type
        anchors.centerIn: parent
        text: "视图加载中…"
        color: root.palette ? root.palette.mutedText : "#888888"
        font.pixelSize: 13
    }
}
