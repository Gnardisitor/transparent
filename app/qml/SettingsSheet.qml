import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

Sheet {
    id: sheet

    readonly property ModelStore models: Editor.models
    property string importError

    title: qsTr("Settings")
    width: Math.min(620, parent ? parent.width - 48 : 620)
    height: Math.min(680, parent ? parent.height - 48 : 680)

    FileDialog {
        id: importDialog
        nameFilters: [qsTr("Models (*.onnx)")]
        onAccepted: sheet.importError = sheet.models.import(selectedFile)
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 16

        ColumnLayout {
            spacing: 4
            Toggle {
                Layout.fillWidth: true
                text: qsTr("Use the graphics card")
                checked: Editor.useGpu
                onToggled: Editor.useGpu = checked
            }
            Text {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                maximumLineCount: 4
                elide: Text.ElideRight
                color: Editor.gpuProblem ? Theme.danger : Theme.muted
                font.pixelSize: Theme.small
                text: Editor.gpuProblem || qsTr("Much faster than the processor on almost every computer.")
            }
        }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: Theme.line
        }
        RowLayout {
            Text {
                text: qsTr("Models")
                color: Theme.text
                font.pixelSize: Theme.normal
                font.weight: Font.DemiBold
            }
            Text {
                Layout.fillWidth: true
                text: qsTr("%1 on disk").arg(Editor.formatBytes(sheet.models.installedBytes))
                color: Theme.muted
                font.pixelSize: Theme.small
            }
            PushButton {
                iconName: "add"
                text: qsTr("Add a model")
                onClicked: importDialog.open()
            }
        }
        Text {
            visible: sheet.importError
            Layout.fillWidth: true
            text: sheet.importError
            color: Theme.danger
            font.pixelSize: Theme.small
            wrapMode: Text.Wrap
        }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 6
            boundsBehavior: Flickable.StopAtBounds
            model: sheet.models
            ScrollBar.vertical: ScrollBar {}

            section.property: "task"
            section.delegate: Item {
                id: heading
                required property string section
                readonly property var titles: ({
                    inpaint: qsTr("Erase objects"), restore: qsTr("Clean up"),
                    segment: qsTr("Find the subject, for background tools"),
                    matte: qsTr("Refine edges, for background tools"),
                    depth: qsTr("Measure distance, for background blur"), upscale: qsTr("Enlarge")
                })
                width: list.width - 12
                height: 34
                Text {
                    anchors { left: parent.left; bottom: parent.bottom; bottomMargin: 8 }
                    text: heading.titles[heading.section]
                    color: Theme.accentText
                    font.pixelSize: Theme.small
                    font.weight: Font.DemiBold
                }
            }

            delegate: Rectangle {
                id: row
                required property string key
                required property string name
                required property string summary
                required property string license
                required property string task
                required property double bytes
                required property bool installed
                required property double progress
                required property string error
                readonly property bool selectable: task === "segment" || task === "upscale"
                readonly property bool selected: key === Editor.segmentModel || key === Editor.upscaleModel

                width: list.width - 12
                height: details.implicitHeight + 22
                radius: Theme.radius
                color: Theme.raised

                RowLayout {
                    anchors { fill: parent; leftMargin: 14; rightMargin: 10 }
                    spacing: 10
                    ColumnLayout {
                        id: details
                        spacing: 3
                        Text {
                            text: row.name
                            color: Theme.text
                            font.pixelSize: Theme.normal
                        }
                        Text {
                            Layout.fillWidth: true
                            text: row.error || row.summary
                            color: row.error ? Theme.danger : Theme.muted
                            font.pixelSize: Theme.small
                            elide: Text.ElideRight
                        }
                        Text {
                            Layout.fillWidth: true
                            text: Editor.formatBytes(row.bytes) + "  ·  " + row.license
                            color: Theme.muted
                            font.pixelSize: 11
                            elide: Text.ElideRight
                        }
                    }
                    ProgressLine {
                        visible: row.progress >= 0
                        value: row.progress
                    }
                    PushButton {
                        visible: row.progress >= 0
                        flat: true
                        iconName: "close"
                        tip: qsTr("Stop the download")
                        onClicked: sheet.models.cancel(row.key)
                    }
                    PushButton {
                        visible: row.installed && row.selectable
                        flat: true
                        checked: row.selected
                        text: row.selected ? qsTr("In use") : qsTr("Use")
                        onClicked: {
                            if (row.task === "segment")
                                Editor.segmentModel = row.key
                            else
                                Editor.upscaleModel = row.key
                        }
                    }
                    PushButton {
                        visible: row.installed
                        flat: true
                        iconName: "trash"
                        tip: qsTr("Delete from this computer")
                        onClicked: sheet.models.remove(row.key)
                    }
                    PushButton {
                        visible: !row.installed && row.progress < 0
                        flat: true
                        iconName: "download"
                        tip: qsTr("Download")
                        onClicked: sheet.models.install(row.key)
                    }
                }
            }
        }
        Text {
            Layout.fillWidth: true
            text: qsTr("Transparent %1, free software under the GPL. Your photos never leave this computer.").arg(Application.version)
            color: Theme.muted
            font.pixelSize: 11
            wrapMode: Text.WordWrap
        }
    }
}
