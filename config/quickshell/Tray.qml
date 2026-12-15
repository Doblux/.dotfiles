// StatusNotifier icons: left click activates, middle click secondary action.
import QtQuick
import Quickshell.Services.SystemTray
import "theme.js" as Theme

Row {
    id: tray

    spacing: Theme.traySpacing

    Repeater {
        model: SystemTray.items

        delegate: Rectangle {
            id: slot

            required property SystemTrayItem modelData

            width: Theme.traySlot
            height: Theme.traySlot
            radius: 4
            color: hover.hovered ? Theme.divider : "transparent"

            Image {
                anchors.centerIn: parent
                source: slot.modelData.icon
                sourceSize: Qt.size(Theme.trayIconSize, Theme.trayIconSize)
                width: Theme.trayIconSize
                height: Theme.trayIconSize
                smooth: true
            }

            HoverHandler {
                id: hover
            }

            TapHandler {
                acceptedButtons: Qt.LeftButton
                onTapped: slot.modelData.activate()
            }

            TapHandler {
                acceptedButtons: Qt.MiddleButton
                onTapped: slot.modelData.secondaryActivate()
            }
        }
    }
}
