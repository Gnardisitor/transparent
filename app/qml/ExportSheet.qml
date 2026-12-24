import QtCore
import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts

Sheet {
    id: sheet

    property string format: "png"
    readonly property bool lossy: format === "jpg" || format === "webp"
    property int photoCount: 0

    title: qsTr("Export")
    width: 400

    onAboutToShow: {
        photoCount = Editor.photos.rowCount()
        const formats = Editor.exportFormats()
        if (!formats.includes(format))
            format = formats[0]
        else if (formats.length > 1)
            format = settings.format
    }

    Settings {
        id: settings
        category: "export"
        property string format: "png"
        property real quality: 0.92
    }
    FileDialog {
        id: fileDialog
        fileMode: FileDialog.SaveFile
        defaultSuffix: sheet.format
        nameFilters: [sheet.format.toUpperCase() + " (*." + sheet.format + ")"]
        onAccepted: {
            sheet.close()
            Editor.exportCurrent(selectedFile, Math.round(settings.quality * 100))
        }
    }
    FolderDialog {
        id: folderDialog
        onAccepted: {
            sheet.close()
            Editor.exportAll(selectedFolder, sheet.format === "gif" ? "png" : sheet.format,
                             Math.round(settings.quality * 100))
        }
    }

    ColumnLayout {
        width: parent.width
        spacing: 16

        Choices {
            Layout.fillWidth: true
            name: qsTr("Format")
            options: sheet.opened || sheet.visible ? Editor.exportFormats().map(format => ({
                text: { png: "PNG", jpg: "JPEG", webp: "WebP", gif: "GIF" }[format],
                value: format
            })) : []
            value: sheet.format
            onChosen: value => {
                sheet.format = value
                settings.format = value
            }
        }
        Text {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: Theme.muted
            font.pixelSize: Theme.small
            lineHeight: 1.25
            text: ({
                png: qsTr("Perfect quality and transparency. Larger files."),
                jpg: Editor.background === Editor.Remove
                     ? qsTr("JPEG has no transparency, so the background turns white.")
                     : qsTr("Small files that open everywhere."),
                webp: qsTr("Small files with transparency. Opens in browsers and most apps."),
                gif: qsTr("Every frame is edited. GIF allows 256 colors and hard edges only.")
            })[sheet.format]
        }
        Amount {
            visible: sheet.lossy
            Layout.fillWidth: true
            label: qsTr("Quality")
            from: 0.5
            value: settings.quality
            onChosen: value => settings.quality = value
        }
        RowLayout {
            Layout.topMargin: 4
            spacing: 8
            PushButton {
                visible: sheet.photoCount > 1
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                implicitHeight: 40
                text: qsTr("Export all %1").arg(sheet.photoCount)
                onClicked: folderDialog.open()
            }
            PushButton {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                implicitHeight: 40
                primary: true
                text: sheet.photoCount > 1 ? qsTr("Export this one") : qsTr("Choose where to save")
                onClicked: {
                    const file = Editor.suggestedFile(sheet.format)
                    fileDialog.currentFolder = file.toString().replace(/\/[^\/]*$/, "")
                    fileDialog.selectedFile = file
                    fileDialog.open()
                }
            }
        }
    }
}
