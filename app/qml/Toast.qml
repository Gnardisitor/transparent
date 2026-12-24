import QtQuick
import QtQuick.Layouts

Rectangle {
    id: toast

    property string message
    property bool isError
    property url target

    function show(text, error, file) {
        message = text
        isError = error
        target = file
        opacity = 1
        timer.interval = error ? 9000 : 5000
        timer.restart()
    }

    implicitWidth: Math.min(row.implicitWidth + 24, 560)
    implicitHeight: row.implicitHeight + 16
    radius: 12
    color: Theme.panel
    border.color: Theme.line
    opacity: 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: 160 } }
    Accessible.role: Accessible.AlertMessage
    Accessible.name: message

    Timer {
        id: timer
        onTriggered: toast.opacity = 0
    }
    RowLayout {
        id: row
        anchors { fill: parent; leftMargin: 14; rightMargin: 8 }
        spacing: 10
        Icon {
            icon: toast.isError ? "warning" : "check"
            color: toast.isError ? Theme.danger : Theme.good
        }
        Text {
            Layout.fillWidth: true
            Layout.maximumWidth: 420
            text: toast.message
            color: Theme.text
            font.pixelSize: Theme.normal
            wrapMode: Text.Wrap
        }
        PushButton {
            visible: toast.target.toString()
            flat: true
            text: qsTr("Show folder")
            tint: Theme.accentText
            onClicked: Editor.showInFolder(toast.target)
        }
        PushButton {
            flat: true
            iconName: "close"
            tip: qsTr("Dismiss")
            onClicked: toast.opacity = 0
        }
    }
}
