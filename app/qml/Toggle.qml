import QtQuick
import QtQuick.Controls

// A label on the left and a switch on the right
AbstractButton {
    id: toggle

    checkable: true
    implicitHeight: 28
    font.pixelSize: Theme.normal
    focusPolicy: Qt.TabFocus
    Accessible.role: Accessible.CheckBox
    Accessible.name: text

    contentItem: Item {
        Text {
            anchors { left: parent.left; right: track.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
            text: toggle.text
            font: toggle.font
            color: Theme.text
            elide: Text.ElideRight
        }
        Rectangle {
            id: track
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            width: 36
            height: 20
            radius: 10
            color: toggle.checked ? Theme.accent : (toggle.hovered ? Theme.hover : Theme.raised)
            border.width: toggle.visualFocus ? 2 : (toggle.checked ? 0 : 1)
            border.color: toggle.visualFocus ? Theme.accentText : Theme.line
            Behavior on color { ColorAnimation { duration: Theme.quick } }
            Rectangle {
                x: toggle.checked ? 18 : 2
                y: 2
                width: 16
                height: 16
                radius: 8
                color: toggle.checked ? "white" : Theme.muted
                Behavior on x { NumberAnimation { duration: Theme.quick; easing.type: Easing.OutCubic } }
            }
        }
    }
}
