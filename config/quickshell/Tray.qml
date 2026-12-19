import QtQuick
import Quickshell
import Quickshell.Widgets
import Quickshell.Services.SystemTray
import "theme.js" as Theme

Row {
    id: tray

    property var theme: Theme

    spacing: Theme.traySpacing

    Repeater {
        model: SystemTray.items

        delegate: Rectangle {
            id: slot
            required property SystemTrayItem modelData

            width: Theme.traySlot
            height: Theme.traySlot
            radius: 4
            color: mouseArea.containsMouse ? tray.theme.divider : "transparent"

            QsMenuAnchor {
                id: menuAnchor
                menu: slot.modelData.menu
                anchor.item: slot
                anchor.edges: Edges.Bottom | Edges.Left
            }

            IconImage {
                anchors.centerIn: parent
                source: slot.modelData.icon
                width: Theme.trayIconSize
                height: Theme.trayIconSize
                asynchronous: true
            }

            MouseArea {
                id: mouseArea
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
                cursorShape: Qt.PointingHandCursor

                onClicked: (mouse) => {
                    const item = slot.modelData;
                    if (mouse.button === Qt.LeftButton) {
                        if (item.onlyMenu && item.hasMenu) {
                            menuAnchor.open();
                        } else {
                            item.activate();
                        }
                    } else if (mouse.button === Qt.RightButton && item.hasMenu) {
                        menuAnchor.open();
                    } else if (mouse.button === Qt.MiddleButton) {
                        item.secondaryActivate();
                    }
                }
            }
        }
    }
}
