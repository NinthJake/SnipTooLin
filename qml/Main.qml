import QtQuick
import QtQuick.Dialogs
import Snip

Window {
    id: root

    width: 1280
    height: 800
    minimumWidth: 640
    minimumHeight: 420
    visible: true
    color: "#141518"
    title: "snip"

    // The settings overlay; also opened at startup with --settings.
    property bool settingsOpen: false

    // Active tool. Colours and widths live in the settings store, so the
    // tool strip, the options bar and the settings dialog edit one source.
    property string activeTool: "pen"

    // Blur brush size in image pixels; the blur mode and strength live in the
    // settings store, the size is per session.
    property real blurSize: 48

    readonly property color strokeColor: activeTool === "highlight" ? settings.highlightColor
                                                                   : settings.penColor
    readonly property real strokeWidth: activeTool === "highlight" ? settings.highlightWidth
                                                                  : settings.penWidth

    // Shape style: own colours and width, kept for the session (the shape
    // tool is not a brush, so it does not use the pen/highlighter settings).
    property string shapeKind: "rect"
    property bool shapeFilled: false
    property color shapeStrokeColor: "#ff453a"
    property color shapeFillColor: "#30d158"
    property real shapeStrokeWidth: 3

    function isDrawingTool(tool) {
        return tool === "pen" || tool === "highlight" || tool === "shape"
                || tool === "blur"
    }

    function setActiveColor(color) {
        if (activeTool === "highlight")
            settings.highlightColor = color
        else
            settings.penColor = color
    }

    function setActiveWidth(width) {
        if (activeTool === "highlight")
            settings.highlightWidth = width
        else
            settings.penWidth = width
    }

    // True while the keyboard focus is inside the OCR panel's selectable text:
    // Ctrl+C and undo belong to that text then, not to the document.
    function focusIsInside(item) {
        let focused = root.activeFocusItem
        while (focused) {
            if (focused === item)
                return true
            focused = focused.parent
        }
        return false
    }
    readonly property bool ocrTextFocused: ocr.panelVisible && focusIsInside(ocrPanel)

    // Keyboard map. Tool letters and editing shortcuts stay out of the way
    // while the settings overlay is open and while the OCR panel's selectable
    // text has focus (there Ctrl+C copies the selection, not the image).
    Shortcut {
        sequences: [StandardKey.Copy]
        enabled: !root.settingsOpen && !root.ocrTextFocused
        onActivated: app.copyToClipboard()
    }
    Shortcut {
        sequence: "Ctrl+S"
        enabled: !root.settingsOpen && !root.ocrTextFocused
        onActivated: saveDialog.open()
    }
    Shortcut {
        sequence: "Ctrl+Z"
        enabled: !root.settingsOpen && !root.ocrTextFocused
        onActivated: document.undo()
    }
    Shortcut {
        sequence: "Ctrl+Shift+Z"
        enabled: !root.settingsOpen && !root.ocrTextFocused
        onActivated: document.redo()
    }
    Shortcut {
        sequence: "Ctrl+Y"
        enabled: !root.settingsOpen && !root.ocrTextFocused
        onActivated: document.redo()
    }
    Shortcut {
        sequence: "Ctrl+Q"
        onActivated: root.close()
    }
    Shortcut {
        sequence: "P"
        enabled: !root.settingsOpen && !root.ocrTextFocused
        onActivated: root.activeTool = "pen"
    }
    Shortcut {
        sequence: "H"
        enabled: !root.settingsOpen && !root.ocrTextFocused
        onActivated: root.activeTool = "highlight"
    }
    Shortcut {
        sequence: "S"
        enabled: !root.settingsOpen && !root.ocrTextFocused
        onActivated: root.activeTool = "shape"
    }
    Shortcut {
        sequence: "B"
        enabled: !root.settingsOpen && !root.ocrTextFocused
        onActivated: root.activeTool = "blur"
    }
    Shortcut {
        sequence: "T"
        enabled: !root.settingsOpen && !root.ocrTextFocused
        onActivated: root.activeTool = "text"
    }
    Shortcut {
        sequence: "Ctrl+0"
        enabled: !root.settingsOpen
        onActivated: canvas.fitToView()
    }
    Shortcut {
        sequence: "Escape"
        onActivated: {
            if (root.settingsOpen)
                root.settingsOpen = false
            else if (document.annotations.drawing)
                document.annotations.cancelStroke()
            else if (ocr.panelVisible)
                ocr.closePanel()
            else
                root.close()
        }
    }

    ToolBar {
        id: header
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 46

        onCopyRequested: app.copyToClipboard()
        onSaveRequested: saveDialog.open()
        onSettingsRequested: root.settingsOpen = true
    }

    ToolOptions {
        id: options
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        height: 40

        tool: root.activeTool
        color: root.strokeColor
        strokeWidth: root.strokeWidth
        blurSize: root.blurSize
        shapeKind: root.shapeKind
        shapeFilled: root.shapeFilled
        shapeStrokeColor: root.shapeStrokeColor
        shapeFillColor: root.shapeFillColor
        shapeStrokeWidth: root.shapeStrokeWidth

        onColorPicked: (color) => root.setActiveColor(color)
        onWidthPicked: (width) => root.setActiveWidth(width)
        onBlurSizePicked: (size) => root.blurSize = size
        onCustomColorRequested: colorDialog.open()
        onShapeKindPicked: (kind) => root.shapeKind = kind
        onShapeFilledToggled: (filled) => {
            root.shapeFilled = filled
            if (!filled && root.shapeStrokeWidth < 1)
                root.shapeStrokeWidth = 1
        }
        onShapeStrokePicked: (color) => root.shapeStrokeColor = color
        onShapeFillPicked: (color) => root.shapeFillColor = color
        onShapeStrokeWidthPicked: (width) => root.shapeStrokeWidth = width
        onCustomShapeStrokeRequested: shapeStrokeDialog.open()
        onCustomShapeFillRequested: shapeFillDialog.open()
    }

    ToolStrip {
        id: strip
        anchors.top: options.bottom
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        width: 56

        currentTool: root.activeTool
        onToolPicked: (tool) => {
            if (root.isDrawingTool(tool) || tool === "text")
                root.activeTool = tool
        }
    }

    Canvas {
        id: canvas
        anchors.top: options.bottom
        anchors.left: strip.right
        anchors.right: ocr.panelVisible ? ocrPanel.left : parent.right
        anchors.bottom: parent.bottom

        tool: root.activeTool
        strokeColor: root.activeTool === "shape" ? root.shapeStrokeColor
                                                  : root.strokeColor
        strokeWidth: root.activeTool === "shape" ? root.shapeStrokeWidth
                                                 : root.strokeWidth
        fillColor: root.shapeFillColor
        filled: root.shapeFilled
        shapeKind: root.shapeKind
        highlightOpacity: settings.highlightOpacity
        blurMode: settings.blurMode
        blurStrength: settings.blurStrength
        blurSize: root.blurSize

        onOcrRegionSelected: (x, y, width, height) =>
            ocr.recognizeRegion(x, y, width, height)
    }

    OcrPanel {
        id: ocrPanel
        anchors.top: options.bottom
        anchors.right: parent.right
        anchors.bottom: parent.bottom
    }

    ColorDialog {
        id: colorDialog
        title: "Stroke colour"
        onAccepted: root.setActiveColor(selectedColor)
    }

    ColorDialog {
        id: shapeStrokeDialog
        title: "Shape outline colour"
        onAccepted: root.shapeStrokeColor = selectedColor
    }

    ColorDialog {
        id: shapeFillDialog
        title: "Shape fill colour"
        onAccepted: root.shapeFillColor = selectedColor
    }

    SettingsDialog {
        id: settingsDialog
        z: 100
        anchors.fill: parent
        visible: root.settingsOpen
        onCloseRequested: root.settingsOpen = false
    }

    FileDialog {
        id: saveDialog
        objectName: "saveDialog"
        title: "Save image as PNG"
        fileMode: FileDialog.SaveFile
        nameFilters: ["PNG images (*.png)"]
        defaultSuffix: "png"
        onAccepted: app.saveImage(selectedFile)
    }
}
