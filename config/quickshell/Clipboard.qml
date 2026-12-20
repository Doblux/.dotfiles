// Plain-text only clipboard manager + popup (native Quickshell.clipboardText).
// Quickshell 0.3.2 exposes only plain text, not raw QMimeData, rich text/images,
// PRIMARY selection, or password-manager MIME hints; capture uses
// clipboardText + best-effort secret heuristics + manual Pause.
import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.X11
import QtQuick.Window
import "theme.js" as Theme

Item {
    id: root

    signal toggleRequested()
    signal closeRequested()

    property var theme: Theme
    property string fontFamily: theme.fontFamily
    property bool open: false

    readonly property int popupWidth: 360
    readonly property int maxListHeight: 340
    readonly property int maxEntries: 50
    readonly property int maxEntryLength: 16384
    readonly property int maxPersistedBytes: 256 * 1024
    readonly property string historyPath: Quickshell.statePath("clipboard-history.json")

    property var entries: []
    property int nextId: 1
    property bool paused: false
    property bool historyLoaded: false
    property string searchQuery: ""
    property string lastCopiedText: ""
    property int copiedId: -1

    readonly property var filteredEntries: {
        const q = root.searchQuery.trim().toLowerCase()
        if (!q)
            return root.entries
        const out = []
        for (let i = 0; i < root.entries.length; ++i) {
            const entry = root.entries[i]
            if (entry && typeof entry.text === "string"
                    && entry.text.toLowerCase().indexOf(q) !== -1)
                out.push(entry)
        }
        return out
    }

    implicitWidth: triggerRow.implicitWidth + 12
    implicitHeight: 24

    onOpenChanged: {
        if (root.open) {
            const bw = root.QsWindow.window ? root.QsWindow.window.width : 1920
            popupWindow.x = bw - root.popupWidth - 14
            popupWindow.y = (root.theme.barHeight || 30) + 6
        } else {
            root.searchQuery = ""
            searchInput.text = ""
            root.copiedId = -1
        }
    }

    Timer {
        id: copiedFlashTimer
        interval: 1200
        repeat: false
        onTriggered: root.copiedId = -1
    }

    FileView {
        id: historyFile

        path: root.historyPath
        preload: true
        watchChanges: false
        printErrors: false
        onLoaded: {
            root.loadHistory(text())
            root.capture(Quickshell.clipboardText)
        }
        onLoadFailed: {
            root.historyLoaded = true
            root.capture(Quickshell.clipboardText)
        }
        onSaveFailed: {
            // Keep working in-memory if the state directory is missing or read-only.
        }
    }

    Connections {
        target: Quickshell

        function onClipboardTextChanged() {
            root.capture(Quickshell.clipboardText)
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: 4
        color: root.open || triggerMouse.containsMouse ? root.theme.divider : "transparent"

        Row {
            id: triggerRow

            anchors.centerIn: parent
            spacing: 4

            // Minimal geometric clipboard icon (safe across all fonts).
            Item {
                width: 12
                height: 14
                anchors.verticalCenter: parent.verticalCenter

                Rectangle {
                    x: 1
                    y: 2
                    width: 10
                    height: 11
                    radius: 2
                    color: "transparent"
                    border.width: 1
                    border.color: root.paused ? root.theme.occupied : root.theme.text
                }
                Rectangle {
                    x: 3
                    y: 0
                    width: 6
                    height: 3
                    radius: 1
                    color: root.paused ? root.theme.occupied : root.theme.text
                }
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: root.paused ? "off" : "" + root.entries.length
                textFormat: Text.PlainText
                color: root.paused ? root.theme.occupied
                        : root.entries.length > 0 ? root.theme.text : root.theme.muted
                font.family: root.fontFamily
                font.pixelSize: Math.max(10, root.theme.fontSize - 1)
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
                    root.paused = !root.paused
                else
                    root.toggleRequested()
            }
        }
    }

    // Managed dialog window instead of a dock: dwm focuses managed clients, which
    // is what gives the filter box real X11 keyboard input.
    Window {
        id: popupWindow

        visible: root.open
        color: root.theme.background
        flags: Qt.Dialog | Qt.FramelessWindowHint
        readonly property int popupHeight: Math.max(1, card.implicitHeight)
        width: root.popupWidth
        height: popupHeight
        // Equal min/max size keeps dwm from tiling the dialog.
        minimumWidth: root.popupWidth
        maximumWidth: root.popupWidth
        minimumHeight: popupHeight
        maximumHeight: popupHeight
        title: "Quickshell Clipboard"

        property bool wasActive: false

        onVisibleChanged: {
            if (visible) {
                wasActive = false
                requestActivate()
                searchInput.forceActiveFocus()
            }
        }
        onActiveChanged: {
            if (active)
                wasActive = true
            else if (wasActive && visible)
                root.closeRequested()
        }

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
                spacing: 8

                // Header: title, pause toggle, clear, close.
                Row {
                    width: parent.width
                    spacing: 6

                    Text {
                        width: parent.width - headerActions.width - 6
                        anchors.verticalCenter: parent.verticalCenter
                        text: root.paused ? "Clipboard (paused)" : "Clipboard"
                        textFormat: Text.PlainText
                        color: root.paused ? root.theme.occupied : root.theme.text
                        font.family: root.fontFamily
                        font.pixelSize: root.theme.titleSize
                        font.bold: true
                        elide: Text.ElideRight
                    }

                    Row {
                        id: headerActions
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 4

                        Rectangle {
                            width: pauseLabel.implicitWidth + 12
                            height: 20
                            radius: 4
                            color: root.paused ? root.theme.occupied
                                    : pauseMouse.containsMouse ? root.theme.divider : "transparent"
                            border.width: 1
                            border.color: root.paused ? root.theme.occupied : root.theme.divider

                            Text {
                                id: pauseLabel
                                anchors.centerIn: parent
                                text: root.paused ? "Resume" : "Pause"
                                textFormat: Text.PlainText
                                color: root.paused ? root.theme.accentText : root.theme.muted
                                font.family: root.fontFamily
                                font.pixelSize: Math.max(10, root.theme.fontSize - 2)
                                font.bold: root.paused
                            }

                            MouseArea {
                                id: pauseMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.paused = !root.paused
                            }
                        }

                        Rectangle {
                            width: clearLabel.implicitWidth + 12
                            height: 20
                            radius: 4
                            color: clearMouse.containsMouse && enabled ? root.theme.divider : "transparent"
                            border.width: 1
                            border.color: root.theme.divider
                            enabled: root.entries.length > 0
                            opacity: enabled ? 1.0 : 0.4

                            Text {
                                id: clearLabel
                                anchors.centerIn: parent
                                text: "Clear"
                                textFormat: Text.PlainText
                                color: root.theme.muted
                                font.family: root.fontFamily
                                font.pixelSize: Math.max(10, root.theme.fontSize - 2)
                            }

                            MouseArea {
                                id: clearMouse
                                anchors.fill: parent
                                enabled: parent.enabled
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.clearAll()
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

                // Search / filter input.
                Rectangle {
                    width: parent.width
                    height: 28
                    radius: 4
                    color: root.theme.background
                    border.width: 1
                    border.color: searchInput.activeFocus ? root.theme.accent : root.theme.divider

                    Text {
                        anchors {
                            fill: parent
                            leftMargin: 8
                            rightMargin: 28
                        }
                        verticalAlignment: Text.AlignVCenter
                        visible: searchInput.text.length === 0
                        text: "Filter history..."
                        textFormat: Text.PlainText
                        color: root.theme.muted
                        opacity: 0.6
                        font.family: root.fontFamily
                        font.pixelSize: root.theme.fontSize
                    }

                    TextInput {
                        id: searchInput

                        anchors {
                            fill: parent
                            leftMargin: 8
                            rightMargin: 28
                        }
                        verticalAlignment: TextInput.AlignVCenter
                        color: root.theme.text
                        selectionColor: root.theme.accent
                        selectedTextColor: root.theme.accentText
                        font.family: root.fontFamily
                        font.pixelSize: root.theme.fontSize
                        clip: true
                        onTextChanged: root.searchQuery = text
                        Keys.onEscapePressed: root.closeRequested()
                    }

                    Rectangle {
                        anchors.right: parent.right
                        anchors.rightMargin: 4
                        anchors.verticalCenter: parent.verticalCenter
                        width: 20
                        height: 20
                        radius: 4
                        visible: root.searchQuery.length > 0
                        color: clearSearchMouse.containsMouse ? root.theme.divider : "transparent"

                        Text {
                            anchors.centerIn: parent
                            text: "x"
                            textFormat: Text.PlainText
                            color: root.theme.muted
                            font.family: root.fontFamily
                            font.pixelSize: Math.max(10, root.theme.fontSize - 1)
                        }

                        MouseArea {
                            id: clearSearchMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                root.searchQuery = ""
                                searchInput.text = ""
                                searchInput.forceActiveFocus()
                            }
                        }
                    }
                }

                // Empty state.
                Text {
                    width: parent.width
                    visible: root.filteredEntries.length === 0
                    text: root.entries.length === 0
                            ? "No clipboard items yet"
                            : "No matches"
                    textFormat: Text.PlainText
                    color: root.theme.muted
                    opacity: 0.75
                    font.family: root.fontFamily
                    font.pixelSize: root.theme.fontSize
                    horizontalAlignment: Text.AlignHCenter
                    topPadding: 10
                    bottomPadding: 10
                }

                // History list.
                ListView {
                    id: listView

                    width: parent.width
                    height: Math.min(root.maxListHeight, contentHeight)
                    visible: root.filteredEntries.length > 0
                    clip: true
                    spacing: 4
                    boundsBehavior: Flickable.StopAtBounds
                    model: root.filteredEntries

                    delegate: Rectangle {
                        id: rowItem

                        required property var modelData
                        readonly property var entry: modelData
                        readonly property string imgUrl: root.localImageUrl(entry ? entry.text : "")
                        readonly property bool isCopied: entry && root.copiedId === entry.id
                        property bool thumbFailed: false

                        width: listView.width
                        height: Math.max(34, rowContent.implicitHeight + 12)
                        radius: 4
                        color: rowMouse.containsMouse ? root.theme.divider : "transparent"
                        border.width: 1
                        border.color: rowItem.isCopied ? root.theme.accent : root.theme.divider

                        MouseArea {
                            id: rowMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.copyEntry(rowItem.entry)
                        }

                        Row {
                            id: rowContent

                            anchors {
                                left: parent.left
                                right: parent.right
                                verticalCenter: parent.verticalCenter
                                leftMargin: 8
                                rightMargin: 6
                            }
                            spacing: 8

                            Image {
                                width: 32
                                height: 32
                                anchors.verticalCenter: parent.verticalCenter
                                visible: rowItem.imgUrl.length > 0 && !rowItem.thumbFailed
                                        && status === Image.Ready
                                source: rowItem.thumbFailed ? "" : rowItem.imgUrl
                                asynchronous: true
                                cache: true
                                sourceSize.width: 64
                                sourceSize.height: 64
                                fillMode: Image.PreserveAspectCrop
                                smooth: true
                                onStatusChanged: if (status === Image.Error) rowItem.thumbFailed = true
                            }

                            Column {
                                width: rowContent.width - 28 - (rowItem.imgUrl.length > 0 && !rowItem.thumbFailed ? 40 : 0)
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 2

                                Text {
                                    width: parent.width
                                    text: root.previewText(rowItem.entry ? rowItem.entry.text : "")
                                    textFormat: Text.PlainText
                                    color: root.theme.text
                                    font.family: root.fontFamily
                                    font.pixelSize: root.theme.fontSize
                                    elide: Text.ElideRight
                                    maximumLineCount: 2
                                    wrapMode: Text.Wrap
                                }

                                Text {
                                    width: parent.width
                                    text: rowItem.isCopied ? "Copied"
                                            : root.metaText(rowItem.entry)
                                    textFormat: Text.PlainText
                                    color: rowItem.isCopied ? root.theme.accent : root.theme.muted
                                    opacity: rowItem.isCopied ? 1.0 : 0.7
                                    font.family: root.fontFamily
                                    font.pixelSize: Math.max(9, root.theme.fontSize - 3)
                                    elide: Text.ElideRight
                                }
                            }

                            Rectangle {
                                width: 20
                                height: 20
                                anchors.verticalCenter: parent.verticalCenter
                                radius: 4
                                color: delMouse.containsMouse ? root.theme.background : "transparent"

                                Text {
                                    anchors.centerIn: parent
                                    text: "x"
                                    textFormat: Text.PlainText
                                    color: delMouse.containsMouse ? root.theme.accent : root.theme.muted
                                    font.family: root.fontFamily
                                    font.pixelSize: Math.max(10, root.theme.fontSize - 1)
                                }

                                MouseArea {
                                    id: delMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: root.removeEntry(rowItem.entry)
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    function capture(raw) {
        if (root.paused || typeof raw !== "string")
            return
        if (raw.length === 0 || raw.trim().length === 0)
            return
        if (raw.length > root.maxEntryLength)
            return
        if (raw === root.lastCopiedText) {
            root.lastCopiedText = ""
            return
        }
        root.lastCopiedText = ""
        if (root.isSensitive(raw))
            return

        const next = [{
            id: root.nextId++,
            text: raw,
            ts: Date.now()
        }]
        for (let i = 0; i < root.entries.length && next.length < root.maxEntries; ++i) {
            const item = root.entries[i]
            if (item && item.text !== raw)
                next.push(item)
        }
        root.entries = next
        if (root.historyLoaded)
            root.persistHistory()
    }

    function copyEntry(entry) {
        if (!entry || typeof entry.text !== "string")
            return
        root.lastCopiedText = entry.text
        try {
            Quickshell.clipboardText = entry.text
        } catch (e) {
            root.lastCopiedText = ""
            return
        }
        // Promote copied item to the top of history.
        const next = [{
            id: entry.id,
            text: entry.text,
            ts: Date.now()
        }]
        for (let i = 0; i < root.entries.length; ++i) {
            const item = root.entries[i]
            if (item && item.id !== entry.id)
                next.push(item)
        }
        root.entries = next
        root.copiedId = entry.id
        copiedFlashTimer.restart()
        root.persistHistory()
    }

    function removeEntry(entry) {
        if (!entry)
            return
        const next = []
        for (let i = 0; i < root.entries.length; ++i)
            if (root.entries[i] && root.entries[i].id !== entry.id)
                next.push(root.entries[i])
        root.entries = next
        root.persistHistory()
    }

    function clearAll() {
        root.entries = []
        root.copiedId = -1
        root.persistHistory()
    }

    function loadHistory(raw) {
        try {
            const parsed = JSON.parse(raw)
            if (Array.isArray(parsed)) {
                const loaded = []
                for (let i = 0; i < parsed.length && loaded.length < root.maxEntries; ++i) {
                    const item = parsed[i]
                    if (!item || typeof item.text !== "string")
                        continue
                    if (item.text.trim().length === 0 || item.text.length > root.maxEntryLength)
                        continue
                    if (root.isSensitive(item.text))
                        continue
                    loaded.push({
                        id: root.nextId++,
                        text: item.text,
                        ts: typeof item.ts === "number" && Number.isFinite(item.ts) ? item.ts : 0
                    })
                }
                root.entries = loaded
            }
        } catch (e) {
            // Corrupt or empty history file: start clean.
        }
        root.historyLoaded = true
    }

    function persistHistory() {
        try {
            const out = []
            let total = 2
            for (let i = 0; i < root.entries.length && i < root.maxEntries; ++i) {
                const item = root.entries[i]
                if (!item || typeof item.text !== "string" || root.isSensitive(item.text))
                    continue
                const rec = { text: item.text, ts: item.ts || 0 }
                const chunk = JSON.stringify(rec)
                if (total + chunk.length + 1 > root.maxPersistedBytes)
                    break
                out.push(rec)
                total += chunk.length + 1
            }
            historyFile.setText(JSON.stringify(out))
        } catch (e) {
            // Keep in-memory history intact if serialization or write fails.
        }
    }

    function isSensitive(text) {
        if (typeof text !== "string" || text.length === 0)
            return true
        if (/-----BEGIN [A-Z0-9 ]*PRIVATE KEY-----/.test(text))
            return true
        if (/\b(?:sk-[A-Za-z0-9_-]{20,}|gh[pousr]_[A-Za-z0-9]{20,}|github_pat_[A-Za-z0-9_]{20,}|glpat-[A-Za-z0-9_-]{20,}|AKIA[0-9A-Z]{16}|xox[baprs]-[A-Za-z0-9-]{10,}|AIza[0-9A-Za-z_-]{35})\b/.test(text))
            return true
        const trimmed = text.trim()
        if (/^eyJ[A-Za-z0-9_-]+\.[A-Za-z0-9_-]+\.[A-Za-z0-9_-]+$/.test(trimmed))
            return true
        if (/:\/\/[^/\s:@]+:[^/\s@]+@/.test(text))
            return true
        if (/\b(?:password|passwd|secret|api[_-]?key|access[_-]?token|auth[_-]?token)\s*[:=]\s*\S+/i.test(text))
            return true
        return false
    }

    function localImageUrl(value) {
        if (typeof value !== "string")
            return ""
        const s = value.trim()
        if (s.length === 0 || s.length > 4096 || s.indexOf("\n") !== -1)
            return ""
        if (s.indexOf("..") !== -1)
            return ""
        if (!/\.(?:png|jpe?g|webp|gif|bmp)$/i.test(s))
            return ""
        if (s.startsWith("file:///"))
            return s
        if (s.startsWith("/"))
            return "file://" + s
        return ""
    }

    function previewText(value) {
        if (typeof value !== "string")
            return ""
        return value.replace(/\r?\n/g, " ").replace(/\t/g, " ").trim().slice(0, 240)
    }

    function metaText(entry) {
        if (!entry || typeof entry.text !== "string")
            return ""
        const parts = []
        if (entry.ts > 0)
            parts.push(Qt.formatTime(new Date(entry.ts), "HH:mm"))
        parts.push(entry.text.length + " chars")
        return parts.join(" · ")
    }
}
