import QtQuick

QtObject {
    id: theme

    // 字体按平台直接取，不要用 Qt.fontFamilies()：它要枚举整个字体库，
    // 在本机会让首帧多花 6 秒以上。
    readonly property string fontFamily: {
        switch (Qt.platform.os) {
        case "osx":
        case "ios":
            return "PingFang SC"
        case "windows":
            return "Microsoft YaHei"
        default:
            return "Noto Sans CJK SC"
        }
    }

    readonly property string monoFontFamily: {
        switch (Qt.platform.os) {
        case "osx":
        case "ios":
            return "Menlo"
        case "windows":
            return "Consolas"
        default:
            return "DejaVu Sans Mono"
        }
    }

    readonly property color windowBg: "#F1F4FD"
    readonly property color topBar: "#F0F4FE"
    readonly property color sidebarBg: "#EAF1FB"
    readonly property color surface: "#FDFDFF"
    readonly property color surfaceSoft: "#F6F9FF"

    readonly property color text: "#0B0F17"
    readonly property color textSecondary: "#5A6270"
    readonly property color textMuted: "#8A93A2"
    readonly property color textFaint: "#A6AEBC"

    readonly property color brand: "#1552E8"
    readonly property color brandHover: "#0F46CC"
    readonly property color brandSoft: "#E4EDFF"
    readonly property color brandText: "#2D6BFF"

    readonly property color listSelected: "#E6EEFC"
    readonly property color sidebarSelected: "#DCE8FB"
    readonly property color rowHover: "#F6F8FD"

    readonly property color line: "#ECEFF4"
    readonly property color lineStrong: "#E2E6EE"
    readonly property color fieldBorder: "#E4E8F1"
    readonly property color avatarBg: "#E2E9F6"
    readonly property color avatarText: "#4C5566"

    readonly property color danger: "#D92D20"
    readonly property color dark: "#1B1F27"

    readonly property int topBarHeight: 70
    readonly property int sidebarWidth: 270
    readonly property int listWidth: 460
    readonly property int radius: 12
}
