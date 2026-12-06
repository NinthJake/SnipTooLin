import QtQuick

// Tool settings under the header: preset swatches, a custom colour, and the
// stroke width (image pixels). Only the drawing tools use it today.
Item {
    id: options

    property string tool: "pen"
    property color color: "#e53935"
    property real strokeWidth: 4
    // Shape style. Transient (kept in Main for the session).
    property string shapeKind: "rect"
    property bool shapeFilled: false
    property color shapeStrokeColor: "#ff453a"
    property color shapeFillColor: "#30d158"
    property real shapeStrokeWidth: 3
    // Blur brush. Mode and strength live in the settings store; the size is
    // per session.
    property real blurSize: 48

    signal colorPicked(color color)
    signal widthPicked(real width)
    signal customColorRequested()
    signal shapeKindPicked(string kind)
    signal shapeFilledToggled(bool filled)
    signal shapeStrokePicked(color color)
    signal shapeFillPicked(color color)
    signal shapeStrokeWidthPicked(real width)
    signal customShapeStrokeRequested()
    signal customShapeFillRequested()
    signal blurSizePicked(real size)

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
        visible: options.active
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

    // Shape bar: kind, fill mode, outline and fill colours, outline width
    // (0 = borderless fill).
    Row {
        anchors.left: parent.left
        anchors.leftMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        spacing: 9
        visible: options.tool === "shape"

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: "Shape"
            color: "#c9ccd3"
            font.pixelSize: 12
            width: 40
        }

        Row {
            anchors.verticalCenter: parent.verticalCenter
            spacing: 4

            ShapeButton {
                text: "Rect"
                selected: options.shapeKind === "rect"
                onClicked: options.shapeKindPicked("rect")
            }
            ShapeButton {
                text: "Ellipse"
                selected: options.shapeKind === "ellipse"
                onClicked: options.shapeKindPicked("ellipse")
            }
            ShapeButton {
                text: "Arrow"
                selected: options.shapeKind === "arrow"
                onClicked: options.shapeKindPicked("arrow")
            }
            ShapeButton {
                text: "Line"
                selected: options.shapeKind === "line"
                onClicked: options.shapeKindPicked("line")
            }
        }

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 1
            height: 20
            color: "#2e3138"
        }

        ShapeButton {
            anchors.verticalCenter: parent.verticalCenter
            text: "Outline"
            selected: !options.shapeFilled
            onClicked: options.shapeFilledToggled(false)
        }
        ShapeButton {
            anchors.verticalCenter: parent.verticalCenter
            text: "Filled"
            selected: options.shapeFilled
            onClicked: options.shapeFilledToggled(true)
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: "Line"
            color: "#a9adb6"
            font.pixelSize: 12
        }
        ShapeSwatches {
            anchors.verticalCenter: parent.verticalCenter
            current: options.shapeStrokeColor
            onPicked: (color) => options.shapeStrokePicked(color)
        }
        ShapePlus {
            anchors.verticalCenter: parent.verticalCenter
            onClicked: options.customShapeStrokeRequested()
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: "Fill"
            color: options.shapeFilled ? "#a9adb6" : "#5a5e68"
            font.pixelSize: 12
        }
        ShapeSwatches {
            anchors.verticalCenter: parent.verticalCenter
            enabled: options.shapeFilled
            opacity: options.shapeFilled ? 1 : 0.4
            current: options.shapeFillColor
            onPicked: (color) => options.shapeFillPicked(color)
        }
        ShapePlus {
            anchors.verticalCenter: parent.verticalCenter
            enabled: options.shapeFilled
            opacity: options.shapeFilled ? 1 : 0.4
            onClicked: options.customShapeFillRequested()
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: "Width"
            color: "#a9adb6"
            font.pixelSize: 12
        }
        WidthSlider {
            anchors.verticalCenter: parent.verticalCenter
            width: 110
            from: options.shapeFilled ? 0 : 1
            to: 16
            value: options.shapeStrokeWidth
            onMoved: (value) => options.shapeStrokeWidthPicked(value)
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: Math.round(options.shapeStrokeWidth) + " px"
            color: "#a9adb6"
            font.pixelSize: 12
            width: 36
        }
    }

    // Blur bar: mode, strength (settings) and brush size.
    Row {
        anchors.left: parent.left
        anchors.leftMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        spacing: 10
        visible: options.tool === "blur"

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: "Blur"
            color: "#c9ccd3"
            font.pixelSize: 12
            width: 40
        }

        Row {
            anchors.verticalCenter: parent.verticalCenter
            spacing: 4

            ModeButton {
                text: "Blur"
                selected: settings.blurMode === "blur"
                onClicked: settings.blurMode = "blur"
            }
            ModeButton {
                text: "Scramble"
                selected: settings.blurMode === "scramble"
                onClicked: settings.blurMode = "scramble"
            }
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: "Strength"
            color: "#a9adb6"
            font.pixelSize: 12
        }

        WidthSlider {
            anchors.verticalCenter: parent.verticalCenter
            width: 120
            from: 1
            to: 64
            value: settings.blurStrength
            onMoved: (value) => settings.blurStrength = value
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: Math.round(settings.blurStrength)
            color: "#a9adb6"
            font.pixelSize: 12
            width: 32
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: "Size"
            color: "#a9adb6"
            font.pixelSize: 12
        }

        WidthSlider {
            anchors.verticalCenter: parent.verticalCenter
            width: 150
            from: 8
            to: 200
            value: options.blurSize
            onMoved: (value) => options.blurSizePicked(value)
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: Math.round(options.blurSize) + " px"
            color: "#a9adb6"
            font.pixelSize: 12
            width: 44
        }
    }

    component ModeButton: Rectangle {
        id: mode

        property string text: ""
        property bool selected: false

        signal clicked()

        width: modeLabel.implicitWidth + 18
        height: 24
        radius: 5
        color: selected ? "#3b6fd4" : (modeHover.containsMouse ? "#343840" : "#2a2d34")

        Text {
            id: modeLabel
            anchors.centerIn: parent
            text: mode.text
            color: "#e9eaee"
            font.pixelSize: 12
        }

        MouseArea {
            id: modeHover
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: mode.clicked()
        }
    }

    component ShapeButton: Rectangle {
        id: shapeButton

        property string text: ""
        property bool selected: false

        signal clicked()

        width: shapeLabel.implicitWidth + 16
        height: 24
        radius: 5
        color: selected ? "#3d7eff"
                        : (hover.containsMouse ? "#343840" : "#2b2e35")

        Text {
            id: shapeLabel
            anchors.centerIn: parent
            text: shapeButton.text
            color: shapeButton.selected ? "#ffffff" : "#e9eaee"
            font.pixelSize: 11
        }

        MouseArea {
            id: hover
            anchors.fill: parent
            enabled: shapeButton.enabled
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: shapeButton.clicked()
        }
    }

    component ShapeSwatches: Row {
        id: swatches

        property color current: "#ffffff"

        signal picked(color color)

        spacing: 5

        Repeater {
            model: ["#ffffff", "#000000", "#ff453a", "#ffd60a", "#30d158",
                    "#1e88e5"]

            delegate: Rectangle {
                required property string modelData

                width: 20
                height: 20
                radius: 4
                color: modelData
                border.width: swatches.current.toString().toLowerCase()
                              === modelData.toLowerCase() ? 2 : 1
                border.color: border.width > 1 ? "#ffffff" : "#3a3e47"

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: swatches.picked(modelData)
                }
            }
        }
    }

    component ShapePlus: Rectangle {
        id: plus

        signal clicked()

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
            onClicked: plus.clicked()
        }
    }

    // Small custom slider: brush widths are 1..64 image pixels, the same
    // range SettingsDialog offers.
    component WidthSlider: Item {
        id: slider

        property real value: 4
        property real from: 1
        property real to: 64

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
