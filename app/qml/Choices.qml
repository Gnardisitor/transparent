import QtQuick
import QtQuick.Controls

// A row of options where exactly one is active
Rectangle {
    id: choices

    // Objects with text and value
    property var options: []
    property var value
    property string name
    signal chosen(var value)

    implicitHeight: 34
    radius: 8
    color: Theme.raised
    Accessible.role: Accessible.Grouping
    Accessible.name: name

    readonly property int index: options.findIndex(option => option.value === value)
    readonly property real step: (width - 4) / Math.max(options.length, 1)

    Rectangle {
        visible: choices.index >= 0
        x: 2 + choices.index * choices.step
        y: 2
        width: choices.step
        height: parent.height - 4
        radius: 6
        color: Theme.dark ? "#3c4049" : "white"
        border.color: Theme.line
        Behavior on x { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
    }
    Row {
        anchors { fill: parent; margins: 2 }
        Repeater {
            model: choices.options
            AbstractButton {
                id: option
                required property var modelData
                readonly property bool active: modelData.value === choices.value

                width: choices.step
                height: parent.height
                focusPolicy: Qt.TabFocus
                Accessible.role: Accessible.RadioButton
                Accessible.name: modelData.text
                Accessible.checked: active
                onClicked: choices.chosen(modelData.value)
                background: Rectangle {
                    color: "transparent"
                    radius: 6
                    border.width: option.visualFocus ? 2 : 0
                    border.color: Theme.accentText
                }
                contentItem: Text {
                    text: option.modelData.text
                    color: option.active || option.hovered ? Theme.text : Theme.muted
                    font.pixelSize: Theme.normal
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                }
            }
        }
    }
}
