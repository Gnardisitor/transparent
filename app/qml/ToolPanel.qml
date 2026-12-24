import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

Rectangle {
    id: panel

    // The active brush, or -1
    property int brush: -1
    property alias brushSize: brushAmount.value
    readonly property ModelStore models: Editor.models
    signal exportRequested()

    function ready(model) {
        return models.revision >= 0 && models.isInstalled(model)
    }
    function pick(newBrush) {
        brush = brush === newBrush ? -1 : newBrush
    }

    color: Theme.panel

    ColorDialog {
        id: colourDialog
        selectedColor: Editor.backgroundColour
        onAccepted: Editor.backgroundColour = selectedColor
    }

    Flickable {
        id: scroll
        anchors { left: parent.left; right: parent.right; top: parent.top; bottom: footer.top }
        contentHeight: tools.implicitHeight + 36
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: scroll.contentHeight > scroll.height ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }

        ColumnLayout {
            id: tools
            x: 18
            y: 18
            width: panel.width - 36
            spacing: 8

            Tool {
                title: qsTr("Erase objects")
                iconName: "erase"
                active: Editor.hasEraseStrokes

                ModelNeeded {
                    visible: !installed && (panel.brush === Editor.EraseBrush || Editor.hasEraseStrokes)
                    models: ["lama-inpaint"]
                    reason: qsTr("Erasing needs a model that fills in what was behind the object.")
                }
                RowLayout {
                    spacing: 6
                    PushButton {
                        Layout.fillWidth: true
                        iconName: "brush"
                        text: panel.brush === Editor.EraseBrush ? qsTr("Done") : qsTr("Paint over objects")
                        checked: panel.brush === Editor.EraseBrush
                        onClicked: panel.pick(Editor.EraseBrush)
                    }
                    PushButton {
                        visible: Editor.hasEraseStrokes
                        iconName: "undo"
                        tip: qsTr("Undo the last stroke")
                        onClicked: Editor.undoStroke(Editor.EraseBrush)
                    }
                    PushButton {
                        visible: Editor.hasEraseStrokes
                        iconName: "trash"
                        tip: qsTr("Bring everything back")
                        onClicked: Editor.clearStrokes(Editor.EraseBrush)
                    }
                }
            }

            Tool {
                title: qsTr("Clean up")
                iconName: "clean"
                active: Editor.denoise

                Toggle {
                    Layout.fillWidth: true
                    text: qsTr("Remove noise and JPEG artifacts")
                    checked: Editor.denoise
                    onToggled: Editor.denoise = checked
                }
                ModelNeeded {
                    visible: Editor.denoise && !installed
                    models: ["scunet-denoise"]
                    reason: qsTr("Cleaning up needs its model first.")
                }
                Amount {
                    visible: Editor.denoise && panel.ready("scunet-denoise")
                    Layout.fillWidth: true
                    label: qsTr("Strength")
                    value: Editor.denoiseStrength
                    onChosen: value => Editor.denoiseStrength = value
                }
            }

            Tool {
                title: qsTr("Background")
                iconName: "background"
                active: Editor.background !== Editor.Keep

                Choices {
                    Layout.fillWidth: true
                    name: qsTr("Background")
                    options: [
                        { text: qsTr("Keep"), value: Editor.Keep },
                        { text: qsTr("Remove"), value: Editor.Remove },
                        { text: qsTr("Color"), value: Editor.Colour },
                        { text: qsTr("Blur"), value: Editor.Blur }
                    ]
                    value: Editor.background
                    onChosen: value => {
                        Editor.background = value
                        if (value === Editor.Keep && panel.brush !== Editor.EraseBrush)
                            panel.brush = -1
                    }
                }
                ModelNeeded {
                    visible: Editor.background !== Editor.Keep && !installed
                    models: [Editor.segmentModel, "vitmatte-small"]
                    reason: qsTr("Finding the subject and its edges needs two models. They are downloaded once and then work offline.")
                }
                RowLayout {
                    visible: Editor.background === Editor.Colour
                    spacing: 8
                    Repeater {
                        model: ["#ffffff", "#000000", "#e8e4dc", "#3b82f6", "#22a06b"]
                        Swatch {
                            required property color modelData
                            shade: modelData
                            checked: Qt.colorEqual(Editor.backgroundColour, modelData)
                            onClicked: Editor.backgroundColour = modelData
                        }
                    }
                    PushButton {
                        Layout.fillWidth: true
                        text: qsTr("Custom")
                        onClicked: colourDialog.open()
                    }
                }
                Amount {
                    visible: Editor.background === Editor.Blur
                    Layout.fillWidth: true
                    label: qsTr("Blur")
                    value: Editor.blur
                    onChosen: value => Editor.blur = value
                }
                Toggle {
                    visible: Editor.background === Editor.Blur
                    Layout.fillWidth: true
                    text: qsTr("Follow distance, like a lens")
                    checked: Editor.blurByDepth
                    onToggled: Editor.blurByDepth = checked
                }
                ModelNeeded {
                    visible: Editor.background === Editor.Blur && Editor.blurByDepth && !installed
                    models: ["depth-anything-v2-small"]
                    reason: qsTr("Until this is downloaded, everything behind the subject blurs equally.")
                }
                RowLayout {
                    visible: Editor.background !== Editor.Keep && panel.ready(Editor.segmentModel) && panel.ready("vitmatte-small")
                    spacing: 6
                    PushButton {
                        Layout.fillWidth: true
                        text: qsTr("Bring back")
                        tip: qsTr("Paint over parts that should stay")
                        checked: panel.brush === Editor.KeepBrush
                        onClicked: panel.pick(Editor.KeepBrush)
                    }
                    PushButton {
                        Layout.fillWidth: true
                        text: qsTr("Take away")
                        tip: qsTr("Paint over parts that should go")
                        checked: panel.brush === Editor.RemoveBrush
                        onClicked: panel.pick(Editor.RemoveBrush)
                    }
                    PushButton {
                        visible: Editor.hasTouchUpStrokes
                        iconName: "undo"
                        tip: qsTr("Undo the last stroke")
                        onClicked: Editor.undoStroke(Editor.KeepBrush)
                    }
                }
            }

            Tool {
                title: qsTr("Enlarge")
                iconName: "upscale"
                active: Editor.upscale > 1
                last: true

                Choices {
                    Layout.fillWidth: true
                    name: qsTr("Enlarge")
                    options: [
                        { text: qsTr("Off"), value: 1 },
                        { text: "2×", value: 2 },
                        { text: "4×", value: 4 }
                    ]
                    value: Editor.upscale
                    onChosen: value => Editor.upscale = value
                }
                Choices {
                    visible: Editor.upscale > 1
                    Layout.fillWidth: true
                    name: qsTr("Quality")
                    options: panel.models.revision >= 0 ? panel.models.keysFor("upscale").map(key => ({
                        text: key === "esrgan-2x" ? qsTr("Best")
                            : key === "compact-2x" ? qsTr("Fast") : panel.models.name(key),
                        value: key
                    })) : []
                    value: Editor.upscaleModel
                    onChosen: value => Editor.upscaleModel = value
                }
                ModelNeeded {
                    visible: Editor.upscale > 1 && !installed
                    models: [Editor.upscaleModel]
                    reason: qsTr("Enlarging needs its model first.")
                }
                Text {
                    visible: Editor.upscale > 1 && !Editor.before.empty
                    text: qsTr("%1 × %2 becomes %3 × %4")
                        .arg(Editor.before.width).arg(Editor.before.height)
                        .arg(Editor.before.width * Editor.upscale).arg(Editor.before.height * Editor.upscale)
                    color: Theme.muted
                    font.pixelSize: Theme.small
                }
            }
        }
    }

    ColumnLayout {
        id: footer
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 18 }
        spacing: 12

        Amount {
            id: brushAmount
            visible: panel.brush >= 0
            Layout.fillWidth: true
            label: qsTr("Brush size")
            from: 8
            to: 200
            value: 48
            shown: Math.round(value) + " px"
            onChosen: value => brushAmount.value = value
        }
        RowLayout {
            spacing: 8
            PushButton {
                Layout.fillWidth: true
                implicitHeight: 40
                primary: true
                iconName: "export"
                text: qsTr("Export")
                enabled: !Editor.before.empty && !Editor.exporting
                onClicked: panel.exportRequested()
            }
            PushButton {
                implicitWidth: 40
                implicitHeight: 40
                iconName: "copy"
                tip: qsTr("Copy the result (Ctrl+C)")
                enabled: !Editor.before.empty
                onClicked: Editor.copyResult()
            }
        }
    }
}
