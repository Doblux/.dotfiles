// Three-zone layout: tags, centered title, media + audio + clipboard + tray + clock.
import QtQuick
import "theme.js" as Theme

Item {
    id: bar

    signal viewRequested(int tag)
    signal popupToggleRequested(string name)
    signal popupCloseRequested()

    property var state: ({})
    property string activePopup: ""
    readonly property var theme: bar.state.theme || Theme
    readonly property string preferredFont: theme.fontFamily
    readonly property string fallbackFont: theme.fontFallback
    // Resolve only when the font names actually change, not on every state update.
    readonly property string fontFamily:
        Qt.fontFamilies().indexOf(preferredFont) !== -1 ? preferredFont : fallbackFont

    Tags {
        id: tags

        anchors.left: parent.left
        anchors.leftMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        sel: bar.state.sel || 0
        occ: bar.state.occ || 0
        model: bar.state.tags || []
        theme: bar.theme
        fontFamily: bar.fontFamily
        onViewRequested: (tag) => bar.viewRequested(tag)
    }

    Row {
        id: rightZone

        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        spacing: 10

        Media {
            anchors.verticalCenter: parent.verticalCenter
            theme: bar.theme
            fontFamily: bar.fontFamily
            open: bar.activePopup === "media"
            onToggleRequested: bar.popupToggleRequested("media")
            onCloseRequested: bar.popupCloseRequested()
        }

        Audio {
            anchors.verticalCenter: parent.verticalCenter
            theme: bar.theme
            fontFamily: bar.fontFamily
            open: bar.activePopup === "audio"
            onToggleRequested: bar.popupToggleRequested("audio")
            onCloseRequested: bar.popupCloseRequested()
        }

        Clipboard {
            anchors.verticalCenter: parent.verticalCenter
            theme: bar.theme
            fontFamily: bar.fontFamily
            open: bar.activePopup === "clipboard"
            onToggleRequested: bar.popupToggleRequested("clipboard")
            onCloseRequested: bar.popupCloseRequested()
        }

        Tray {
            theme: bar.theme
        }

        Clock {
            id: clock

            theme: bar.theme
            fontFamily: bar.fontFamily
        }
    }

    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: parent.verticalCenter
        width: Math.max(0, parent.width - 2 * Math.max(tags.width, rightZone.width) - 40)
        text: bar.state.title || ""
        textFormat: Text.PlainText
        color: bar.theme.text
        font.family: bar.fontFamily
        font.pixelSize: bar.theme.titleSize
        elide: Text.ElideRight
        horizontalAlignment: Text.AlignHCenter
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: bar.theme.divider
    }
}
