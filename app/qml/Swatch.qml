import QtQuick
import QtQuick.Controls

AbstractButton {
    id: swatch

    property color shade

    implicitWidth: 26
    implicitHeight: 26
    focusPolicy: Qt.TabFocus
    Accessible.name: shade.toString()
    background: Rectangle {
        radius: 13
        color: "transparent"
        border.width: swatch.checked || swatch.visualFocus ? 2 : 0
        border.color: Theme.accent
        Rectangle {
            anchors { fill: parent; margins: 4 }
            radius: 9
            color: swatch.shade
            border.color: Theme.dark ? "#50ffffff" : "#30000000"
        }
    }
}
