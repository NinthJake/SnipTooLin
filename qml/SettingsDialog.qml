import QtQuick
import QtQuick.Dialogs

// Modal settings panel over the editor. Opened by the gear button in the
// header or with --settings; Main.qml's Escape shortcut closes it first.
// Every change writes straight through Settings (QSettings), so it applies
// to the next capture without a restart.
Item {
    id: dialog

    signal closeRequested()

    Rectangle {
        anchors.fill: parent
        color: "#b8000000"

        MouseArea {
            anchors.fill: parent
            onClicked: dialog.closeRequested()
        }
    }

    Rectangle {
        id: panel

        width: Math.min(620, dialog.width - 64)
        height: form.implicitHeight + 48
        anchors.centerIn: parent
        radius: 12
        color: "#23262c"
        border.width: 1
        border.color: "#3a3e46"

        // Clicks inside the panel must not reach the dim background.
        MouseArea {
            anchors.fill: parent
        }

        Column {
            id: form

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 24
            spacing: 14

            Item {
                width: form.width
                height: 26

                Text {
                    text: "Settings"
                    color: "#f2f3f5"
                    font.pixelSize: 19
                    font.bold: true
                }
                Text {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Esc closes"
                    color: "#8b909a"
                    font.pixelSize: 11
                }
            }

            Rectangle {
                width: form.width
                height: 1
                color: "#343840"
            }

            Item {
                width: form.width
                height: 28

                Text {
                    width: 150
                    text: "Autosave"
                    color: "#c7cad1"
                    font.pixelSize: 13
                    anchors.verticalCenter: parent.verticalCenter
                }
                Toggle {
                    anchors.left: parent.left
                    anchors.leftMargin: 160
                    anchors.verticalCenter: parent.verticalCenter
                    checked: settings.autosave
                    onToggled: settings.autosave = !settings.autosave
                }
                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: 216
                    anchors.verticalCenter: parent.verticalCenter
                    text: settings.autosave ? "On" : "Off"
                    color: "#a9adb6"
                    font.pixelSize: 12
                }
            }

            Item {
                width: form.width
                height: 30

                Text {
                    width: 150
                    text: "Save folder"
                    color: "#c7cad1"
                    font.pixelSize: 13
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    id: folderText

                    anchors.left: parent.left
                    anchors.leftMargin: 160
                    anchors.verticalCenter: parent.verticalCenter
                    width: form.width - 160 - 108
                    text: settings.saveDirectory
                    color: "#e9eaee"
                    font.pixelSize: 12
                    elide: Text.ElideMiddle
                }
                DialogButton {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Change..."
                    onClicked: folderDialog.open()
                }
            }

            Rectangle {
                width: form.width
                height: 1
                color: "#343840"
            }

            Item {
                width: form.width
                height: 26

                Text {
                    width: 150
                    text: "Pen colour"
                    color: "#c7cad1"
                    font.pixelSize: 13
                    anchors.verticalCenter: parent.verticalCenter
                }
                Swatches {
                    id: penSwatches

                    anchors.left: parent.left
                    anchors.leftMargin: 160
                    anchors.verticalCenter: parent.verticalCenter
                    current: settings.penColor
                    onPicked: function (color) { settings.penColor = color }
                }
                Text {
                    anchors.left: penSwatches.right
                    anchors.leftMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    text: settings.penColor
                    color: "#a9adb6"
                    font.pixelSize: 11
                }
            }

            Item {
                width: form.width
                height: 26

                Text {
                    width: 150
                    text: "Pen width"
                    color: "#c7cad1"
                    font.pixelSize: 13
                    anchors.verticalCenter: parent.verticalCenter
                }
                Slider {
                    anchors.left: parent.left
                    anchors.leftMargin: 160
                    anchors.verticalCenter: parent.verticalCenter
                    width: form.width - 160 - 52
                    from: 1
                    to: 64
                    value: settings.penWidth
                    onMoved: function (width) { settings.penWidth = width }
                }
                Text {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    text: settings.penWidth
                    color: "#e9eaee"
                    font.pixelSize: 12
                }
            }

            Item {
                width: form.width
                height: 26

                Text {
                    width: 150
                    text: "Highlight colour"
                    color: "#c7cad1"
                    font.pixelSize: 13
                    anchors.verticalCenter: parent.verticalCenter
                }
                Swatches {
                    id: highlightSwatches

                    anchors.left: parent.left
                    anchors.leftMargin: 160
                    anchors.verticalCenter: parent.verticalCenter
                    current: settings.highlightColor
                    onPicked: function (color) { settings.highlightColor = color }
                }
                Text {
                    anchors.left: highlightSwatches.right
                    anchors.leftMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    text: settings.highlightColor
                    color: "#a9adb6"
                    font.pixelSize: 11
                }
            }

            Item {
                width: form.width
                height: 26

                Text {
                    width: 150
                    text: "Highlight width"
                    color: "#c7cad1"
                    font.pixelSize: 13
                    anchors.verticalCenter: parent.verticalCenter
                }
                Slider {
                    anchors.left: parent.left
                    anchors.leftMargin: 160
                    anchors.verticalCenter: parent.verticalCenter
                    width: form.width - 160 - 52
                    from: 1
                    to: 64
                    value: settings.highlightWidth
                    onMoved: function (width) { settings.highlightWidth = width }
                }
                Text {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    text: settings.highlightWidth
                    color: "#e9eaee"
                    font.pixelSize: 12
                }
            }

            // Highlight strength + live preview of the multiply result on
            // white with a dark sample glyph.
            Item {
                id: strengthRow
                width: form.width
                height: 34

                readonly property real o: settings.highlightOpacity
                readonly property color c: settings.highlightColor
                readonly property color bandColor: Qt.rgba(mix(1, c.r, o),
                                                            mix(1, c.g, o),
                                                            mix(1, c.b, o), 1)
                // Multiply of a dark 0.2 sample: D * mix(1, colour, o).
                readonly property color glyphColor: Qt.rgba(0.2 * mix(1, c.r, o),
                                                             0.2 * mix(1, c.g, o),
                                                             0.2 * mix(1, c.b, o), 1)

                function mix(base, channel, amount) {
                    return base * (1 - amount) + channel * amount
                }

                Text {
                    width: 150
                    text: "Highlight strength"
                    color: "#c7cad1"
                    font.pixelSize: 13
                    anchors.verticalCenter: parent.verticalCenter
                }
                OpacitySlider {
                    anchors.left: parent.left
                    anchors.leftMargin: 160
                    anchors.verticalCenter: parent.verticalCenter
                    width: form.width - 160 - 32 - 140
                    value: settings.highlightOpacity
                    onMoved: function (strength) {
                        settings.highlightOpacity = strength
                    }
                }
                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: 160 + (form.width - 160 - 32 - 140) + 8
                    anchors.verticalCenter: parent.verticalCenter
                    width: 30
                    text: Math.round(settings.highlightOpacity * 100) + "%"
                    color: "#e9eaee"
                    font.pixelSize: 12
                }
                Rectangle {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: 128
                    height: 24
                    radius: 4
                    border.width: 1
                    border.color: "#5a5e68"
                    color: strengthRow.bandColor

                    Text {
                        anchors.centerIn: parent
                        text: "Aa highlighted"
                        color: strengthRow.glyphColor
                        font.pixelSize: 11
                        font.bold: true
                    }
                }
            }

            Rectangle {
                width: form.width
                height: 1
                color: "#343840"
            }

            Item {
                width: form.width
                height: 28

                Text {
                    width: 150
                    text: "Blur mode"
                    color: "#c7cad1"
                    font.pixelSize: 13
                    anchors.verticalCenter: parent.verticalCenter
                }
                Row {
                    anchors.left: parent.left
                    anchors.leftMargin: 160
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8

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
            }

            Item {
                width: form.width
                height: 26

                Text {
                    width: 150
                    text: "Blur strength"
                    color: "#c7cad1"
                    font.pixelSize: 13
                    anchors.verticalCenter: parent.verticalCenter
                }
                Slider {
                    anchors.left: parent.left
                    anchors.leftMargin: 160
                    anchors.verticalCenter: parent.verticalCenter
                    width: form.width - 160 - 52
                    from: 1
                    to: 64
                    value: settings.blurStrength
                    onMoved: function (strength) { settings.blurStrength = strength }
                }
                Text {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    text: settings.blurStrength
                    color: "#e9eaee"
                    font.pixelSize: 12
                }
            }
        }
    }

    FolderDialog {
        id: folderDialog

        title: "Choose the save folder"
        onAccepted: settings.saveDirectory = selectedFolder.toString()
    }

    component Toggle: Rectangle {
        id: toggle

        property bool checked: false

        signal toggled()

        width: 44
        height: 24
        radius: 12
        color: toggle.checked ? "#3d7eff" : "#3a3e46"

        Rectangle {
            width: 18
            height: 18
            radius: 9
            y: 3
            x: toggle.checked ? toggle.width - 21 : 3
            color: "#ffffff"
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: toggle.toggled()
        }
    }

    component DialogButton: Rectangle {
        id: button

        property string text: ""

        signal clicked()

        width: label.implicitWidth + 24
        height: 26
        radius: 6
        color: hover.containsMouse ? "#343840" : "#2b2e35"

        Text {
            id: label
            anchors.centerIn: parent
            text: button.text
            color: "#e9eaee"
            font.pixelSize: 12
        }

        MouseArea {
            id: hover
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: button.clicked()
        }
    }

    component ModeButton: Rectangle {
        id: modeButton

        property string text: ""
        property bool selected: false

        signal clicked()

        width: modeLabel.implicitWidth + 22
        height: 26
        radius: 6
        color: selected ? "#3d7eff"
                       : (hover.containsMouse ? "#343840" : "#2b2e35")

        Text {
            id: modeLabel
            anchors.centerIn: parent
            text: modeButton.text
            color: selected ? "#ffffff" : "#e9eaee"
            font.pixelSize: 12
        }

        MouseArea {
            id: hover
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: modeButton.clicked()
        }
    }

    component Swatches: Row {
        id: swatches

        property string current: "#ffffff"

        signal picked(string color)

        spacing: 6

        Repeater {
            model: ["#ff453a", "#ff9f0a", "#ffd60a", "#30d158",
                    "#0a84ff", "#bf5af2", "#ffffff", "#000000"]

            delegate: Rectangle {
                width: 22
                height: 22
                radius: 4
                color: modelData
                border.width: swatches.current.toLowerCase() === modelData ? 2 : 1
                border.color: swatches.current.toLowerCase() === modelData
                              ? "#ffffff" : "#4a4e57"

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: swatches.picked(modelData)
                }
            }
        }
    }

    // Fractional slider for the highlighter opacity (0.2-0.9 in 0.05 steps).
    component OpacitySlider: Item {
        id: opacitySlider

        property real from: 0.2
        property real to: 0.9
        property real value: 0.75

        signal moved(real value)

        implicitWidth: 240
        implicitHeight: 26

        Rectangle {
            id: opacityTrack

            anchors.verticalCenter: parent.verticalCenter
            width: parent.width
            height: 4
            radius: 2
            color: "#3a3e46"
        }
        Rectangle {
            anchors.verticalCenter: opacityTrack.verticalCenter
            width: opacitySlider.value <= opacitySlider.from
                   ? 0
                   : (opacitySlider.value - opacitySlider.from)
                     / (opacitySlider.to - opacitySlider.from) * opacityTrack.width
            height: 4
            radius: 2
            color: "#3d7eff"
        }
        Rectangle {
            width: 16
            height: 16
            radius: 8
            color: "#e9eaee"
            anchors.verticalCenter: opacityTrack.verticalCenter
            x: Math.max(0, Math.min(opacityTrack.width - width,
                                    (opacitySlider.value - opacitySlider.from)
                                    / (opacitySlider.to - opacitySlider.from)
                                    * opacityTrack.width - width / 2))
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor

            function setFromX(px) {
                const ratio = Math.max(0, Math.min(1, px / opacityTrack.width))
                const next = Math.round((opacitySlider.from
                                         + ratio * (opacitySlider.to - opacitySlider.from)) * 20) / 20
                if (next !== opacitySlider.value)
                    opacitySlider.moved(next)
            }

            onPressed: setFromX(mouse.x)
            onPositionChanged: if (pressed) setFromX(mouse.x)
        }
    }

    component Slider: Item {
        id: slider

        property int from: 1
        property int to: 64
        property int value: 0

        signal moved(int value)

        implicitWidth: 240
        implicitHeight: 26

        Rectangle {
            id: track

            anchors.verticalCenter: parent.verticalCenter
            width: parent.width
            height: 4
            radius: 2
            color: "#3a3e46"
        }
        Rectangle {
            anchors.verticalCenter: track.verticalCenter
            width: slider.value <= slider.from
                   ? 0
                   : (slider.value - slider.from) / (slider.to - slider.from) * track.width
            height: 4
            radius: 2
            color: "#3d7eff"
        }
        Rectangle {
            width: 16
            height: 16
            radius: 8
            color: "#e9eaee"
            anchors.verticalCenter: track.verticalCenter
            x: Math.max(0, Math.min(track.width - width,
                                    (slider.value - slider.from)
                                    / (slider.to - slider.from) * track.width - width / 2))
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor

            function setFromX(px) {
                const ratio = Math.max(0, Math.min(1, px / track.width))
                slider.moved(Math.round(slider.from + ratio * (slider.to - slider.from)))
            }

            onPressed: setFromX(mouse.x)
            onPositionChanged: if (pressed) setFromX(mouse.x)
        }
    }
}
