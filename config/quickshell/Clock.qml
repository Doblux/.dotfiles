// HH:mm, re-evaluated only when the minute changes.
import QtQuick
import Quickshell
import "theme.js" as Theme

Item {
    id: clock

    property string fontFamily: Theme.fontFamily

    implicitWidth: label.implicitWidth
    implicitHeight: label.implicitHeight

    SystemClock {
        id: sysClock
        precision: SystemClock.Minutes
    }

    Text {
        id: label

        anchors.centerIn: parent
        text: Qt.formatTime(sysClock.date, "HH:mm")
        color: Theme.text
        font.family: clock.fontFamily
        font.pixelSize: Theme.fontSize
        font.bold: true
    }
}
