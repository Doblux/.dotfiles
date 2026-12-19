// Tag chips: muted when empty, occupied color when busy, accent when focused.
// A left click asks dwm to view that tag.
import QtQuick
import "theme.js" as Theme

Row {
    id: tags

    signal viewRequested(int tag)

    property int sel: 0
    property int occ: 0
    property var model: []
    property var theme: Theme
    property string fontFamily: theme.fontFamily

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
            color: focused ? tags.theme.accent : mouse.containsMouse ? tags.theme.divider : "transparent"

            Text {
                id: label

                anchors.centerIn: parent
                text: chip.modelData
                textFormat: Text.PlainText
                color: chip.focused ? tags.theme.accentText : chip.busy ? tags.theme.occupied : tags.theme.muted
                font.family: tags.fontFamily
                font.pixelSize: tags.theme.fontSize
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
