import QtQuick
import QtQuick.Controls

// A labelled slider. Reports a new value on release, so that a drag starts one job and not many.
Item {
    id: amount

    property string label
    property real value
    property real from: 0
    property real to: 1
    property string shown: Math.round(slider.value * 100) + "%"
    signal chosen(real value)

    implicitHeight: 44

    Text {
        text: amount.label
        color: Theme.muted
        font.pixelSize: Theme.small
    }
    Text {
        anchors.right: parent.right
        text: amount.shown
        color: Theme.muted
        font.pixelSize: Theme.small
        font.features: ({ "tnum": 1 })
    }
    Slider {
        id: slider
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 24
        padding: 0
        from: amount.from
        to: amount.to
        value: amount.value
        focusPolicy: Qt.TabFocus
        Accessible.name: amount.label
        onPressedChanged: if (!pressed) commit()
        onMoved: if (!pressed) commit()

        function commit() {
            if (value !== amount.value)
                amount.chosen(value)
            value = Qt.binding(() => amount.value)
        }

        background: Rectangle {
            y: (slider.height - height) / 2
            width: slider.width
            height: 4
            radius: 2
            color: Theme.hover
            Rectangle {
                width: slider.visualPosition * (parent.width - 16) + 8
                height: parent.height
                radius: 2
                color: Theme.accent
            }
        }
        handle: Rectangle {
            x: slider.visualPosition * (slider.width - width)
            y: (slider.height - height) / 2
            width: 16
            height: 16
            radius: 8
            color: "white"
            border.width: slider.visualFocus ? 3 : 1
            border.color: slider.visualFocus || slider.pressed ? Theme.accent : "#40000000"
        }
    }
}
