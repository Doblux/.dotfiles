// dwm publishes its state to dwm-bar.json; this panel only reads it.
import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.X11
import "theme.js" as Theme

ShellRoot {
    id: root

    property var state: ({ sel: 0, occ: 0, tags: [], title: "" })

    FileView {
        id: stateFile

        path: (Quickshell.env("XDG_RUNTIME_DIR") || "/tmp") + "/dwm-bar.json"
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
        }
    }
}
