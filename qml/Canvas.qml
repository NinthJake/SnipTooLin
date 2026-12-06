import QtQuick

// The image plus the drawing surface. Pointer input is translated into image
// pixels here, so strokes are stored resolution-independent.
Item {
    id: canvas

    property string tool: ""
    property color strokeColor: "#ffffff"
    property real strokeWidth: 4

    readonly property bool drawingTool: tool === "pen" || tool === "highlight"
    readonly property size imageSize: document.imageSize
    readonly property bool hasImage: imageSize.width > 0 && imageSize.height > 0

    // Image pixels per canvas item pixel.
    readonly property real pixelScale: hasImage
        ? Math.min(width / imageSize.width, height / imageSize.height)
        : 1

    // Where the image sits inside this item (item coordinates).
    readonly property rect imageRect: {
        if (!hasImage)
            return Qt.rect(0, 0, 0, 0)
        const w = imageSize.width * pixelScale
        const h = imageSize.height * pixelScale
        return Qt.rect(Math.round((width - w) / 2), Math.round((height - h) / 2),
                       w, h)
    }

    // Canvas item coordinates -> image pixel coordinates.
    function imagePoint(x, y) {
        const r = imageRect
        if (r.width <= 0 || r.height <= 0)
            return Qt.point(-1, -1)
        return Qt.point((x - r.x) / pixelScale, (y - r.y) / pixelScale)
    }

    // Image pixel coordinates -> canvas item coordinates.
    function itemPoint(imageX, imageY) {
        const r = imageRect
        return Qt.point(r.x + imageX * pixelScale, r.y + imageY * pixelScale)
    }

    function insideImage(point) {
        return hasImage && point.x >= 0 && point.y >= 0
                && point.x <= imageSize.width && point.y <= imageSize.height
    }

    Rectangle {
        anchors.fill: parent
        color: "#141518"
    }

    Image {
        id: imageItem
        x: canvas.imageRect.x
        y: canvas.imageRect.y
        width: canvas.imageRect.width
        height: canvas.imageRect.height
        source: document.imageUrl
        fillMode: Image.Stretch
        smooth: true
        asynchronous: false
    }

    MouseArea {
        id: surface
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton
        cursorShape: canvas.drawingTool ? Qt.CrossCursor : Qt.ArrowCursor

        onPressed: (mouse) => {
            if (!canvas.drawingTool || !canvas.hasImage)
                return
            const point = canvas.imagePoint(mouse.x, mouse.y)
            if (!canvas.insideImage(point))
                return
            document.annotations.beginStroke(canvas.tool, canvas.strokeColor,
                                             canvas.strokeWidth, point.x, point.y)
        }

        onPositionChanged: (mouse) => {
            if (!document.annotations.drawing)
                return
            // A drag keeps the implicit grab outside the item; stray events
            // from other pointer devices arrive with positions outside the
            // canvas and must not bend the stroke.
            if (mouse.x < 0 || mouse.y < 0
                    || mouse.x > canvas.width || mouse.y > canvas.height)
                return
            const point = canvas.imagePoint(mouse.x, mouse.y)
            document.annotations.appendStrokePoint(point.x, point.y)
        }

        onReleased: document.annotations.endStroke()
        onCanceled: document.annotations.cancelStroke()
    }
}
