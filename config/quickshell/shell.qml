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

    property var state: ({ sel: 0, occ: 0, tags: [], title: "" })
    property int pendingTag: 0
    readonly property string runtimeDir: Quickshell.env("XDG_RUNTIME_DIR") || "/tmp"

    FileView {
        id: stateFile

        path: root.runtimeDir + "/dwm-bar.json"
        watchChanges: true
        onFileChanged: reload()
        onTextChanged: root.applyState(text())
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
                title: typeof parsed.title === "string" ? parsed.title : ""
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

    XPanelWindow {
        anchors {
            top: true
            left: true
            right: true
        }
        implicitHeight: Theme.barHeight
        color: Theme.background
        aboveWindows: true
        focusable: false
        exclusionMode: ExclusionMode.Ignore

        Bar {
            anchors.fill: parent
            state: root.state
            onViewRequested: (tag) => root.viewTag(tag)
        }
    }
}
