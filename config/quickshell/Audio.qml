// PipeWire audio control widget + mixer popover (native Quickshell.Services.Pipewire).
import QtQuick
import Quickshell
import Quickshell.Services.Pipewire
import Quickshell.X11
import "theme.js" as Theme

Item {
    id: root

    signal toggleRequested()
    signal closeRequested()

    property var theme: Theme
    property string fontFamily: theme.fontFamily
    property bool open: false

    readonly property int popupWidth: 340
    readonly property int maxBodyHeight: 420
    readonly property real maxVolume: 1.5
    readonly property real scrollStep: 0.05

    readonly property var allNodes: Pipewire.nodes.values || []
    readonly property var defaultSink: Pipewire.defaultAudioSink
    readonly property var defaultSource: Pipewire.defaultAudioSource

    readonly property var sinks: {
        const out = []
        for (let i = 0; i < root.allNodes.length; ++i) {
            const n = root.allNodes[i]
            if (n && n.audio && !n.isStream && n.isSink && (n.type & PwNodeType.Audio) !== 0)
                out.push(n)
        }
        return out
    }
    readonly property var sources: {
        const out = []
        for (let i = 0; i < root.allNodes.length; ++i) {
            const n = root.allNodes[i]
            if (!n || !n.audio || n.isStream)
                continue
            if ((n.type & PwNodeType.Audio) !== 0 && (n.type & PwNodeType.Source) !== 0)
                out.push(n)
        }
        return out
    }
    readonly property var streams: {
        const out = []
        for (let i = 0; i < root.allNodes.length; ++i) {
            const n = root.allNodes[i]
            if (!n || !n.audio || !n.isStream)
                continue
            if ((n.type & PwNodeType.Audio) !== 0)
                out.push(n)
        }
        return out
    }
    readonly property var trackedNodes: {
        const list = []
        if (root.defaultSink)
            list.push(root.defaultSink)
        if (root.defaultSource)
            list.push(root.defaultSource)
        for (let i = 0; i < root.sinks.length; ++i)
            if (list.indexOf(root.sinks[i]) === -1)
                list.push(root.sinks[i])
        for (let i = 0; i < root.sources.length; ++i)
            if (list.indexOf(root.sources[i]) === -1)
                list.push(root.sources[i])
        for (let i = 0; i < root.streams.length; ++i)
            if (list.indexOf(root.streams[i]) === -1)
                list.push(root.streams[i])
        return list
    }

    readonly property real sinkVolume: root.nodeVolume(root.defaultSink)
    readonly property bool sinkMuted: root.nodeMuted(root.defaultSink)
    readonly property int sinkPercent: Math.round(root.sinkVolume * 100)
    readonly property string volumeGlyph: {
        if (!root.defaultSink || root.sinkMuted || root.sinkPercent <= 0)
            return "M"
        if (root.sinkPercent < 34)
            return "·"
        if (root.sinkPercent < 67)
            return ")"
        return "))"
    }

    // Required for Pipewire node volume/mute properties to bind and stay live.
    PwObjectTracker {
        objects: root.trackedNodes
    }

    implicitWidth: triggerRow.implicitWidth + 12
    implicitHeight: 24

    Rectangle {
        anchors.fill: parent
        radius: 4
        color: root.open || triggerMouse.containsMouse ? root.theme.divider : "transparent"

        Row {
            id: triggerRow

            anchors.centerIn: parent
            spacing: 4

            // Minimal geometric speaker icon + level waves (safe in every font).
            Item {
                width: 14
                height: 14
                anchors.verticalCenter: parent.verticalCenter

                Rectangle {
                    x: 1
                    y: 4
                    width: 3
                    height: 6
                    radius: 1
                    color: root.sinkMuted || !root.defaultSink ? root.theme.muted : root.theme.text
                }
                Rectangle {
                    x: 4
                    y: 2
                    width: 3
                    height: 10
                    radius: 1
                    color: root.sinkMuted || !root.defaultSink ? root.theme.muted : root.theme.text
                }
                Text {
                    x: 8
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.volumeGlyph
                    textFormat: Text.PlainText
                    color: root.sinkMuted ? root.theme.accent
                            : !root.defaultSink ? root.theme.muted : root.theme.text
                    font.family: root.fontFamily
                    font.pixelSize: Math.max(9, root.theme.fontSize - 3)
                    font.bold: true
                }
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: !root.defaultSink ? "--" : root.sinkMuted ? "mute" : root.sinkPercent + "%"
                textFormat: Text.PlainText
                color: root.sinkMuted ? root.theme.accent
                        : !root.defaultSink ? root.theme.muted : root.theme.text
                font.family: root.fontFamily
                font.pixelSize: root.theme.fontSize
            }
        }

        MouseArea {
            id: triggerMouse

            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.MiddleButton
            cursorShape: Qt.PointingHandCursor
            onClicked: (mouse) => {
                if (mouse.button === Qt.MiddleButton)
                    root.toggleMute(root.defaultSink)
                else
                    root.toggleRequested()
            }
            onWheel: (wheel) => {
                if (!root.defaultSink || !root.defaultSink.audio)
                    return
                const dir = wheel.angleDelta.y > 0 ? 1 : wheel.angleDelta.y < 0 ? -1 : 0
                if (dir === 0)
                    return
                // Scroll wheel caps at 100% to avoid accidental gain boost.
                const next = Math.max(0, Math.min(1.0, root.sinkVolume + dir * root.scrollStep))
                root.setVolume(root.defaultSink, next)
            }
        }
    }

    component VolumeSlider: Item {
        id: slider

        property real value: 0
        property real maximumValue: root.maxVolume
        property bool muted: false
        property bool enabledControl: true
        signal moved(real newValue)

        implicitHeight: 16
        readonly property real ratio: slider.maximumValue > 0
            ? Math.max(0, Math.min(1, slider.value / slider.maximumValue)) : 0
        readonly property real unityRatio: slider.maximumValue > 1.0
            ? 1.0 / slider.maximumValue : -1

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            height: 4
            radius: 2
            color: root.theme.divider

            Rectangle {
                width: parent.width * slider.ratio
                height: parent.height
                radius: 2
                color: !slider.enabledControl || slider.muted ? root.theme.muted : root.theme.accent
                opacity: slider.muted ? 0.45 : 1.0
            }

            // 100% reference tick when boost range (>100%) is enabled.
            Rectangle {
                visible: slider.unityRatio > 0 && slider.unityRatio < 1
                x: parent.width * slider.unityRatio - 1
                y: -2
                width: 1
                height: parent.height + 4
                color: root.theme.text
                opacity: 0.45
            }
        }

        Rectangle {
            width: 10
            height: 10
            radius: 5
            x: Math.max(0, Math.min(parent.width - width,
                    parent.width * slider.ratio - width / 2))
            anchors.verticalCenter: parent.verticalCenter
            color: slider.muted ? root.theme.muted : root.theme.text
            opacity: slider.enabledControl ? 1.0 : 0.4
        }

        MouseArea {
            anchors.fill: parent
            enabled: slider.enabledControl
            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor

            function valueAt(mx) {
                const clamped = Math.max(0, Math.min(1, mx / Math.max(1, width)))
                return clamped * slider.maximumValue
            }

            onPressed: (mouse) => slider.moved(valueAt(mouse.x))
            onPositionChanged: (mouse) => {
                if (pressed)
                    slider.moved(valueAt(mouse.x))
            }
            onWheel: (wheel) => {
                const dir = wheel.angleDelta.y > 0 ? 1 : wheel.angleDelta.y < 0 ? -1 : 0
                if (dir === 0)
                    return
                slider.moved(Math.max(0, Math.min(slider.maximumValue,
                        slider.value + dir * root.scrollStep)))
            }
        }
    }

    component MuteButton: Rectangle {
        id: muteBtn

        property bool muted: false
        property bool enabledControl: true
        signal toggled()

        width: 26
        height: 22
        radius: 4
        color: muteBtn.muted ? root.theme.accent
                : muteMouse.containsMouse && muteBtn.enabledControl ? root.theme.divider : "transparent"
        border.width: 1
        border.color: muteBtn.muted ? root.theme.accent : root.theme.divider
        opacity: muteBtn.enabledControl ? 1.0 : 0.4

        Text {
            anchors.centerIn: parent
            text: "M"
            textFormat: Text.PlainText
            color: muteBtn.muted ? root.theme.accentText : root.theme.muted
            font.family: root.fontFamily
            font.pixelSize: Math.max(10, root.theme.fontSize - 2)
            font.bold: muteBtn.muted
        }

        MouseArea {
            id: muteMouse
            anchors.fill: parent
            enabled: muteBtn.enabledControl
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: muteBtn.toggled()
        }
    }

    XPanelWindow {
        id: popupWindow

        anchors {
            top: true
            right: true
        }
        margins {
            top: (root.theme.barHeight || 30) + 8
            right: 12
        }
        implicitWidth: root.popupWidth
        implicitHeight: Math.max(1, card.implicitHeight)
        visible: root.open
        color: root.theme.background
        aboveWindows: true
        focusable: false
        exclusionMode: ExclusionMode.Ignore

        Rectangle {
            id: card

            width: root.popupWidth
            implicitHeight: Math.min(root.maxBodyHeight + 48, headerRow.implicitHeight + bodyCol.implicitHeight + 36)
            radius: 8
            color: root.theme.background
            border.width: 1
            border.color: root.theme.divider

            Column {
                anchors {
                    fill: parent
                    margins: 12
                }
                spacing: 10

                // Header.
                Row {
                    id: headerRow
                    width: parent.width
                    spacing: 6

                    Text {
                        width: parent.width - 26
                        anchors.verticalCenter: parent.verticalCenter
                        text: "Audio"
                        textFormat: Text.PlainText
                        color: root.theme.text
                        font.family: root.fontFamily
                        font.pixelSize: root.theme.titleSize
                        font.bold: true
                        elide: Text.ElideRight
                    }

                    Rectangle {
                        width: 20
                        height: 20
                        radius: 4
                        color: closeMouse.containsMouse ? root.theme.divider : "transparent"
                        border.width: 1
                        border.color: root.theme.divider

                        Text {
                            anchors.centerIn: parent
                            text: "x"
                            textFormat: Text.PlainText
                            color: root.theme.muted
                            font.family: root.fontFamily
                            font.pixelSize: root.theme.fontSize
                            font.bold: true
                        }

                        MouseArea {
                            id: closeMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.closeRequested()
                        }
                    }
                }

                Flickable {
                    width: parent.width
                    height: Math.min(root.maxBodyHeight, bodyCol.implicitHeight)
                    contentWidth: width
                    contentHeight: bodyCol.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds

                    Column {
                        id: bodyCol
                        width: parent.width
                        spacing: 12

                        Text {
                            width: parent.width
                            visible: !Pipewire.ready
                            text: "Connecting to PipeWire..."
                            textFormat: Text.PlainText
                            color: root.theme.muted
                            font.family: root.fontFamily
                            font.pixelSize: root.theme.fontSize
                        }

                        // Output master + sink switcher.
                        Column {
                            width: parent.width
                            spacing: 6
                            visible: Pipewire.ready

                            Text {
                                text: "Output"
                                textFormat: Text.PlainText
                                color: root.theme.muted
                                font.family: root.fontFamily
                                font.pixelSize: Math.max(10, root.theme.fontSize - 1)
                                font.bold: true
                            }

                            Row {
                                width: parent.width
                                spacing: 8

                                MuteButton {
                                    anchors.verticalCenter: parent.verticalCenter
                                    muted: root.sinkMuted
                                    enabledControl: root.defaultSink !== null
                                    onToggled: root.toggleMute(root.defaultSink)
                                }

                                VolumeSlider {
                                    width: parent.width - 78
                                    anchors.verticalCenter: parent.verticalCenter
                                    value: root.sinkVolume
                                    maximumValue: 1.0
                                    muted: root.sinkMuted
                                    enabledControl: root.defaultSink !== null
                                    onMoved: (v) => root.setVolume(root.defaultSink, v)
                                }

                                Text {
                                    width: 36
                                    anchors.verticalCenter: parent.verticalCenter
                                    horizontalAlignment: Text.AlignRight
                                    text: root.defaultSink ? root.sinkPercent + "%" : "--"
                                    textFormat: Text.PlainText
                                    color: root.sinkMuted ? root.theme.accent : root.theme.text
                                    font.family: root.fontFamily
                                    font.pixelSize: Math.max(10, root.theme.fontSize - 1)
                                }
                            }

                            Column {
                                width: parent.width
                                spacing: 3
                                visible: root.sinks.length > 0

                                Repeater {
                                    model: root.sinks

                                    delegate: Rectangle {
                                        id: sinkItem
                                        required property var modelData
                                        readonly property bool isDefault:
                                            root.defaultSink !== null && sinkItem.modelData.id === root.defaultSink.id

                                        width: parent.width
                                        height: 24
                                        radius: 4
                                        color: sinkItem.isDefault ? root.theme.divider
                                                : sinkMouse.containsMouse ? root.theme.divider : "transparent"
                                        border.width: sinkItem.isDefault ? 1 : 0
                                        border.color: root.theme.accent

                                        Text {
                                            anchors {
                                                fill: parent
                                                leftMargin: 8
                                                rightMargin: 8
                                            }
                                            verticalAlignment: Text.AlignVCenter
                                            text: (sinkItem.isDefault ? "* " : "  ") + root.nodeLabel(sinkItem.modelData, false)
                                            textFormat: Text.PlainText
                                            color: sinkItem.isDefault ? root.theme.text : root.theme.muted
                                            font.family: root.fontFamily
                                            font.pixelSize: Math.max(10, root.theme.fontSize - 1)
                                            elide: Text.ElideRight
                                        }

                                        MouseArea {
                                            id: sinkMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: root.setDefaultSink(sinkItem.modelData)
                                        }
                                    }
                                }
                            }
                        }

                        Rectangle {
                            width: parent.width
                            height: 1
                            color: root.theme.divider
                            visible: Pipewire.ready
                        }

                        // Input / mic gain + source switcher.
                        Column {
                            width: parent.width
                            spacing: 6
                            visible: Pipewire.ready

                            Text {
                                text: "Input"
                                textFormat: Text.PlainText
                                color: root.theme.muted
                                font.family: root.fontFamily
                                font.pixelSize: Math.max(10, root.theme.fontSize - 1)
                                font.bold: true
                            }

                            Row {
                                width: parent.width
                                spacing: 8

                                MuteButton {
                                    anchors.verticalCenter: parent.verticalCenter
                                    muted: root.nodeMuted(root.defaultSource)
                                    enabledControl: root.defaultSource !== null
                                    onToggled: root.toggleMute(root.defaultSource)
                                }

                                VolumeSlider {
                                    width: parent.width - 78
                                    anchors.verticalCenter: parent.verticalCenter
                                    value: root.nodeVolume(root.defaultSource)
                                    maximumValue: 1.0
                                    muted: root.nodeMuted(root.defaultSource)
                                    enabledControl: root.defaultSource !== null
                                    onMoved: (v) => root.setVolume(root.defaultSource, v)
                                }

                                Text {
                                    width: 36
                                    anchors.verticalCenter: parent.verticalCenter
                                    horizontalAlignment: Text.AlignRight
                                    text: root.defaultSource
                                            ? Math.round(root.nodeVolume(root.defaultSource) * 100) + "%" : "--"
                                    textFormat: Text.PlainText
                                    color: root.nodeMuted(root.defaultSource) ? root.theme.accent : root.theme.text
                                    font.family: root.fontFamily
                                    font.pixelSize: Math.max(10, root.theme.fontSize - 1)
                                }
                            }

                            Column {
                                width: parent.width
                                spacing: 3
                                visible: root.sources.length > 0

                                Repeater {
                                    model: root.sources

                                    delegate: Rectangle {
                                        id: srcItem
                                        required property var modelData
                                        readonly property bool isDefault:
                                            root.defaultSource !== null && srcItem.modelData.id === root.defaultSource.id

                                        width: parent.width
                                        height: 24
                                        radius: 4
                                        color: srcItem.isDefault ? root.theme.divider
                                                : srcMouse.containsMouse ? root.theme.divider : "transparent"
                                        border.width: srcItem.isDefault ? 1 : 0
                                        border.color: root.theme.accent

                                        Text {
                                            anchors {
                                                fill: parent
                                                leftMargin: 8
                                                rightMargin: 8
                                            }
                                            verticalAlignment: Text.AlignVCenter
                                            text: (srcItem.isDefault ? "* " : "  ") + root.nodeLabel(srcItem.modelData, false)
                                            textFormat: Text.PlainText
                                            color: srcItem.isDefault ? root.theme.text : root.theme.muted
                                            font.family: root.fontFamily
                                            font.pixelSize: Math.max(10, root.theme.fontSize - 1)
                                            elide: Text.ElideRight
                                        }

                                        MouseArea {
                                            id: srcMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: root.setDefaultSource(srcItem.modelData)
                                        }
                                    }
                                }
                            }
                        }

                        // Per-application streams.
                        Rectangle {
                            width: parent.width
                            height: 1
                            color: root.theme.divider
                            visible: Pipewire.ready && root.streams.length > 0
                        }

                        Column {
                            width: parent.width
                            spacing: 8
                            visible: Pipewire.ready && root.streams.length > 0

                            Text {
                                text: "Applications"
                                textFormat: Text.PlainText
                                color: root.theme.muted
                                font.family: root.fontFamily
                                font.pixelSize: Math.max(10, root.theme.fontSize - 1)
                                font.bold: true
                            }

                            Repeater {
                                model: root.streams

                                delegate: Column {
                                    id: streamRow
                                    required property var modelData
                                    readonly property bool isInputStream:
                                        (streamRow.modelData.type & PwNodeType.AudioInStream) === PwNodeType.AudioInStream

                                    width: parent.width
                                    spacing: 4

                                    Text {
                                        width: parent.width
                                        text: root.nodeLabel(streamRow.modelData, true)
                                                + (streamRow.isInputStream ? " (mic)" : "")
                                        textFormat: Text.PlainText
                                        color: root.theme.text
                                        font.family: root.fontFamily
                                        font.pixelSize: Math.max(10, root.theme.fontSize - 1)
                                        elide: Text.ElideRight
                                    }

                                    Row {
                                        width: parent.width
                                        spacing: 8

                                        MuteButton {
                                            anchors.verticalCenter: parent.verticalCenter
                                            muted: root.nodeMuted(streamRow.modelData)
                                            onToggled: root.toggleMute(streamRow.modelData)
                                        }

                                        VolumeSlider {
                                            width: parent.width - 78
                                            anchors.verticalCenter: parent.verticalCenter
                                            value: root.nodeVolume(streamRow.modelData)
                                            muted: root.nodeMuted(streamRow.modelData)
                                            onMoved: (v) => root.setVolume(streamRow.modelData, v)
                                        }

                                        Text {
                                            width: 36
                                            anchors.verticalCenter: parent.verticalCenter
                                            horizontalAlignment: Text.AlignRight
                                            text: Math.round(root.nodeVolume(streamRow.modelData) * 100) + "%"
                                            textFormat: Text.PlainText
                                            color: root.nodeMuted(streamRow.modelData) ? root.theme.accent : root.theme.muted
                                            font.family: root.fontFamily
                                            font.pixelSize: Math.max(10, root.theme.fontSize - 1)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    function nodeVolume(node) {
        if (!node || !node.audio || !Number.isFinite(node.audio.volume))
            return 0
        return Math.max(0, Math.min(root.maxVolume, node.audio.volume))
    }

    function nodeMuted(node) {
        return Boolean(node && node.audio && node.audio.muted)
    }

    function setVolume(node, value) {
        if (!node || !node.audio || !Number.isFinite(value))
            return
        try {
            node.audio.volume = Math.max(0, Math.min(root.maxVolume, value))
        } catch (e) {
            // Node may have disconnected concurrently.
        }
    }

    function toggleMute(node) {
        if (!node || !node.audio)
            return
        try {
            node.audio.muted = !node.audio.muted
        } catch (e) {
            // Node may have disconnected concurrently.
        }
    }

    function setDefaultSink(node) {
        if (!node)
            return
        try {
            Pipewire.preferredDefaultAudioSink = node
        } catch (e) {
            // Ignore transient PipeWire errors.
        }
    }

    function setDefaultSource(node) {
        if (!node)
            return
        try {
            Pipewire.preferredDefaultAudioSource = node
        } catch (e) {
            // Ignore transient PipeWire errors.
        }
    }

    function nodeLabel(node, preferApp) {
        if (!node)
            return "Unknown"
        const props = node.properties || {}
        if (preferApp && typeof props["application.name"] === "string" && props["application.name"].trim().length > 0)
            return props["application.name"].trim()
        if (typeof node.description === "string" && node.description.trim().length > 0)
            return node.description.trim()
        if (typeof node.nickname === "string" && node.nickname.trim().length > 0)
            return node.nickname.trim()
        if (typeof node.name === "string" && node.name.trim().length > 0)
            return node.name.trim()
        return "Audio"
    }
}
