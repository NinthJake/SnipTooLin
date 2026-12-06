import QtQuick

// Left vertical tool strip. T1 only ships the shell: the tools are placeholders
// until the editing tasks land.
Item {
    id: strip

    Rectangle {
        anchors.fill: parent
        color: "#1a1c20"
    }
    Rectangle {
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        width: 1
        color: "#2e3138"
    }

    Column {
        anchors.top: parent.top
        anchors.topMargin: 10
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: 6

        ToolButton {
            symbol: "\u270E" // pen
            current: true
        }
        ToolButton {
            symbol: "\u25A4" // highlight
        }
        ToolButton {
            symbol: "\u25C7" // shape
        }
        ToolButton {
            symbol: "\u25CC" // blur
        }
        ToolButton {
            symbol: "T" // text / OCR
        }
    }

    component ToolButton: Rectangle {
        id: button

        property string symbol: ""
        property bool current: false

        width: 40
        height: 40
        radius: 8
        color: current ? "#363b45" : (hoverArea.containsMouse ? "#2a2d34" : "transparent")

        Text {
            anchors.centerIn: parent
            text: button.symbol
            color: button.current ? "#ffffff" : "#a9adb6"
            font.pixelSize: 17
        }

        MouseArea {
            id: hoverArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
        }
    }
}
