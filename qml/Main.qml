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

    readonly property color strokeColor: activeTool === "highlight" ? settings.highlightColor
                                                                   : settings.penColor
    readonly property real strokeWidth: activeTool === "highlight" ? settings.highlightWidth
                                                                  : settings.penWidth

    function isDrawingTool(tool) {
        return tool === "pen" || tool === "highlight"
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

    Shortcut {
        sequences: [StandardKey.Copy]
        onActivated: app.copyToClipboard()
    }
    Shortcut {
        sequence: "Ctrl+S"
        onActivated: saveDialog.open()
    }
    Shortcut {
        sequence: "Ctrl+Z"
        onActivated: document.undo()
    }
    Shortcut {
        sequence: "Ctrl+Shift+Z"
        onActivated: document.redo()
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

        onColorPicked: (color) => root.setActiveColor(color)
        onWidthPicked: (width) => root.setActiveWidth(width)
        onCustomColorRequested: colorDialog.open()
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
        strokeColor: root.strokeColor
        strokeWidth: root.strokeWidth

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

    SettingsDialog {
        id: settingsDialog
        z: 100
        anchors.fill: parent
        visible: root.settingsOpen
        onCloseRequested: root.settingsOpen = false
    }

    FileDialog {
        id: saveDialog
        title: "Save image as PNG"
        fileMode: FileDialog.SaveFile
        nameFilters: ["PNG images (*.png)"]
        defaultSuffix: "png"
        onAccepted: app.saveImage(selectedFile)
    }
}
