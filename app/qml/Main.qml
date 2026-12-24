import QtCore
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs

ApplicationWindow {
    id: window

    property bool comparing: true
    readonly property bool hasPhoto: Editor.current >= 0

    width: 1240
    height: 800
    minimumWidth: 860
    minimumHeight: 600
    visible: true
    title: hasPhoto ? Editor.name : ""
    color: Theme.canvas

    Settings {
        category: "window"
        property alias width: window.width
        property alias height: window.height
        property alias comparing: window.comparing
    }

    Connections {
        target: Editor
        function onNotice(text, isError, file) { toast.show(text, isError, file) }
        function onCurrentChanged() { panel.brush = -1 }
    }

    FileDialog {
        id: openDialog
        fileMode: FileDialog.OpenFiles
        nameFilters: [qsTr("Images") + " (" + Editor.readableExtensions().map(e => "*." + e).join(" ") + ")"]
        onAccepted: Editor.open(selectedFiles)
    }
    FolderDialog {
        id: folderDialog
        onAccepted: Editor.open([selectedFolder])
    }
    ExportSheet { id: exportSheet }
    SettingsSheet { id: settingsSheet }

    Shortcut { sequences: [StandardKey.Open]; onActivated: openDialog.open() }
    Shortcut { sequences: [StandardKey.Paste]; onActivated: Editor.paste() }
    Shortcut { sequences: [StandardKey.Copy]; enabled: window.hasPhoto; onActivated: Editor.copyResult() }
    Shortcut { sequences: [StandardKey.Save, "Ctrl+E"]; enabled: window.hasPhoto && !Editor.exporting; onActivated: exportSheet.open() }
    Shortcut { sequences: [StandardKey.Close]; enabled: window.hasPhoto; onActivated: Editor.close(Editor.current) }
    Shortcut { sequences: [StandardKey.Undo]; enabled: panel.brush >= 0; onActivated: Editor.undoStroke(panel.brush) }
    Shortcut { sequence: "Ctrl+,"; onActivated: settingsSheet.open() }
    Shortcut { sequence: "Escape"; enabled: panel.brush >= 0; onActivated: panel.brush = -1 }
    Shortcut { sequences: ["+", "="]; onActivated: canvas.zoomBy(1.25) }
    Shortcut { sequence: "-"; onActivated: canvas.zoomBy(0.8) }
    Shortcut { sequence: "F"; onActivated: canvas.fit() }
    Shortcut { sequence: "1"; onActivated: canvas.zoomTo(1) }
    Shortcut { sequence: "W"; onActivated: window.comparing = !window.comparing }
    Shortcut { sequence: "["; enabled: panel.brush >= 0; onActivated: panel.brushSize = Math.max(8, panel.brushSize - 8) }
    Shortcut { sequence: "]"; enabled: panel.brush >= 0; onActivated: panel.brushSize = Math.min(200, panel.brushSize + 8) }
    Shortcut { sequence: "Left"; enabled: Editor.current > 0; onActivated: Editor.current -= 1 }
    Shortcut { sequence: "Right"; enabled: window.hasPhoto; onActivated: Editor.current += 1 }

    Welcome {
        anchors.fill: parent
        visible: !window.hasPhoto
        dropping: drop.containsDrag
        onOpenRequested: openDialog.open()
        onFolderRequested: folderDialog.open()
    }

    Item {
        id: stage
        anchors { left: parent.left; top: parent.top; right: panel.left; bottom: strip.top }
        visible: window.hasPhoto

        ImageCanvas {
            id: canvas
            anchors.fill: parent
            margin: 64
            onCentreChanged: Editor.lookAt(centre)
            comparing: window.comparing && panel.brush < 0
            before: Editor.before
            after: Editor.after
            showBefore: compareKey.pressed
            brushing: panel.brush >= 0 && !Editor.exporting
            brushSize: panel.brushSize
            brushColour: panel.brush === Editor.KeepBrush ? "#22c55e" : "#ff4d4d"
            onBrushSizeChanged: panel.brushSize = brushSize
            onStroked: (points, width) => Editor.stroke(panel.brush, points, width)
        }

        Item {
            id: divider
            readonly property rect area: canvas.imageRect
            readonly property bool wanted: canvas.comparing && !compareKey.pressed && !Editor.after.empty && panel.brush < 0
            visible: wanted
            x: area.x + area.width * canvas.split - width / 2
            y: Math.max(area.y, 0)
            width: 28
            height: Math.min(area.y + area.height, stage.height) - y

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 2
                height: parent.height
                color: "white"
            }
            Rectangle {
                anchors.centerIn: parent
                width: 30
                height: 30
                radius: 15
                color: "white"
                border.color: "#30000000"
                Icon {
                    anchors.centerIn: parent
                    icon: "compare"
                    sourceSize: Qt.size(16, 16)
                    color: "#1b1d21"
                }
            }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.SplitHCursor
                preventStealing: true
                onPositionChanged: mouse => {
                    const x = mapToItem(stage, mouse.x, 0).x
                    canvas.split = (x - divider.area.x) / divider.area.width
                }
            }
        }
        Repeater {
            model: [qsTr("Before"), qsTr("After")]
            Rectangle {
                required property string modelData
                required property int index
                visible: divider.visible && divider.area.width > 220
                x: index === 0 ? Math.max(divider.area.x, 0) + 10
                               : Math.min(divider.area.x + divider.area.width, stage.width) - width - 10
                y: Math.max(divider.area.y, 56) + 10
                width: label.implicitWidth + 16
                height: 22
                radius: 11
                color: "#90000000"
                Text {
                    id: label
                    anchors.centerIn: parent
                    text: parent.modelData
                    color: "white"
                    font.pixelSize: 11
                }
            }
        }

        Floating {
            anchors { left: parent.left; top: parent.top; margins: 12 }
            PushButton { flat: true; iconName: "add"; tip: qsTr("Open more photos (Ctrl+O)"); onClicked: openDialog.open() }
            Text {
                height: 34
                width: Math.min(implicitWidth, Math.max(80, stage.width - 370))
                leftPadding: 6
                rightPadding: 6
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideMiddle
                text: Editor.name + (Editor.before.empty ? "" : "   " + Editor.before.width + " × " + Editor.before.height)
                color: Theme.muted
                font.pixelSize: Theme.normal
            }
            PushButton { flat: true; iconName: "close"; tip: qsTr("Close this photo (Ctrl+W)"); onClicked: Editor.close(Editor.current) }
        }

        Floating {
            anchors { right: parent.right; top: parent.top; margins: 12 }
            PushButton {
                flat: true
                iconName: "undo"
                text: qsTr("Start over")
                enabled: Editor.edited
                onClicked: {
                    panel.brush = -1
                    Editor.resetEdits()
                }
            }
            PushButton { flat: true; iconName: "settings"; tip: qsTr("Settings (Ctrl+,)"); onClicked: settingsSheet.open() }
        }

        Floating {
            anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; margins: 12 }
            PushButton { flat: true; iconName: "minus"; tip: qsTr("Zoom out (-)"); onClicked: canvas.zoomBy(0.8) }
            PushButton {
                flat: true
                implicitWidth: 60
                text: Math.round(canvas.zoom * 100) + "%"
                onClicked: canvas.zoomTo(1)
                Accessible.name: qsTr("Zoom to actual size")
            }
            PushButton { flat: true; iconName: "add"; tip: qsTr("Zoom in (+)"); onClicked: canvas.zoomBy(1.25) }
            PushButton { flat: true; iconName: "fit"; tip: qsTr("Fit to window (F)"); checked: canvas.fitted; onClicked: canvas.fit() }
            PushButton {
                flat: true
                iconName: "compare"
                tip: qsTr("Slide between before and after (W)")
                checked: window.comparing
                enabled: !Editor.after.empty
                onClicked: window.comparing = !window.comparing
            }
            PushButton {
                id: compareKey
                flat: true
                text: qsTr("Hold for original")
                enabled: !Editor.after.empty
            }
        }

        Floating {
            anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 66 }
            enabled: opacity > 0
            opacity: Editor.rendering || Editor.exporting ? 1 : 0
            Behavior on opacity {
                SequentialAnimation {
                    // Quick edits finish without a flash of the progress bar
                    PauseAnimation { duration: Editor.rendering ? 180 : 0 }
                    NumberAnimation { duration: 120 }
                }
            }
            Text {
                height: 34
                leftPadding: 10
                rightPadding: 6
                verticalAlignment: Text.AlignVCenter
                color: Theme.text
                font.pixelSize: Theme.normal
                text: {
                    const step = Editor.stage || qsTr("Starting")
                    if (Editor.exporting && Editor.exportCount > 1)
                        return qsTr("%1 of %2: %3").arg(Editor.exportIndex + 1).arg(Editor.exportCount).arg(step)
                    return step
                }
            }
            ProgressLine {
                anchors.verticalCenter: parent.verticalCenter
                value: Editor.exporting && Editor.exportCount > 1
                       ? (Editor.exportIndex + Editor.progress) / Editor.exportCount : Editor.progress
            }
            PushButton {
                flat: true
                iconName: "close"
                tip: qsTr("Stop")
                onClicked: Editor.exporting ? Editor.cancelExport() : Editor.cancelRender()
            }
        }
        Rectangle {
            anchors { fill: parent; margins: 12 }
            visible: drop.containsDrag
            radius: 16
            color: Qt.alpha(Theme.accent, 0.15)
            border.width: 2
            border.color: Theme.accent
        }
    }

    ToolPanel {
        id: panel
        anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
        width: 316
        visible: window.hasPhoto
        enabled: !Editor.exporting
        onExportRequested: exportSheet.open()
        Rectangle {
            width: 1
            height: parent.height
            color: Theme.line
        }
    }
    Filmstrip {
        id: strip
        anchors { left: parent.left; right: panel.left; bottom: parent.bottom }
        visible: window.hasPhoto && photos > 1
        height: visible ? implicitHeight : 0
        enabled: !Editor.exporting
    }
    PushButton {
        anchors { right: parent.right; top: parent.top; margins: 44 }
        visible: !window.hasPhoto
        flat: true
        iconName: "settings"
        tip: qsTr("Settings (Ctrl+,)")
        onClicked: settingsSheet.open()
    }
    Toast {
        id: toast
        anchors { horizontalCenter: stage.horizontalCenter; top: parent.top; topMargin: 64 }
    }
    DropArea {
        id: drop
        anchors.fill: parent
        keys: ["text/uri-list"]
        onDropped: event => {
            if (event.hasUrls) {
                Editor.open(event.urls)
                event.acceptProposedAction()
            }
        }
    }
}
