import QtQuick
import QtQuick.Controls.impl

IconImage {
    property string icon

    source: icon ? "icons/" + icon + ".svg" : ""
    sourceSize: Qt.size(18, 18)
    color: Theme.text
}
