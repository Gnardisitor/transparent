import QtQuick

// A rounded bar that floats over the canvas
Rectangle {
    default property alias content: row.data

    implicitWidth: row.implicitWidth + 8
    implicitHeight: 42
    radius: 12
    color: Theme.panel
    border.color: Theme.line

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 2
    }
}
