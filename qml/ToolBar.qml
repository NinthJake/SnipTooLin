import QtQuick

// Top header: the two actions that exist today plus the undo/redo slots the
// tools will drive later.
Item {
    id: bar

    signal copyRequested()
    signal saveRequested()
    signal settingsRequested()

    Rectangle {
        anchors.fill: parent
        color: "#202227"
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
        spacing: 8

        BarButton {
            text: "Copy"
            onClicked: bar.copyRequested()
        }
        BarButton {
            text: "Save"
            onClicked: bar.saveRequested()
        }
        BarButton {
            text: "Undo"
            enabled: document.canUndo
            onClicked: document.undo()
        }
        BarButton {
            text: "Redo"
            enabled: document.canRedo
            onClicked: document.redo()
        }
    }

    Row {
        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter

        BarButton {
            text: "\u2699"
            onClicked: bar.settingsRequested()
        }
    }

    component BarButton: Rectangle {
        id: button

        property string text: ""

        signal clicked()

        width: label.implicitWidth + 26
        height: 30
        radius: 6
        color: !button.enabled ? "#26282d"
                               : (hoverArea.containsMouse ? "#343840" : "#2b2e35")
        opacity: button.enabled ? 1 : 0.45

        Text {
            id: label
            anchors.centerIn: parent
            text: button.text
            color: "#e9eaee"
            font.pixelSize: 13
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
