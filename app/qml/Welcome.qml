import QtQuick
import QtQuick.Layouts

Item {
    id: welcome

    property bool dropping
    signal openRequested()
    signal folderRequested()

    Rectangle {
        anchors { fill: parent; margins: 28 }
        radius: 22
        color: welcome.dropping ? Qt.alpha(Theme.accent, 0.12) : "transparent"
        border.width: 2
        border.color: welcome.dropping ? Theme.accent : Theme.line
        Behavior on color { ColorAnimation { duration: Theme.quick } }
    }
    ColumnLayout {
        anchors.centerIn: parent
        spacing: 0
        Image {
            Layout.alignment: Qt.AlignHCenter
            source: "qrc:/icon.png"
            sourceSize: Qt.size(76, 76)
        }
        Text {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 26
            text: welcome.dropping ? qsTr("Let go to open") : qsTr("Drop your photos here")
            color: Theme.text
            font.pixelSize: 24
            font.weight: Font.DemiBold
        }
        Text {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 10
            text: qsTr("Cut out subjects, erase objects, clean up noise, and enlarge.\nEverything runs on this computer.")
            color: Theme.muted
            font.pixelSize: 14
            lineHeight: 1.35
            horizontalAlignment: Text.AlignHCenter
        }
        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 28
            spacing: 10
            PushButton {
                primary: true
                implicitHeight: 40
                iconName: "open"
                text: qsTr("Open photos")
                onClicked: welcome.openRequested()
            }
            PushButton {
                implicitHeight: 40
                text: qsTr("Open a folder")
                onClicked: welcome.folderRequested()
            }
        }
        Text {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 18
            text: qsTr("or paste an image with Ctrl+V")
            color: Theme.muted
            font.pixelSize: Theme.small
        }
    }
}
