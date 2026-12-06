import QtQuick

// Shows the document fit to the available area: centred, aspect ratio kept,
// smooth scaling only. Everything else maps pointer positions through
// imagePoint()/itemPoint(), so later tools work in image pixels.
Item {
    id: canvas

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
}
