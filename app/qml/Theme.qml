pragma Singleton
import QtQuick

QtObject {
    readonly property bool dark: Application.styleHints.colorScheme !== Qt.Light

    readonly property color canvas: dark ? "#111214" : "#e6e8ec"
    readonly property color panel: dark ? "#1b1c20" : "#fafbfc"
    readonly property color raised: dark ? "#25272c" : "#eef0f3"
    readonly property color hover: dark ? "#30333a" : "#e2e5ea"
    readonly property color line: dark ? "#2b2d33" : "#dde0e6"
    readonly property color text: dark ? "#eeeff2" : "#1b1d21"
    readonly property color muted: dark ? "#9b9ea8" : "#636873"
    readonly property color accent: "#3b82f6"
    readonly property color accentHover: "#5794f8"
    readonly property color accentText: dark ? "#7fb0ff" : "#1d63d8"
    readonly property color danger: dark ? "#ff7a70" : "#c93329"
    readonly property color good: dark ? "#5fcf8a" : "#1f8a4c"

    readonly property int radius: 10
    readonly property int small: 12
    readonly property int normal: 13
    readonly property int large: 20
    readonly property int quick: 120
}
