import QtQuick

Rectangle {
    property real value

    implicitWidth: 120
    implicitHeight: 4
    radius: 2
    color: Theme.hover
    Accessible.role: Accessible.ProgressBar

    Rectangle {
        width: parent.width * Math.max(0, Math.min(1, parent.value))
        height: parent.height
        radius: 2
        color: Theme.accent
        Behavior on width { NumberAnimation { duration: 150 } }
    }
}
