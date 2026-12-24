import QtQuick
import QtQuick.Layouts

// Offers a tool's model for download, takes no space once it is installed
Rectangle {
    id: needed

    property list<string> models
    property string reason
    readonly property ModelStore store: Editor.models
    readonly property list<string> missing: store.revision >= 0 ? models.filter(model => !store.isInstalled(model)) : []
    readonly property bool installed: missing.length === 0
    readonly property real progress: store.revision >= 0 ? overallProgress() : -1
    readonly property string error: store.revision >= 0 ? missing.map(model => store.error(model)).find(text => text) ?? "" : ""
    readonly property bool busy: progress >= 0

    function size(list) {
        return list.reduce((sum, model) => sum + store.bytes(model), 0)
    }
    // Weighted by size, or -1 when nothing is downloading
    function overallProgress() {
        if (!missing.some(model => store.progress(model) >= 0))
            return -1
        const done = models.reduce((sum, model) => sum + store.bytes(model)
            * (store.isInstalled(model) ? 1 : Math.max(store.progress(model), 0)), 0)
        return done / size(models)
    }

    Layout.fillWidth: true
    implicitHeight: column.implicitHeight + 24
    radius: Theme.radius
    color: Qt.alpha(Theme.accent, Theme.dark ? 0.12 : 0.08)

    ColumnLayout {
        id: column
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 12 }
        spacing: 10
        Text {
            Layout.fillWidth: true
            text: needed.error || needed.reason
            color: needed.error ? Theme.danger : Theme.text
            font.pixelSize: Theme.small
            lineHeight: 1.2
            wrapMode: Text.WordWrap
        }
        RowLayout {
            visible: needed.busy
            spacing: 10
            ProgressLine {
                Layout.fillWidth: true
                value: needed.progress
            }
            PushButton {
                flat: true
                iconName: "close"
                tip: qsTr("Stop the download")
                onClicked: needed.missing.forEach(model => needed.store.cancel(model))
            }
        }
        PushButton {
            visible: !needed.busy
            Layout.fillWidth: true
            primary: true
            iconName: "download"
            text: (needed.error ? qsTr("Try again, %1") : qsTr("Download, %1"))
                    .arg(Editor.formatBytes(needed.size(needed.missing)))
            onClicked: needed.missing.forEach(model => needed.store.install(model))
        }
    }
}
