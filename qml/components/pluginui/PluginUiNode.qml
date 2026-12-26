import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../"

// 声明式组件树白名单节点渲染器：支持递归布局、按 key 定向补丁更新与高性能日志追加。
// 只解释 JSON 属性树，不执行任何来自插件的动态 QML 代码。
// 子节点通过 Loader(source) 动态加载本组件 URL，避免 Qt 6.4 编译期静态自引用循环报错。
Item {
    id: root

    property var palette
    property var nodeData: ({})
    property var viewRoot: null

    readonly property string ntype: (nodeData && nodeData.type) ? String(nodeData.type) : "text"
    readonly property string nodeKey: (nodeData && nodeData.key) ? String(nodeData.key) : ""
    readonly property var paletteColors: palette || ({})
    readonly property color cText: paletteColors.text || "#1b1f27"
    readonly property color cMuted: paletteColors.mutedText || "#8f97a5"
    readonly property color cAccent: paletteColors.accent || "#2f6bed"
    readonly property color cDanger: paletteColors.danger || "#c92a2f"
    readonly property color cSuccess: paletteColors.success || "#16a34a"
    readonly property color cField: paletteColors.field || "#f2f4f7"
    readonly property color cBorder: paletteColors.border || "#e8ebf0"

    property string registeredKey: ""

    visible: !nodeData || nodeData.visible === undefined || nodeData.visible !== false
    implicitHeight: (nodeData && Number(nodeData.height) > 0)
                    ? Number(nodeData.height)
                    : (contentLoader.item ? contentLoader.item.implicitHeight : 0)
    implicitWidth: contentLoader.item ? contentLoader.item.implicitWidth : 40
    Layout.preferredHeight: implicitHeight
    Layout.minimumHeight: implicitHeight
    Layout.fillHeight: false
    Layout.fillWidth: nodeData && nodeData.fillWidth !== undefined
                      ? Boolean(nodeData.fillWidth)
                      : (ntype === "column" || ntype === "row" || ntype === "card" || ntype === "callout"
                         || ntype === "progress" || ntype === "logView" || ntype === "input" || ntype === "textarea" || ntype === "divider")

    function fireCallback(field, args) {
        if (!viewRoot || !nodeData) return
        const cbId = nodeData[field]
        if (typeof cbId === "string" && cbId.length > 0)
            viewRoot.fireCallback(cbId, args || [])
    }

    function toneColor(tone) {
        switch (String(tone || "default")) {
        case "muted": return cMuted
        case "accent": return cAccent
        case "danger": return cDanger
        case "success": return cSuccess
        default: return cText
        }
    }

    function applyPatch(props) {
        if (!props) return
        const next = Object.assign({}, nodeData || {})
        for (const k in props) next[k] = props[k]
        nodeData = next
        if (props.lines !== undefined && contentLoader.item && contentLoader.item.resetLines)
            contentLoader.item.resetLines(props.lines)
    }

    function appendLogLine(line, maxLines) {
        if (contentLoader.item && contentLoader.item.appendLine)
            contentLoader.item.appendLine(line, maxLines || 2000)
    }

    function syncRegistration() {
        if (!viewRoot) return
        if (registeredKey !== nodeKey) {
            if (registeredKey.length > 0) viewRoot.unregisterRef(registeredKey, root)
            registeredKey = nodeKey
            if (registeredKey.length > 0) viewRoot.registerRef(registeredKey, root)
        }
    }

    onNodeKeyChanged: syncRegistration()
    onViewRootChanged: syncRegistration()
    Component.onCompleted: syncRegistration()
    Component.onDestruction: {
        if (viewRoot && registeredKey.length > 0) viewRoot.unregisterRef(registeredKey, root)
    }

    Loader {
        id: contentLoader
        width: root.width
        height: root.implicitHeight
        sourceComponent: {
            switch (root.ntype) {
            case "column": return colComp
            case "row": return rowComp
            case "card": return cardComp
            case "tabs": return tabsComp
            case "divider": return dividerComp
            case "spacer": return spacerComp
            case "badge": return badgeComp
            case "callout": return calloutComp
            case "button": return buttonComp
            case "input": return inputComp
            case "textarea": return textareaComp
            case "number": return numberComp
            case "select": return selectComp
            case "switch": return switchComp
            case "progress": return progressComp
            case "logView": return logViewComp
            default: return textComp
            }
        }
    }

    // 统一子节点 Loader：动态 URL 加载本组件并同步主题/数据
    Component {
        id: childLoaderComp
        Loader {
            id: slotLoader
            required property var modelData
            readonly property var nodeData: slotLoader.modelData

            source: Qt.resolvedUrl("PluginUiNode.qml")
            Layout.fillWidth: item ? item.Layout.fillWidth : true
            Layout.fillHeight: false
            Layout.preferredWidth: item ? (item.Layout.fillWidth ? 120 : item.implicitWidth) : 0
            Layout.minimumWidth: (item && !item.Layout.fillWidth) ? item.implicitWidth : 0
            Layout.preferredHeight: item ? item.implicitHeight : 0
            Layout.minimumHeight: item ? item.implicitHeight : 0
            width: item ? item.implicitWidth : 0
            height: item ? item.implicitHeight : 0

            onLoaded: applyProps()
            onNodeDataChanged: applyProps()

            function applyProps() {
                if (!item) return
                item.palette = root.palette
                item.viewRoot = root.viewRoot
                item.nodeData = slotLoader.nodeData
            }

            Connections {
                target: root
                function onNodeDataChanged() { slotLoader.applyProps() }
            }
        }
    }

    Component {
        id: colComp
        ColumnLayout {
            spacing: Number(root.nodeData.spacing !== undefined ? root.nodeData.spacing : 10)
            Repeater {
                model: root.nodeData.children || []
                delegate: childLoaderComp
            }
        }
    }

    Component {
        id: rowComp
        Row {
            spacing: Number(root.nodeData.spacing !== undefined ? root.nodeData.spacing : 10)
            Repeater {
                model: root.nodeData.children || []
                delegate: childLoaderComp
            }
        }
    }

    Component {
        id: cardComp
        Rectangle {
            implicitHeight: cardInner.implicitHeight + pad * 2
            radius: 12
            color: root.paletteColors.surface || "#ffffff"
            border.width: 1
            border.color: root.cBorder

            readonly property int pad: root.nodeData.padding !== undefined ? Number(root.nodeData.padding) : 14

            ColumnLayout {
                id: cardInner
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: parent.pad
                spacing: Number(root.nodeData.spacing !== undefined ? root.nodeData.spacing : 10)

                Text {
                    visible: (root.nodeData.title || "").length > 0
                    text: root.nodeData.title || ""
                    color: root.cText
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
                Repeater {
                    model: root.nodeData.children || []
                    delegate: childLoaderComp
                }
            }
        }
    }

    Component {
        id: tabsComp
        ColumnLayout {
            id: tabsLayout
            spacing: 10
            property int currentTab: 0

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: root.nodeData.items || []
                    delegate: AppButton {
                        required property var modelData
                        required property int index
                        palette: root.palette
                        compact: true
                        variant: index === tabsLayout.currentTab ? "primary" : "ghost"
                        text: modelData.title || ("页签 " + (index + 1))
                        onClicked: {
                            tabsLayout.currentTab = index
                            root.fireCallback("onChange", [index])
                        }
                    }
                }
                Item { Layout.fillWidth: true }
            }
            StackLayout {
                Layout.fillWidth: true
                currentIndex: tabsLayout.currentTab
                Repeater {
                    model: root.nodeData.children || []
                    delegate: childLoaderComp
                }
            }
        }
    }

    Component {
        id: dividerComp
        Rectangle { implicitHeight: 1; color: root.cBorder }
    }

    Component {
        id: spacerComp
        Item { implicitHeight: 6 }
    }

    Component {
        id: textComp
        Text {
            text: String(root.nodeData.text !== undefined ? root.nodeData.text : "")
            color: root.toneColor(root.nodeData.tone)
            font.pixelSize: Number(root.nodeData.size || 13)
            font.weight: root.nodeData.bold ? Font.DemiBold : Font.Normal
            wrapMode: root.nodeData.wrap !== false ? Text.Wrap : Text.NoWrap
            elide: root.nodeData.wrap !== false ? Text.ElideNone : Text.ElideRight
            textFormat: Text.PlainText
        }
    }

    Component {
        id: badgeComp
        Badge {
            palette: root.palette
            text: String(root.nodeData.text || "")
            tone: String(root.nodeData.tone || "neutral")
        }
    }

    Component {
        id: calloutComp
        Callout {
            palette: root.palette
            text: String(root.nodeData.text || "")
            icon: String(root.nodeData.icon || (root.nodeData.tone === "danger" ? "circleAlert" : "info"))
        }
    }

    Component {
        id: buttonComp
        AppButton {
            palette: root.palette
            text: String(root.nodeData.text || "")
            iconName: String(root.nodeData.icon || "")
            variant: {
                const v = String(root.nodeData.variant || "secondary")
                return (v === "primary" || v === "danger" || v === "ghost") ? v : "secondary"
            }
            compact: root.nodeData.compact === true
            enabled: root.nodeData.enabled === undefined || Boolean(root.nodeData.enabled)
            onClicked: root.fireCallback("onClick", [])
        }
    }

    Component {
        id: inputComp
        Field {
            id: fieldInput
            property string externalValue: String(root.nodeData.value !== undefined ? root.nodeData.value : "")
            palette: root.palette
            placeholderText: String(root.nodeData.placeholder || "")
            echoMode: root.nodeData.secret === true ? TextInput.Password : TextInput.Normal
            enabled: root.nodeData.enabled === undefined || Boolean(root.nodeData.enabled)
            text: externalValue
            onExternalValueChanged: { if (text !== externalValue) text = externalValue }
            onTextEdited: function(t) { if (root.nodeData.live === true) root.fireCallback("onChange", [t]) }
            onEditingFinished: { if (root.nodeData.live !== true || fieldInput.text !== externalValue) root.fireCallback("onChange", [fieldInput.text]) }
            onAccepted: root.fireCallback("onSubmit", [text])
        }
    }

    Component {
        id: textareaComp
        Rectangle {
            implicitHeight: Number(root.nodeData.height || 96)
            radius: 8
            color: root.cField
            border.width: 1
            border.color: inputArea.activeFocus ? root.cAccent : root.cBorder

            TextArea {
                id: inputArea
                property string externalValue: String(root.nodeData.value !== undefined ? root.nodeData.value : "")
                anchors.fill: parent
                anchors.margins: 4
                padding: 8
                text: externalValue
                placeholderText: String(root.nodeData.placeholder || "")
                color: root.cText
                font.pixelSize: 13
                wrapMode: TextArea.Wrap
                selectByMouse: true
                background: Item {}
                enabled: root.nodeData.enabled === undefined || Boolean(root.nodeData.enabled)
                onExternalValueChanged: { if (text !== externalValue) text = externalValue }
                onTextChanged: { if (root.nodeData.live === true && text !== externalValue) root.fireCallback("onChange", [text]) }
                onEditingFinished: root.fireCallback("onChange", [text])
            }
        }
    }

    Component {
        id: numberComp
        AppSpinBox {
            palette: root.palette
            from: Number(root.nodeData.min !== undefined ? root.nodeData.min : 0)
            to: Number(root.nodeData.max !== undefined ? root.nodeData.max : 999999)
            stepSize: Number(root.nodeData.step || 1)
            value: Number(root.nodeData.value || 0)
            enabled: root.nodeData.enabled === undefined || Boolean(root.nodeData.enabled)
            onValueModified: root.fireCallback("onChange", [value])
        }
    }

    Component {
        id: selectComp
        AppComboBox {
            id: combo
            readonly property var opts: root.nodeData.options || []
            function syncIndex() {
                const val = root.nodeData.value
                for (let i = 0; i < opts.length; ++i) {
                    const ov = (typeof opts[i] === "object" && opts[i] !== null) ? opts[i].value : opts[i]
                    if (String(ov) === String(val)) { currentIndex = i; return }
                }
                currentIndex = opts.length > 0 ? 0 : -1
            }
            palette: root.palette
            model: opts
            textRole: "label"
            enabled: root.nodeData.enabled === undefined || Boolean(root.nodeData.enabled)
            onOptsChanged: syncIndex()
            Component.onCompleted: syncIndex()
            Connections {
                target: root
                function onNodeDataChanged() { combo.syncIndex() }
            }
            onActivated: function(index) {
                const opt = opts[index]
                const val = (typeof opt === "object" && opt !== null) ? opt.value : opt
                root.fireCallback("onChange", [val])
            }
        }
    }

    Component {
        id: switchComp
        RowLayout {
            spacing: 10
            implicitHeight: 28
            Text {
                visible: (root.nodeData.label || "").length > 0
                text: root.nodeData.label || ""
                color: root.cText
                font.pixelSize: 13
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
            AppSwitch {
                palette: root.palette
                checked: root.nodeData.checked === true
                enabled: root.nodeData.enabled === undefined || Boolean(root.nodeData.enabled)
                onToggled: root.fireCallback("onChange", [checked])
            }
        }
    }

    Component {
        id: progressComp
        AppProgress {
            palette: root.palette
            value: Number(root.nodeData.value || 0)
            running: root.nodeData.running === true
        }
    }

    Component {
        id: logViewComp
        Rectangle {
            id: logBox
            implicitHeight: Number(root.nodeData.height || 320)
            radius: 10
            color: root.paletteColors.dark ? "#111318" : "#f6f7f9"
            border.width: 1
            border.color: root.cBorder
            clip: true

            property int maxLinesLimit: Number(root.nodeData.maxLines || 2000)

            function resetLines(lines) {
                logModel.clear()
                const arr = lines || []
                const start = Math.max(0, arr.length - maxLinesLimit)
                for (let i = start; i < arr.length; ++i) logModel.append({ lineText: String(arr[i]) })
                if (logModel.count > 0) logList.positionViewAtEnd()
            }

            function appendLine(line, maxLines) {
                const limit = maxLines > 0 ? maxLines : maxLinesLimit
                const wasAtEnd = logList.atYEnd
                logModel.append({ lineText: String(line) })
                while (logModel.count > limit) logModel.remove(0)
                if (wasAtEnd) logList.positionViewAtEnd()
            }

            Component.onCompleted: resetLines(root.nodeData.lines || [])

            ListModel { id: logModel }

            ListView {
                id: logList
                anchors.fill: parent
                anchors.margins: 10
                clip: true
                spacing: 2
                model: logModel
                delegate: Text {
                    required property string lineText
                    text: lineText
                    color: root.cText
                    font.family: root.paletteColors.monoFamily || "monospace"
                    font.pixelSize: 12
                    width: logList.width
                    wrapMode: Text.WrapAnywhere
                    textFormat: Text.PlainText
                }
            }
        }
    }
}
