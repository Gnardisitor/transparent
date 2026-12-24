import QtQuick
import QtQuick.Controls

Rectangle {
    id: strip

    readonly property int photos: list.count

    implicitHeight: 92
    color: Theme.panel

    Rectangle {
        width: parent.width
        height: 1
        color: Theme.line
    }
    ListView {
        id: list
        anchors { fill: parent; leftMargin: 14; rightMargin: 14; topMargin: 12; bottomMargin: 12 }
        orientation: ListView.Horizontal
        spacing: 8
        clip: true
        model: Editor.photos
        currentIndex: Editor.current
        highlightMoveDuration: 200
        ScrollBar.horizontal: ScrollBar {}

        delegate: AbstractButton {
            id: tile
            required property int index
            required property string name
            required property url url
            required property int photoState
            required property string error
            readonly property bool current: index === Editor.current

            width: 68
            height: 68
            onClicked: Editor.current = index
            Accessible.name: name
            Tip {
                visible: tile.hovered
                text: tile.error || tile.name
            }

            background: Rectangle {
                radius: 9
                color: Theme.raised
                border.width: 2
                border.color: tile.current ? Theme.accent : (tile.hovered ? Theme.hover : "transparent")
            }
            contentItem: Item {
                Image {
                    anchors { fill: parent; margins: 4 }
                    source: tile.url
                    sourceSize: Qt.size(128, 128)
                    asynchronous: true
                    autoTransform: true
                    fillMode: Image.PreserveAspectCrop
                }
                Rectangle {
                    visible: tile.photoState > 0
                    anchors { right: parent.right; bottom: parent.bottom; margins: 6 }
                    width: 18
                    height: 18
                    radius: 9
                    color: tile.photoState === 1 ? "#1f8a4c" : "#c93329"
                    Icon {
                        anchors.centerIn: parent
                        icon: tile.photoState === 1 ? "check" : "warning"
                        sourceSize: Qt.size(12, 12)
                        color: "white"
                    }
                }
                AbstractButton {
                    visible: tile.hovered
                    anchors { right: parent.right; top: parent.top; margins: 5 }
                    width: 20
                    height: 20
                    Accessible.name: qsTr("Close %1").arg(tile.name)
                    onClicked: Editor.close(tile.index)
                    background: Rectangle {
                        radius: 10
                        color: "#c0000000"
                    }
                    contentItem: Item {
                        Icon {
                            anchors.centerIn: parent
                            icon: "close"
                            sourceSize: Qt.size(12, 12)
                            color: "white"
                        }
                    }
                }
            }
        }
    }
}
