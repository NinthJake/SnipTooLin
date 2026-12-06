import QtQuick

// Right-hand side panel fed by OcrController: recognised text, per-line copy,
// a word count and the optional word outlines.
Item {
    id: panel

    width: 320
    visible: ocr.panelVisible

    Rectangle {
        anchors.fill: parent
        color: "#1a1c20"
    }
    Rectangle {
        width: 1
        height: parent.height
        color: "#2e3138"
    }

    Item {
        id: header
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 12
        height: 26

        Text {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            text: "Text"
            color: "#e9eaee"
            font.pixelSize: 15
            font.bold: true
        }
        PanelButton {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            label: "Close"
            onClicked: ocr.closePanel()
        }
    }

    Column {
        id: status
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        anchors.topMargin: 10
        spacing: 6

        Text {
            width: parent.width
            visible: ocr.busy
            text: "Reading text…"
            color: "#9aa0aa"
            font.pixelSize: 13
        }
        Text {
            width: parent.width
            visible: !ocr.busy && ocr.error !== ""
            text: ocr.error
            wrapMode: Text.Wrap
            color: "#ff9f92"
            font.pixelSize: 13
        }
        Text {
            width: parent.width
            visible: !ocr.busy && ocr.error === "" && ocr.text === ""
            text: "No text found in that area."
            wrapMode: Text.Wrap
            color: "#9aa0aa"
            font.pixelSize: 13
        }
        Text {
            width: parent.width
            visible: ocr.text !== ""
            text: "Click a line to copy it."
            color: "#6f7681"
            font.pixelSize: 11
        }
    }

    Flickable {
        id: textFlick
        anchors.top: status.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: footer.top
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        anchors.topMargin: 8
        anchors.bottomMargin: 10
        visible: ocr.text !== "" && !ocr.busy
        clip: true
        contentWidth: width
        contentHeight: textColumn.height

        Column {
            id: textColumn
            width: textFlick.width
            spacing: 2

            Repeater {
                model: ocr.lines
                delegate: TextEdit {
                    width: textColumn.width
                    text: modelData
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.Wrap
                    textFormat: TextEdit.PlainText
                    color: ocr.copiedLine === index ? "#8fd07a" : "#dfe2e8"
                    selectionColor: "#3d6fa8"
                    selectedTextColor: "#ffffff"
                    font.pixelSize: 15
                    leftPadding: 2
                    rightPadding: 2
                    topPadding: 1
                    bottomPadding: 1

                    TapHandler {
                        onTapped: ocr.copyLine(index)
                    }
                }
            }
        }
    }

    Item {
        id: footer
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: copyAll.top
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        anchors.bottomMargin: 8
        height: 24

        Text {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            visible: ocr.text !== ""
            text: "recognised " + ocr.wordCount
                  + (ocr.wordCount === 1 ? " word" : " words")
                  + " / " + ocr.lineCount
                  + (ocr.lineCount === 1 ? " line" : " lines")
            color: "#8f96a1"
            font.pixelSize: 12
        }
        PanelButton {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            label: "Boxes"
            active: ocr.showBoxes
            onClicked: ocr.showBoxes = !ocr.showBoxes
        }
    }

    Rectangle {
        id: copyAll
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 12
        height: 32
        radius: 6
        enabled: ocr.text !== ""
        color: !enabled ? "#26282d"
                        : (copyHover.containsMouse ? "#343840" : "#2b2e35")

        Text {
            anchors.centerIn: parent
            text: "Copy all"
            color: "#e9eaee"
            font.pixelSize: 13
            opacity: copyAll.enabled ? 1 : 0.4
        }

        MouseArea {
            id: copyHover
            anchors.fill: parent
            enabled: copyAll.enabled
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: ocr.copyAll()
        }
    }

    component PanelButton: Rectangle {
        id: button

        property string label: ""
        property bool active: false

        signal clicked()

        width: labelText.implicitWidth + 20
        height: 24
        radius: 6
        color: button.active ? "#33402f"
                               : (hoverArea.containsMouse ? "#343840" : "#2b2e35")
        border.width: button.active ? 1 : 0
        border.color: "#7fbf6a"

        Text {
            id: labelText
            anchors.centerIn: parent
            text: button.label
            color: "#e9eaee"
            font.pixelSize: 12
        }

        MouseArea {
            id: hoverArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: button.clicked()
        }
    }
}
