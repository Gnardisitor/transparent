import QtQuick
import QtQuick.Controls

// A dialog in the middle of the window
Popup {
    id: sheet

    property string title
    default property alias content: holder.data

    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true
    padding: 22
    topPadding: 60
    Overlay.modal: Rectangle { color: "#90000000" }
    background: Rectangle {
        radius: 16
        color: Theme.panel
        border.color: Theme.line
        Text {
            x: 22
            y: 21
            text: sheet.title
            color: Theme.text
            font.pixelSize: 17
            font.weight: Font.DemiBold
        }
        PushButton {
            anchors { right: parent.right; top: parent.top; margins: 14 }
            flat: true
            iconName: "close"
            tip: qsTr("Close")
            onClicked: sheet.close()
        }
    }
    contentItem: Item {
        id: holder
        implicitWidth: children.length ? children[0].implicitWidth : 0
        implicitHeight: children.length ? children[0].implicitHeight : 0
    }
    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.quick }
        NumberAnimation { property: "scale"; from: 0.97; to: 1; duration: 160; easing.type: Easing.OutCubic }
    }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: 90 } }
}
