import QtQuick

// Tool settings under the header: preset swatches, a custom colour, and the
// stroke width (image pixels). Only the drawing tools use it today.
Item {
    id: options

    property string tool: "pen"
    property color color: "#e53935"
    property real strokeWidth: 4

    signal colorPicked(color color)
    signal widthPicked(real width)
    signal customColorRequested()

    readonly property bool active: tool === "pen" || tool === "highlight"
    // The first two colours match Settings' pen/highlighter defaults, so the
    // default colour shows as selected in the strip.
    readonly property var presets: ["#ffffff", "#000000", "#ff453a", "#ffd60a",
                                    "#fb8c00", "#43a047", "#1e88e5", "#8e24aa"]

    Rectangle {
        anchors.fill: parent
        color: "#1b1d22"
    }
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: "#2e3138"
    }

    Row {
        anchors.left: parent.left
        anchors.leftMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        spacing: 12
        enabled: options.active
        opacity: options.active ? 1 : 0.35

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: options.tool === "highlight" ? "Highlight" : "Pen"
            color: "#c9ccd3"
            font.pixelSize: 12
            width: 58
        }

        Row {
            anchors.verticalCenter: parent.verticalCenter
            spacing: 6

            Repeater {
                model: options.presets

                delegate: Rectangle {
                    required property string modelData

                    width: 20
                    height: 20
                    radius: 4
                    color: modelData
                    border.width: options.color.toString().toLowerCase()
                                  === modelData.toLowerCase() ? 2 : 1
                    border.color: border.width > 1 ? "#ffffff" : "#3a3e47"

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: options.colorPicked(parent.modelData)
                    }
                }
            }

            Rectangle {
                width: 20
                height: 20
                radius: 4
                color: "#2a2d34"
                border.width: 1
                border.color: "#5a5e68"

                Text {
                    anchors.centerIn: parent
                    text: "+"
                    color: "#c9ccd3"
                    font.pixelSize: 14
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: options.customColorRequested()
                }
            }
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: "Width"
            color: "#a9adb6"
            font.pixelSize: 12
        }

        WidthSlider {
            anchors.verticalCenter: parent.verticalCenter
            value: options.strokeWidth
            onMoved: (value) => options.widthPicked(value)
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: Math.round(options.strokeWidth) + " px"
            color: "#a9adb6"
            font.pixelSize: 12
            width: 40
        }
    }

    // Small custom slider: brush widths are 1..64 image pixels, the same
    // range SettingsDialog offers.
    component WidthSlider: Item {
        id: slider

        property real value: 4
        readonly property real from: 1
        readonly property real to: 64

        signal moved(real value)

        implicitWidth: 150
        implicitHeight: 22

        function pick(px) {
            const travel = Math.max(1, slider.width - knob.width)
            const ratio = Math.max(0, Math.min(1, (px - knob.width / 2) / travel))
            const next = Math.round(slider.from + ratio * (slider.to - slider.from))
            if (next !== slider.value)
                slider.moved(next)
        }

        Rectangle {
            id: track
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width
            height: 4
            radius: 2
            color: "#3a3e47"
        }

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            x: 0
            width: Math.max(4, knob.x + knob.width / 2)
            height: 4
            radius: 2
            color: "#5b8def"
        }

        Rectangle {
            id: knob
            width: 14
            height: 14
            radius: 7
            color: "#d7dbe2"
            anchors.verticalCenter: parent.verticalCenter
            x: (slider.value - slider.from) / (slider.to - slider.from)
               * (slider.width - width)
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onPressed: (mouse) => slider.pick(mouse.x)
            onPositionChanged: (mouse) => {
                if (pressed)
                    slider.pick(mouse.x)
            }
        }
    }
}
