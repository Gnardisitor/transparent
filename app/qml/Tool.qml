import QtQuick
import QtQuick.Layouts

// One section of the tool panel
ColumnLayout {
    id: tool

    property string title
    property string iconName
    property bool active
    property bool last
    default property alias content: body.data

    spacing: 10

    RowLayout {
        spacing: 9
        Icon {
            icon: tool.iconName
            color: tool.active ? Theme.accentText : Theme.muted
        }
        Text {
            Layout.fillWidth: true
            text: tool.title
            color: Theme.text
            font.pixelSize: Theme.normal
            font.weight: Font.DemiBold
        }
    }
    ColumnLayout {
        id: body
        Layout.fillWidth: true
        spacing: 10
    }
    Rectangle {
        visible: !tool.last
        Layout.fillWidth: true
        Layout.topMargin: 8
        Layout.bottomMargin: 8
        implicitHeight: 1
        color: Theme.line
    }
}
