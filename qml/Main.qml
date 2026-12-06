import QtQuick
import QtQuick.Dialogs
import Snip

Window {
    id: root

    width: 1280
    height: 800
    minimumWidth: 480
    minimumHeight: 320
    visible: true
    color: "#141518"
    title: "snip"

    // The settings overlay; also opened at startup with --settings.
    property bool settingsOpen: false

    Shortcut {
        sequences: [StandardKey.Copy]
        onActivated: app.copyToClipboard()
    }
    Shortcut {
        sequence: "Ctrl+S"
        onActivated: saveDialog.open()
    }
    Shortcut {
        sequence: "Escape"
        onActivated: {
            if (root.settingsOpen)
                root.settingsOpen = false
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

    ToolStrip {
        id: strip
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        width: 56
    }

    Canvas {
        id: canvas
        anchors.top: header.bottom
        anchors.left: strip.right
        anchors.right: parent.right
        anchors.bottom: parent.bottom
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
