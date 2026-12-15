// Tag chips: dim when empty, rose when occupied, accent when focused.
// A left click asks dwm to view that tag.
import QtQuick
import "theme.js" as Theme

Row {
    id: tags

    signal viewRequested(int tag)

    property int sel: 0
    property int occ: 0
    property var model: []
    property string fontFamily: Theme.fontFamily

    spacing: 2

    Repeater {
        model: tags.model

        delegate: Rectangle {
            id: chip

            required property int index
            required property var modelData

            readonly property bool focused: (tags.sel & (1 << index)) !== 0
            readonly property bool busy: (tags.occ & (1 << index)) !== 0

            width: Math.max(22, label.implicitWidth + 12)
            height: 20
            radius: 4
            color: focused ? Theme.accent : mouse.containsMouse ? Theme.divider : "transparent"

            Text {
                id: label

                anchors.centerIn: parent
                text: chip.modelData
                textFormat: Text.PlainText
                color: chip.focused ? Theme.accentText : chip.busy ? Theme.occupied : Theme.muted
                font.family: tags.fontFamily
                font.pixelSize: Theme.fontSize
                font.bold: chip.focused
            }

            MouseArea {
                id: mouse

                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: tags.viewRequested(chip.index + 1)
            }
        }
    }
}
