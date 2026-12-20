//@ pragma UseQApplication
//@ pragma Env QT_QPA_PLATFORMTHEME=kde
// dwm publishes its state to dwm-bar.json; tag clicks send "view N" to dwm.sock.
import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.X11
import "theme.js" as Theme

ShellRoot {
    id: root

    property var state: ({ sel: 0, occ: 0, tags: [], title: "", theme: Theme })
    property int pendingTag: 0
    property string activePopup: ""
    readonly property string runtimeDir: Quickshell.env("XDG_RUNTIME_DIR") || "/tmp"

    FileView {
        id: stateFile

        path: root.runtimeDir + "/dwm-bar.json"
        watchChanges: true
        onFileChanged: reload()
        onTextChanged: root.applyState(text())
    }

    function strOr(value, fallback) {
        return typeof value === "string" && value.length > 0 ? value : fallback
    }

    function intOr(value, min, max, fallback) {
        return typeof value === "number" && Number.isFinite(value)
                && value >= min && value <= max ? value : fallback
    }

    function mergeTheme(raw) {
        if (!raw || typeof raw !== "object")
            return Theme
        return ({
            background: root.strOr(raw.background, Theme.background),
            divider: root.strOr(raw.divider, Theme.divider),
            text: root.strOr(raw.text, Theme.text),
            muted: root.strOr(raw.muted, Theme.muted),
            occupied: root.strOr(raw.occupied, Theme.occupied),
            accent: root.strOr(raw.accent, Theme.accent),
            accentText: root.strOr(raw.accentText, Theme.accentText),
            fontFamily: root.strOr(raw.fontFamily, Theme.fontFamily),
            fontFallback: root.strOr(raw.fontFallback, Theme.fontFallback),
            fontSize: root.intOr(raw.fontSize, 1, 256, Theme.fontSize),
            titleSize: root.intOr(raw.titleSize, 1, 256, Theme.titleSize),
            barHeight: root.intOr(raw.barHeight, 0, 1000, Theme.barHeight)
        })
    }

    function applyState(raw) {
        try {
            const parsed = JSON.parse(raw)
            if (!parsed || typeof parsed.sel !== "number" || typeof parsed.occ !== "number"
                    || !Array.isArray(parsed.tags))
                return
            root.state = {
                sel: parsed.sel,
                occ: parsed.occ,
                tags: parsed.tags,
                title: typeof parsed.title === "string" ? parsed.title : "",
                theme: root.mergeTheme(parsed.theme)
            }
        } catch (e) {
            // dwm may be between rename() and the next read; keep the last state.
        }
    }

    function viewTag(tag) {
        if (!ipc.connected) {
            root.pendingTag = tag
            ipc.connected = true
            return
        }
        ipc.write("view " + tag + "\n")
        ipc.flush()
    }

    Socket {
        id: ipc

        path: root.runtimeDir + "/dwm.sock"
        connected: true

        onConnectionStateChanged: {
            if (!connected || root.pendingTag === 0)
                return
            const tag = root.pendingTag
            root.pendingTag = 0
            root.viewTag(tag)
        }
    }

    // dwm may restart; keep retrying until the socket is back.
    Timer {
        interval: 1000
        repeat: true
        running: !ipc.connected
        onTriggered: ipc.connected = true
    }

    Notifications {
        theme: root.state.theme
    }

    XPanelWindow {
        anchors {
            top: true
            left: true
            right: true
        }
        implicitHeight: root.state.theme.barHeight
        color: root.state.theme.background
        aboveWindows: true
        focusable: false
        exclusionMode: ExclusionMode.Ignore

        Bar {
            anchors.fill: parent
            state: root.state
            activePopup: root.activePopup
            onViewRequested: (tag) => root.viewTag(tag)
            onPopupToggleRequested: (name) => {
                root.activePopup = root.activePopup === name ? "" : name
            }
            onPopupCloseRequested: root.activePopup = ""
        }
    }
}
