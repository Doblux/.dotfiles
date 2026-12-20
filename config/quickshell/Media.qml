// Compact MPRIS bar indicator and interactive playback popover (native Quickshell.Services.Mpris).
import QtQuick
import Quickshell
import Quickshell.Services.Mpris
import Quickshell.X11
import "theme.js" as Theme

Item {
    id: root

    signal toggleRequested()
    signal closeRequested()

    property var theme: Theme
    property string fontFamily: theme.fontFamily
    property bool open: false

    property string selectedDbusName: ""
    property real displayPos: 0
    property real lastSyncPos: 0
    property double lastSyncMs: 0
    property bool seeking: false
    property real seekDraft: 0
    property bool artFailed: false

    readonly property int popupWidth: 320
    readonly property int barMaxWidth: 170
    readonly property var players: Mpris.players.values || []
    readonly property var player: {
        const list = root.players
        if (!list || list.length === 0)
            return null
        let selected = null
        let playing = null
        let paused = null
        for (let i = 0; i < list.length; ++i) {
            const p = list[i]
            if (!p)
                continue
            if (root.selectedDbusName && p.dbusName === root.selectedDbusName)
                selected = p
            if (!playing && p.playbackState === MprisPlaybackState.Playing)
                playing = p
            if (!paused && p.playbackState === MprisPlaybackState.Paused)
                paused = p
        }
        // A manual player choice sticks even when another player is playing.
        if (selected)
            return selected
        if (playing)
            return playing
        if (paused)
            return paused
        return list[0] || null
    }
    readonly property int playerIndex: {
        if (!root.player)
            return -1
        for (let i = 0; i < root.players.length; ++i)
            if (root.players[i] === root.player)
                return i
        return -1
    }
    readonly property bool isPlaying:
        root.player !== null && root.player.playbackState === MprisPlaybackState.Playing
    readonly property bool hasPosition:
        root.player !== null && root.player.positionSupported === true
    readonly property bool hasLength:
        root.player !== null && root.player.lengthSupported === true
        && Number.isFinite(root.player.length) && root.player.length > 0
    readonly property bool canSeekNow:
        root.player !== null && root.player.canSeek === true && root.hasPosition && root.hasLength
    readonly property real durationSec: root.hasLength ? root.player.length : 0
    readonly property real shownPos: root.seeking ? root.seekDraft : root.displayPos
    readonly property string titleText: {
        if (!root.player)
            return ""
        const t = typeof root.player.trackTitle === "string" ? root.player.trackTitle.trim() : ""
        if (t.length > 0)
            return t
        return typeof root.player.identity === "string" ? root.player.identity.trim() : "Media"
    }
    readonly property string artistText: {
        if (!root.player)
            return ""
        return typeof root.player.trackArtist === "string" ? root.player.trackArtist.trim() : ""
    }
    readonly property string identityText: {
        if (!root.player)
            return ""
        return typeof root.player.identity === "string" ? root.player.identity.trim() : ""
    }
    readonly property string artUrl: root.safeArtUrl(root.player ? root.player.trackArtUrl : "")
    readonly property bool canTogglePlay:
        root.player !== null && (root.player.canTogglePlaying || root.player.canPlay || root.player.canPause)

    visible: root.player !== null
    implicitWidth: visible ? Math.min(root.barMaxWidth, triggerRow.implicitWidth + 12) : 0
    implicitHeight: 24

    onPlayerChanged: {
        root.artFailed = false
        root.seeking = false
        root.syncPosition()
    }
    onArtUrlChanged: root.artFailed = false

    Connections {
        target: root.player
        ignoreUnknownSignals: true

        function onPositionChanged() {
            if (!root.seeking)
                root.syncPosition()
        }
        function onTrackChanged() {
            root.artFailed = false
            root.seeking = false
            root.syncPosition()
        }
        function onLengthChanged() {
            if (!root.seeking)
                root.syncPosition()
        }
        function onPlaybackStateChanged() {
            root.syncPosition()
        }
    }

    Timer {
        interval: 500
        repeat: true
        running: root.isPlaying && root.hasPosition && !root.seeking
        onTriggered: root.updateInterpolatedPosition()
    }

    Rectangle {
        anchors.fill: parent
        radius: 4
        color: root.open || triggerMouse.containsMouse ? root.theme.divider : "transparent"

        Row {
            id: triggerRow

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: 6
            anchors.rightMargin: 6
            spacing: 5

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: root.isPlaying ? "▶" : "⏸"
                textFormat: Text.PlainText
                color: root.isPlaying ? root.theme.accent : root.theme.muted
                font.family: root.fontFamily
                font.pixelSize: Math.max(10, root.theme.fontSize - 1)
            }

            Text {
                width: Math.max(0, Math.min(root.barMaxWidth - 28, implicitWidth))
                anchors.verticalCenter: parent.verticalCenter
                text: root.titleText
                textFormat: Text.PlainText
                color: root.isPlaying ? root.theme.text : root.theme.muted
                font.family: root.fontFamily
                font.pixelSize: root.theme.fontSize
                elide: Text.ElideRight
                maximumLineCount: 1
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
                    root.togglePlayPause()
                else
                    root.toggleRequested()
            }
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
        visible: root.open && root.player !== null
        color: root.theme.background
        aboveWindows: true
        focusable: false
        exclusionMode: ExclusionMode.Ignore

        Rectangle {
            id: card

            width: root.popupWidth
            implicitHeight: contentCol.implicitHeight + 24
            radius: 8
            color: root.theme.background
            border.width: 1
            border.color: root.theme.divider

            Column {
                id: contentCol

                anchors {
                    left: parent.left
                    right: parent.right
                    top: parent.top
                    margins: 12
                }
                spacing: 10

                // Header: player identity, switcher (if multiple), close button.
                Row {
                    width: parent.width
                    spacing: 6

                    Text {
                        width: parent.width - headerControls.width - 6
                        anchors.verticalCenter: parent.verticalCenter
                        text: root.identityText || "Media"
                        textFormat: Text.PlainText
                        color: root.theme.muted
                        font.family: root.fontFamily
                        font.pixelSize: Math.max(10, root.theme.fontSize - 1)
                        font.bold: true
                        elide: Text.ElideRight
                    }

                    Row {
                        id: headerControls
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 4

                        Rectangle {
                            visible: root.players.length > 1
                            width: switcherText.implicitWidth + 10
                            height: 20
                            radius: 4
                            color: switcherMouse.containsMouse ? root.theme.divider : "transparent"
                            border.width: 1
                            border.color: root.theme.divider

                            Text {
                                id: switcherText
                                anchors.centerIn: parent
                                text: (root.playerIndex + 1) + "/" + root.players.length
                                textFormat: Text.PlainText
                                color: root.theme.muted
                                font.family: root.fontFamily
                                font.pixelSize: Math.max(10, root.theme.fontSize - 2)
                            }

                            MouseArea {
                                id: switcherMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.cyclePlayer()
                            }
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
                }

                // Track artwork + metadata.
                Row {
                    width: parent.width
                    spacing: 10

                    Item {
                        width: 56
                        height: 56

                        Rectangle {
                            anchors.fill: parent
                            radius: 6
                            color: root.theme.divider
                            visible: !artImage.visible

                            Text {
                                anchors.centerIn: parent
                                text: "♪"
                                textFormat: Text.PlainText
                                color: root.theme.text
                                font.family: root.fontFamily
                                font.pixelSize: 22
                            }
                        }

                        Image {
                            id: artImage

                            anchors.fill: parent
                            source: root.artFailed ? "" : root.artUrl
                            visible: status === Image.Ready
                            asynchronous: true
                            cache: true
                            sourceSize.width: 112
                            sourceSize.height: 112
                            fillMode: Image.PreserveAspectCrop
                            smooth: true
                            onStatusChanged: if (status === Image.Error) root.artFailed = true
                        }
                    }

                    Column {
                        width: parent.width - 66
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 3

                        Text {
                            width: parent.width
                            text: root.titleText
                            textFormat: Text.PlainText
                            color: root.theme.text
                            font.family: root.fontFamily
                            font.pixelSize: root.theme.titleSize
                            font.bold: true
                            elide: Text.ElideRight
                            maximumLineCount: 2
                            wrapMode: Text.Wrap
                        }

                        Text {
                            width: parent.width
                            visible: text.length > 0
                            text: root.artistText
                            textFormat: Text.PlainText
                            color: root.theme.muted
                            font.family: root.fontFamily
                            font.pixelSize: root.theme.fontSize
                            elide: Text.ElideRight
                            maximumLineCount: 1
                        }
                    }
                }

                // Progress / seek bar.
                Column {
                    width: parent.width
                    spacing: 4
                    visible: root.hasPosition || root.hasLength

                    Item {
                        id: seekTrack

                        width: parent.width
                        height: 16

                        readonly property real ratio: root.durationSec > 0
                            ? Math.max(0, Math.min(1, root.shownPos / root.durationSec)) : 0

                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            height: 4
                            radius: 2
                            color: root.theme.divider

                            Rectangle {
                                width: parent.width * seekTrack.ratio
                                height: parent.height
                                radius: 2
                                color: root.canSeekNow ? root.theme.accent : root.theme.muted
                            }
                        }

                        Rectangle {
                            visible: root.canSeekNow
                            width: 10
                            height: 10
                            radius: 5
                            x: Math.max(0, Math.min(parent.width - width,
                                    parent.width * seekTrack.ratio - width / 2))
                            anchors.verticalCenter: parent.verticalCenter
                            color: root.theme.text
                        }

                        MouseArea {
                            anchors.fill: parent
                            enabled: root.canSeekNow
                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor

                            function posFor(mx) {
                                const clamped = Math.max(0, Math.min(1, mx / Math.max(1, width)))
                                return clamped * root.durationSec
                            }

                            onPressed: (mouse) => {
                                root.seeking = true
                                root.seekDraft = posFor(mouse.x)
                            }
                            onPositionChanged: (mouse) => {
                                if (root.seeking)
                                    root.seekDraft = posFor(mouse.x)
                            }
                            onReleased: (mouse) => {
                                root.seekTo(posFor(mouse.x))
                                root.seeking = false
                            }
                            onCanceled: root.seeking = false
                        }
                    }

                    Row {
                        width: parent.width

                        Text {
                            width: parent.width / 2
                            text: root.hasPosition ? root.formatTime(root.shownPos) : "--:--"
                            textFormat: Text.PlainText
                            color: root.theme.muted
                            font.family: root.fontFamily
                            font.pixelSize: Math.max(10, root.theme.fontSize - 2)
                        }

                        Text {
                            width: parent.width / 2
                            horizontalAlignment: Text.AlignRight
                            text: root.hasLength ? root.formatTime(root.durationSec) : "--:--"
                            textFormat: Text.PlainText
                            color: root.theme.muted
                            font.family: root.fontFamily
                            font.pixelSize: Math.max(10, root.theme.fontSize - 2)
                        }
                    }
                }

                // Transport buttons.
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 12

                    Rectangle {
                        width: 34
                        height: 30
                        radius: 6
                        color: prevMouse.containsMouse && enabled ? root.theme.divider : "transparent"
                        border.width: 1
                        border.color: root.theme.divider
                        enabled: root.player !== null && root.player.canGoPrevious === true
                        opacity: enabled ? 1.0 : 0.4

                        Text {
                            anchors.centerIn: parent
                            text: "⏮"
                            textFormat: Text.PlainText
                            color: root.theme.text
                            font.family: root.fontFamily
                            font.pixelSize: root.theme.fontSize
                        }

                        MouseArea {
                            id: prevMouse
                            anchors.fill: parent
                            enabled: parent.enabled
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.runPlayerAction("previous")
                        }
                    }

                    Rectangle {
                        width: 44
                        height: 30
                        radius: 6
                        color: playMouse.containsMouse && enabled ? root.theme.accent : root.theme.divider
                        enabled: root.canTogglePlay
                        opacity: enabled ? 1.0 : 0.4

                        Text {
                            anchors.centerIn: parent
                            text: root.isPlaying ? "⏸" : "▶"
                            textFormat: Text.PlainText
                            color: playMouse.containsMouse && enabled ? root.theme.accentText : root.theme.text
                            font.family: root.fontFamily
                            font.pixelSize: root.theme.titleSize
                        }

                        MouseArea {
                            id: playMouse
                            anchors.fill: parent
                            enabled: parent.enabled
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.togglePlayPause()
                        }
                    }

                    Rectangle {
                        width: 34
                        height: 30
                        radius: 6
                        color: nextMouse.containsMouse && enabled ? root.theme.divider : "transparent"
                        border.width: 1
                        border.color: root.theme.divider
                        enabled: root.player !== null && root.player.canGoNext === true
                        opacity: enabled ? 1.0 : 0.4

                        Text {
                            anchors.centerIn: parent
                            text: "⏭"
                            textFormat: Text.PlainText
                            color: root.theme.text
                            font.family: root.fontFamily
                            font.pixelSize: root.theme.fontSize
                        }

                        MouseArea {
                            id: nextMouse
                            anchors.fill: parent
                            enabled: parent.enabled
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.runPlayerAction("next")
                        }
                    }
                }
            }
        }
    }

    function syncPosition() {
        if (!root.player || !root.hasPosition) {
            root.displayPos = 0
            root.lastSyncPos = 0
            root.lastSyncMs = 0
            return
        }
        const pos = Number.isFinite(root.player.position) && root.player.position > 0
            ? root.player.position : 0
        const clamped = root.hasLength ? Math.min(pos, root.durationSec) : pos
        root.lastSyncPos = clamped
        root.lastSyncMs = Date.now()
        root.displayPos = clamped
    }

    function updateInterpolatedPosition() {
        if (!root.player || !root.hasPosition || root.lastSyncMs <= 0)
            return
        const elapsed = Math.max(0, (Date.now() - root.lastSyncMs) / 1000)
        const next = root.lastSyncPos + elapsed
        root.displayPos = root.hasLength ? Math.min(next, root.durationSec) : next
    }

    function seekTo(seconds) {
        if (!root.canSeekNow || !Number.isFinite(seconds))
            return
        const target = Math.max(0, Math.min(seconds, root.durationSec))
        try {
            root.player.position = target
            root.lastSyncPos = target
            root.lastSyncMs = Date.now()
            root.displayPos = target
        } catch (e) {
            // Player may reject seeking concurrently.
        }
    }

    function togglePlayPause() {
        if (!root.player || !root.canTogglePlay)
            return
        // Keep this player selected when pausing, even if another player is paused.
        if (root.player.dbusName)
            root.selectedDbusName = root.player.dbusName
        try {
            if (root.player.canTogglePlaying)
                root.player.togglePlaying()
            else if (root.isPlaying && root.player.canPause)
                root.player.pause()
            else if (!root.isPlaying && root.player.canPlay)
                root.player.play()
        } catch (e) {
            // Player may have vanished between events.
        }
    }

    function runPlayerAction(method) {
        if (!root.player)
            return
        try {
            if (method === "next" && root.player.canGoNext)
                root.player.next()
            else if (method === "previous" && root.player.canGoPrevious)
                root.player.previous()
        } catch (e) {
            // Player may have vanished concurrently.
        }
    }

    function cyclePlayer() {
        if (root.players.length <= 1)
            return
        const nextIdx = (root.playerIndex + 1) % root.players.length
        const next = root.players[nextIdx]
        if (next && next.dbusName)
            root.selectedDbusName = next.dbusName
    }

    function formatTime(seconds) {
        if (!Number.isFinite(seconds) || seconds < 0)
            return "0:00"
        const total = Math.floor(seconds)
        const h = Math.floor(total / 3600)
        const m = Math.floor((total % 3600) / 60)
        const s = total % 60
        const ss = s < 10 ? "0" + s : "" + s
        if (h > 0) {
            const mm = m < 10 ? "0" + m : "" + m
            return h + ":" + mm + ":" + ss
        }
        return m + ":" + ss
    }

    function safeArtUrl(value) {
        if (typeof value !== "string")
            return ""
        const url = value.trim()
        if (!url)
            return ""
        if (url.startsWith("data:")) {
            if (url.length > 1024 * 1024)
                return ""
            return /^data:image\/(?:png|jpe?g|gif|webp|bmp);base64,/i.test(url) ? url : ""
        }
        if (url.length > 4096)
            return ""
        if (url.startsWith("file:///") || url.startsWith("/")
                || url.startsWith("https://") || url.startsWith("http://"))
            return url
        return ""
    }
}
