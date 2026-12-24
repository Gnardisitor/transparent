import QtQuick
import QtQuick.Controls

ToolTip {
    id: tip

    delay: 500
    padding: 7
    font.pixelSize: Theme.small
    contentItem: Text {
        text: tip.text
        font: tip.font
        color: Theme.text
    }
    background: Rectangle {
        color: Theme.raised
        border.color: Theme.line
        radius: 6
    }
}
