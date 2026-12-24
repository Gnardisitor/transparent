import QtQuick
import QtQuick.Controls

// With an icon and no text it becomes square, tip then names it
AbstractButton {
    id: button

    property string iconName
    property string tip
    property bool primary
    property bool flat
    property color tint: primary ? "white" : (checked ? Theme.accentText : Theme.text)

    implicitHeight: 34
    implicitWidth: text ? row.implicitWidth + 28 : 34
    opacity: enabled ? 1 : 0.4
    font.pixelSize: Theme.normal
    font.weight: primary ? Font.DemiBold : Font.Normal
    focusPolicy: Qt.TabFocus
    Accessible.name: text || tip

    background: Rectangle {
        radius: 8
        color: {
            if (button.primary)
                return button.hovered && !button.down ? Theme.accentHover : Theme.accent
            if (button.checked)
                return Qt.alpha(Theme.accent, 0.18)
            if (button.hovered)
                return Theme.hover
            return button.flat ? "transparent" : Theme.raised
        }
        border.width: button.visualFocus ? 2 : 0
        border.color: Theme.accentText
        Behavior on color { ColorAnimation { duration: Theme.quick } }
    }
    contentItem: Item {
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 7
            Icon {
                visible: button.iconName
                icon: button.iconName
                color: button.tint
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                visible: button.text
                text: button.text
                font: button.font
                color: button.tint
                anchors.verticalCenter: parent.verticalCenter
            }
        }
    }
    Tip {
        visible: button.hovered && button.tip
        text: button.tip
    }
}
