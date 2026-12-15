// Three-zone layout: tags, centered title, tray + clock.
import QtQuick
import "theme.js" as Theme

Item {
    id: bar

    signal viewRequested(int tag)

    property var state: ({})
    // Resolve once at startup: OpenMono if installed, otherwise the mono alias.
    readonly property string fontFamily:
        Qt.fontFamilies().indexOf(Theme.fontFamily) !== -1 ? Theme.fontFamily : Theme.fontFallback

    Tags {
        id: tags

        anchors.left: parent.left
        anchors.leftMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        sel: bar.state.sel || 0
        occ: bar.state.occ || 0
        model: bar.state.tags || []
        fontFamily: bar.fontFamily
        onViewRequested: (tag) => bar.viewRequested(tag)
    }

    Row {
        id: rightZone

        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        spacing: 10

        Tray {}

        Clock {
            id: clock

            fontFamily: bar.fontFamily
        }
    }

    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: parent.verticalCenter
        width: Math.max(0, parent.width - 2 * Math.max(tags.width, rightZone.width) - 40)
        text: bar.state.title || ""
        textFormat: Text.PlainText
        color: Theme.text
        font.family: bar.fontFamily
        font.pixelSize: Theme.titleSize
        elide: Text.ElideRight
        horizontalAlignment: Text.AlignHCenter
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: Theme.divider
    }
}
