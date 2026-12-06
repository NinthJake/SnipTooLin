import QtQuick

// Left vertical tool strip: pen and highlighter draw, the text button picks an
// OCR region, shape and blur are placeholders until their tasks land.
Item {
    id: strip

    property string currentTool: "pen"

    signal toolPicked(string tool)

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
            tool: "pen"
            current: strip.currentTool === "pen"
        }
        ToolButton {
            symbol: "\u25A4" // highlight
            tool: "highlight"
            current: strip.currentTool === "highlight"
        }
        ToolButton {
            symbol: "\u25C7" // shape
            tool: "shape"
            current: strip.currentTool === "shape"
        }
        ToolButton {
            symbol: "\u25CC" // blur / scramble
            tool: "blur"
            current: strip.currentTool === "blur"
        }
        ToolButton {
            symbol: "T" // text / OCR
            tool: "text"
            current: strip.currentTool === "text"
        }
    }

    component ToolButton: Rectangle {
        id: button

        property string symbol: ""
        property string tool: ""
        property bool current: false
        property bool placeholder: false

        width: 40
        height: 40
        radius: 8
        color: current ? "#363b45" : (hoverArea.containsMouse ? "#2a2d34" : "transparent")
        opacity: placeholder ? 0.4 : 1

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
            enabled: !button.placeholder
            cursorShape: button.placeholder ? Qt.ArrowCursor : Qt.PointingHandCursor
            onClicked: strip.toolPicked(button.tool)
        }
    }
}
