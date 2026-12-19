// Desktop notification daemon (org.freedesktop.Notifications) + popup stack below the bar.
import QtQuick
import Quickshell
import Quickshell.Services.Notifications
import Quickshell.X11
import "theme.js" as Theme

Item {
    id: root

    property var theme: Theme

    // Keep popups bounded: oldest entries are expired past the cap and every popup has a deadline.
    readonly property int popupWidth: 360
    readonly property int maxVisible: 4
    readonly property int minTimeoutMs: 1000
    readonly property int defaultTimeoutMs: 6000
    readonly property int criticalTimeoutMs: 15000
    readonly property int maxTimeoutMs: 30000
    readonly property int closeButtonSize: 22
    readonly property int maxDataUriLength: 1024 * 1024

    property var entries: []

    readonly property string preferredFont: theme.fontFamily || Theme.fontFamily
    readonly property string fallbackFont: theme.fontFallback || Theme.fontFallback
    readonly property string fontFamily:
        Qt.fontFamilies().indexOf(preferredFont) !== -1 ? preferredFont : fallbackFont

    NotificationServer {
        id: server

        bodySupported: true
        actionsSupported: true
        imageSupported: true
        keepOnReload: false
        onNotification: (notification) => root.enqueue(notification)
    }

    Timer {
        interval: 500
        repeat: true
        running: root.entries.length > 0
        onTriggered: root.pruneExpired()
    }

    XPanelWindow {
        id: popupWindow

        anchors {
            top: true
            right: true
        }
        margins {
            top: (root.theme.barHeight || 24) + 8
            right: 12
        }
        implicitWidth: root.popupWidth
        implicitHeight: Math.max(1, stack.implicitHeight)
        visible: root.entries.length > 0
        color: root.theme.background
        aboveWindows: true
        focusable: false
        exclusionMode: ExclusionMode.Ignore

        Column {
            id: stack
            width: parent.width
            spacing: 8

            Repeater {
                model: root.entries

                delegate: Rectangle {
                    id: card

                    required property var modelData
                    required property int index

                    readonly property var entry: modelData
                    readonly property var note: entry ? entry.note : null
                    readonly property bool critical:
                        note !== null && note.urgency === NotificationUrgency.Critical
                    readonly property string imageUrl: root.imageSource(entry)
                    readonly property string appNameText: root.textOf(note, "appName", 80)
                    readonly property string summaryText: root.textOf(note, "summary", 300)
                    readonly property string bodyText: root.textOf(note, "body", 1000)
                    readonly property var actions: note && note.actions ? note.actions : []
                    readonly property var buttonActions: (card.actions || []).filter(action =>
                            action && action.identifier !== "default")
                    readonly property var defaultAction: (card.actions || []).find(action =>
                            action && action.identifier === "default") || null
                    readonly property string monogramText: {
                        const source = appNameText || summaryText
                        return source.length > 0 ? source.charAt(0).toUpperCase() : "!"
                    }
                    property bool imageFailed: false

                    width: root.popupWidth
                    height: layout.implicitHeight + 20
                    radius: 8
                    color: root.theme.background
                    border.width: critical ? 2 : 1
                    border.color: critical ? root.theme.accent : root.theme.divider

                    MouseArea {
                        anchors.fill: parent
                        acceptedButtons: Qt.LeftButton
                        cursorShape: Qt.PointingHandCursor
                        onClicked: card.defaultAction
                                ? root.invokeAction(card.entry, card.defaultAction)
                                : root.dropEntry(card.entry, false)
                    }

                    Row {
                        id: layout

                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        anchors.topMargin: 10
                        spacing: 10

                        Item {
                            id: avatar
                            width: 36
                            height: 36

                            Rectangle {
                                anchors.fill: parent
                                radius: 6
                                color: root.theme.divider
                                visible: !icon.visible

                                Text {
                                    anchors.centerIn: parent
                                    text: card.monogramText
                                    textFormat: Text.PlainText
                                    color: root.theme.text
                                    font.family: root.fontFamily
                                    font.pixelSize: root.theme.titleSize
                                    font.bold: true
                                }
                            }

                            Image {
                                id: icon
                                anchors.fill: parent
                                // Bounded async load; invalid paths/data URIs fall back to the monogram.
                                source: card.imageFailed ? "" : card.imageUrl
                                visible: status === Image.Ready
                                asynchronous: true
                                cache: true
                                sourceSize.width: 72
                                sourceSize.height: 72
                                fillMode: Image.PreserveAspectCrop
                                smooth: true
                                onStatusChanged: if (status === Image.Error) card.imageFailed = true
                            }
                        }

                        Column {
                            id: textColumn
                            width: layout.width - avatar.width - closeButton.width - layout.spacing * 2
                            spacing: 2

                            Text {
                                width: parent.width
                                visible: text.length > 0
                                text: card.appNameText
                                textFormat: Text.PlainText
                                color: card.critical ? root.theme.accent : root.theme.muted
                                font.family: root.fontFamily
                                font.pixelSize: root.theme.fontSize
                                elide: Text.ElideRight
                                maximumLineCount: 1
                            }

                            Text {
                                width: parent.width
                                visible: text.length > 0
                                text: card.summaryText
                                textFormat: Text.PlainText
                                color: root.theme.text
                                font.family: root.fontFamily
                                font.pixelSize: root.theme.titleSize
                                font.bold: true
                                elide: Text.ElideRight
                                maximumLineCount: 1
                            }

                            Text {
                                width: parent.width
                                visible: text.length > 0
                                text: card.bodyText
                                textFormat: Text.PlainText
                                color: root.theme.muted
                                font.family: root.fontFamily
                                font.pixelSize: root.theme.fontSize
                                wrapMode: Text.Wrap
                                maximumLineCount: 4
                                elide: Text.ElideRight
                            }

                            Flow {
                                id: actionFlow

                                width: parent.width
                                visible: card.buttonActions.length > 0
                                spacing: 6

                                Repeater {
                                    model: card.buttonActions

                                    delegate: Rectangle {
                                        id: actionButton

                                        required property var modelData
                                        readonly property string labelText:
                                                root.actionLabel(actionButton.modelData)

                                        width: Math.min(actionFlow.width, actionLabel.implicitWidth + 16)
                                        height: Math.max(24, root.theme.fontSize + 12)
                                        radius: 4
                                        color: actionMouse.containsMouse
                                                ? root.theme.divider : "transparent"
                                        border.width: 1
                                        border.color: root.theme.divider

                                        Text {
                                            id: actionLabel

                                            anchors {
                                                fill: parent
                                                leftMargin: 8
                                                rightMargin: 8
                                            }
                                            text: actionButton.labelText
                                            textFormat: Text.PlainText
                                            color: card.critical
                                                    ? root.theme.accent : root.theme.text
                                            font.family: root.fontFamily
                                            font.pixelSize: root.theme.fontSize
                                            verticalAlignment: Text.AlignVCenter
                                            elide: Text.ElideRight
                                        }

                                        MouseArea {
                                            id: actionMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: root.invokeAction(card.entry, actionButton.modelData)
                                        }
                                    }
                                }
                            }
                        }

                        Rectangle {
                            id: closeButton

                            width: root.closeButtonSize
                            height: width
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
                                onClicked: root.dropEntry(card.entry, false)
                            }
                        }
                    }
                }
            }
        }
    }

    function textOf(note, key, max) {
        if (!note)
            return ""
        const value = note[key]
        return typeof value === "string" ? value.slice(0, max) : ""
    }

    function actionLabel(action) {
        if (!action)
            return ""
        const text = root.textOf(action, "text", 80).trim()
        if (text.length > 0)
            return text
        return root.textOf(action, "identifier", 80).trim() || "Action"
    }

    function enqueue(note) {
        if (!note)
            return
        note.tracked = true
        const timeout = root.timeoutFor(note)
        const entry = { note: note, expiresAt: timeout > 0 ? Date.now() + timeout : 0 }
        note.closed.connect(function(reason) { root.removeEntry(entry) })
        const next = root.entries.concat([entry])
        const overflow = next.slice(0, Math.max(0, next.length - root.maxVisible))
        root.entries = next.slice(overflow.length)
        for (let i = 0; i < overflow.length; ++i)
            root.dropEntry(overflow[i], true)
    }

    function timeoutFor(note) {
        if (!note)
            return root.defaultTimeoutMs
        // Decision-required critical popups stay up until answered or dismissed.
        if (note.urgency === NotificationUrgency.Critical && note.actions && note.actions.length > 0)
            return 0
        // Quickshell exposes expireTimeout in ms: -1 unspecified, 0 never expire.
        const requested = typeof note.expireTimeout === "number"
                && Number.isFinite(note.expireTimeout) ? note.expireTimeout : -1
        if (requested === 0)
            return 0
        const fallback = note.urgency === NotificationUrgency.Critical
                ? root.criticalTimeoutMs : root.defaultTimeoutMs
        return Math.max(root.minTimeoutMs,
                Math.min(requested > 0 ? requested : fallback, root.maxTimeoutMs))
    }

    function removeEntry(entry) {
        const next = []
        for (let i = 0; i < root.entries.length; ++i)
            if (root.entries[i] !== entry)
                next.push(root.entries[i])
        if (next.length !== root.entries.length)
            root.entries = next
    }

    function dropEntry(entry, expire) {
        const note = entry && entry.note
        if (!note)
            return
        root.removeEntry(entry)
        try {
            if (expire)
                note.expire()
            else
                note.dismiss()
        } catch (e) {
            // The client may have closed the notification concurrently.
        }
    }

    function invokeAction(entry, action) {
        const note = entry && entry.note
        if (!note || !action)
            return
        const resident = note.resident === true
        root.removeEntry(entry)
        try {
            action.invoke()
            // Without a history window, a resident notification has no remaining UI.
            if (resident)
                note.dismiss()
        } catch (e) {
            // The client may have closed the notification concurrently.
        }
    }

    function pruneExpired() {
        const now = Date.now()
        for (let i = root.entries.length - 1; i >= 0; --i) {
            const entry = root.entries[i]
            if (entry && entry.expiresAt > 0 && entry.expiresAt <= now)
                root.dropEntry(entry, true)
        }
    }

    function imageSource(entry) {
        if (!entry || !entry.note)
            return ""
        return imageUrlSource(entry.note.image) || appIconSource(entry.note.appIcon)
    }

    function imageUrlSource(value) {
        if (typeof value !== "string")
            return ""
        const source = value.trim()
        if (source.startsWith("image://qsimage/"))
            return /^image:\/\/qsimage\/\d+\/\d+$/.test(source) ? source : ""
        if (source.startsWith("image://icon/")) {
            const payload = source.slice("image://icon/".length)
            // Quickshell wraps non-file image-path hints (paths, theme names, data URIs).
            return safePathOrUri(payload) || appIconSource(payload)
        }
        return safePathOrUri(source)
    }

    function safePathOrUri(value) {
        if (typeof value !== "string")
            return ""
        const source = value.trim()
        if (!source)
            return ""
        if (source.startsWith("data:")) {
            if (source.length > maxDataUriLength)
                return ""
            return /^data:image\/(?:png|jpe?g|gif|webp|bmp);base64,/i.test(source) ? source : ""
        }
        if (source.length > 4096)
            return ""
        return source.startsWith("/") || source.startsWith("file:///") ? source : ""
    }

    function appIconSource(value) {
        if (typeof value !== "string")
            return ""
        const direct = safePathOrUri(value)
        if (direct.length > 0)
            return direct
        const name = value.trim()
        if (!/^[A-Za-z0-9._+-]{1,128}$/.test(name) || name.indexOf("..") !== -1)
            return ""
        return Quickshell.iconPath(name, true)
    }
}
