// HH:mm, re-evaluated only when the minute changes.
import QtQuick
import Quickshell
import "theme.js" as Theme

Item {
    id: clock

    property var theme: Theme
    property string fontFamily: theme.fontFamily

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
        color: clock.theme.text
        font.family: clock.fontFamily
        font.pixelSize: clock.theme.fontSize
        font.bold: true
    }
}
