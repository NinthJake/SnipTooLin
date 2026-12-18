import QtQuick

// The image plus the drawing surface. Pointer input is translated into image
// pixels here, so strokes are stored resolution-independent. The text tool
// drags an OCR region instead of drawing.
Item {
    id: canvas
    objectName: "canvas"
    clip: true

    // "pen"/"highlight" draw, "shape" drags a shape, "blur" redacts, "text"
    // picks an OCR region, "" is view-only.
    property string tool: ""
    property color strokeColor: "#ffffff"
    property real strokeWidth: 4
    property real highlightOpacity: 0.75
    property string blurMode: "scramble"
    property int blurStrength: 12
    property real blurSize: 48
    // Shape style: filled draws the interior in fillColor, outline does not.
    // shapeKind is one of rect|ellipse|arrow|line; the last one chosen stays.
    property color fillColor: "transparent"
    property bool filled: false
    property string shapeKind: "rect"
    property point shapeAnchor: Qt.point(0, 0)

    // OCR drag state, in canvas item coordinates. Drawn only while the mouse
    // is down, so it can never end up in a screenshot, the dump or the undo
    // stack.
    property point dragStart: Qt.point(0, 0)
    property rect dragRect: Qt.rect(0, 0, 0, 0)

    signal ocrRegionSelected(int x, int y, int width, int height)

    readonly property bool isShape: tool === "shape"
    readonly property bool blurTool: tool === "blur"
    readonly property bool drawingTool: tool === "pen" || tool === "highlight"
                             || isShape || blurTool
    readonly property size imageSize: document.imageSize
    readonly property bool hasImage: imageSize.width > 0 && imageSize.height > 0

    // View state. At fit the image is centred and follows the window size;
    // otherwise zoomScale (item px per image px) and the image point shown at
    // the item centre (centerX/centerY) define the view. Panning and zooming
    // only change this mapping: annotations are stored in image pixels and
    // the saved image is always the full-resolution document.
    property bool fitMode: true
    property real zoomScale: 1
    property real centerX: 0
    property real centerY: 0

    readonly property real maxScale: 32
    // Fit the image into the canvas, but never enlarge it beyond 1:1: a
    // 100x100 capture opens at its own size in the minimum window instead of
    // being blown up. The zoom floor is the same scale.
    readonly property real fitScale: hasImage && width > 0 && height > 0
        ? Math.min(1, Math.min(width / imageSize.width, height / imageSize.height))
        : 1
    readonly property real minScale: fitScale

    // Item pixels per image pixel.
    readonly property real pixelScale: fitMode
        ? fitScale
        : Math.max(minScale, Math.min(maxScale, zoomScale))

    // Where the image sits inside this item (item coordinates). Larger than
    // the item on an axis the image overflows.
    readonly property rect imageRect: {
        if (!hasImage)
            return Qt.rect(0, 0, 0, 0)
        const s = pixelScale
        const w = imageSize.width * s
        const h = imageSize.height * s
        if (fitMode)
            return Qt.rect(Math.round((width - w) / 2), Math.round((height - h) / 2), w, h)
        return Qt.rect(axisOrigin(width, w, centerX * s),
                       axisOrigin(height, h, centerY * s), w, h)
    }

    // Origin of the image along one axis for the image point `centre` (item
    // px) shown at the view centre. The view is free: the image may leave the
    // item on any side, but at least keepVisible px of it (all of it, if
    // smaller) stay in view so it cannot be lost.
    readonly property real keepVisible: 64
    function axisOrigin(view, size, centre) {
        const keep = Math.min(keepVisible, size)
        return Math.min(view - keep, Math.max(keep - size, view / 2 - centre))
    }

    // Shows image point (ix, iy) at item position (px, py) at scale s and
    // stores the resulting view. Reaching the fit scale this way (wheel,
    // setView) re-enters fit mode, which re-centres; panning never does.
    function setViewAt(s, ix, iy, px, py, allowFit) {
        if (!hasImage)
            return
        s = Math.max(minScale, Math.min(maxScale, s))
        if (allowFit !== false && s <= fitScale * (1 + 1e-9)) {
            fitMode = true
            return
        }
        const ox = axisOrigin(width, imageSize.width * s, ix * s - px + width / 2)
        const oy = axisOrigin(height, imageSize.height * s, iy * s - py + height / 2)
        zoomScale = s
        fitMode = false
        centerX = (width / 2 - ox) / s
        centerY = (height / 2 - oy) / s
    }

    // Zoom (item px per image px) with image point (cx, cy) at the centre.
    // The centre is stored as asked: imageRect applies the keep-64 rule when
    // it is evaluated, so a call made before the window has its real size
    // (--dump) is not clamped against a bogus one.
    function setView(scale, cx, cy) {
        if (!hasImage)
            return
        const s = Math.max(minScale, Math.min(maxScale, scale))
        if (s <= fitScale * (1 + 1e-9)) {
            fitMode = true
            return
        }
        zoomScale = s
        fitMode = false
        centerX = cx
        centerY = cy
    }

    function zoomBy(factor, px, py) {
        const p = imagePoint(px, py)
        setViewAt(pixelScale * factor, p.x, p.y, px, py)
    }

    // Moves the image by (dx, dy) item px, at any zoom including fit.
    function panBy(dx, dy) {
        const r = imageRect
        const s = pixelScale
        setViewAt(s, (width / 2 - (r.x + dx)) / s, (height / 2 - (r.y + dy)) / s,
                  width / 2, height / 2, false)
    }

    function fitToView() {
        fitMode = true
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

    function clampToImage(x, y) {
        // The visible part of the image: when zoomed it is cut by the item.
        const r = imageRect
        const left = Math.max(r.x, 0)
        const top = Math.max(r.y, 0)
        const right = Math.min(r.x + r.width, width)
        const bottom = Math.min(r.y + r.height, height)
        return Qt.point(Math.max(left, Math.min(right, x)),
                        Math.max(top, Math.min(bottom, y)))
    }

    // Drag bounds with the shape modifiers: Shift makes a square/circle or
    // snaps a line to 45 degrees, Alt grows from the press point as centre.
    // Returns [start, end] in whole image pixels.
    function shapeBounds(anchor, current, shift, alt) {
        let dx = current.x - anchor.x
        let dy = current.y - anchor.y
        const lineLike = shapeKind === "line" || shapeKind === "arrow"
        if (shift) {
            if (lineLike) {
                const length = Math.hypot(dx, dy)
                let angle = Math.atan2(dy, dx)
                angle = Math.round(angle / (Math.PI / 4)) * (Math.PI / 4)
                dx = Math.cos(angle) * length
                dy = Math.sin(angle) * length
            } else {
                const side = Math.max(Math.abs(dx), Math.abs(dy))
                dx = (dx < 0 ? -1 : 1) * side
                dy = (dy < 0 ? -1 : 1) * side
            }
        }
        if (alt)
            return [Qt.point(Math.round(anchor.x - dx), Math.round(anchor.y - dy)),
                    Qt.point(Math.round(anchor.x + dx), Math.round(anchor.y + dy))]
        return [Qt.point(Math.round(anchor.x), Math.round(anchor.y)),
                Qt.point(Math.round(anchor.x + dx), Math.round(anchor.y + dy))]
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
        // Smooth when zoomed out, nearest-pixel above 100% to keep pixels sharp.
        smooth: canvas.pixelScale < 1
        mipmap: canvas.pixelScale < 1
        asynchronous: false
    }

    // Word outlines from the OCR panel, in image pixels scaled like the image.
    Item {
        id: boxLayer
        anchors.fill: parent
        visible: ocr.showBoxes
        Repeater {
            model: ocr.showBoxes ? ocr.boxes : []
            delegate: Rectangle {
                readonly property rect wordBox: modelData
                x: canvas.imageRect.x + wordBox.x * canvas.pixelScale
                y: canvas.imageRect.y + wordBox.y * canvas.pixelScale
                width: Math.max(1, wordBox.width * canvas.pixelScale)
                height: Math.max(1, wordBox.height * canvas.pixelScale)
                color: "transparent"
                border.color: "#6fb8ff"
                border.width: 1
            }
        }
    }

    // The plain wheel zooms around the cursor; pixelDelta (touchpads) zooms
    // proportionally, mouse notches use a fixed step.
    WheelHandler {
        // The default (mouse and touchpad) rejects the Wayland pointer's
        // wheel events, so a real mouse never zoomed.
        acceptedDevices: PointerDevice.AllDevices
        acceptedModifiers: Qt.NoModifier
        onWheel: event => {
            // A real mouse wheel also reports a pixelDelta (15 per notch) but
            // has no scroll phase: take the notch step. Touchpads report a
            // phase and a continuous pixelDelta.
            const continuous = event.phase !== Qt.NoScrollPhase && event.pixelDelta.y !== 0
            const d = continuous
                ? Math.exp(event.pixelDelta.y * 0.004)
                : Math.pow(1.2, event.angleDelta.y / 120)
            if (d !== 1)
                canvas.zoomBy(d, point.position.x, point.position.y)
        }
    }

    // Left drag belongs to the tools, so the view pans with the middle button.
    DragHandler {
        id: panDrag
        target: null
        acceptedButtons: Qt.MiddleButton
        property real lastX: 0
        property real lastY: 0
        onActiveChanged: { lastX = 0; lastY = 0 }
        onTranslationChanged: {
            if (!active)
                return
            canvas.panBy(translation.x - lastX, translation.y - lastY)
            lastX = translation.x
            lastY = translation.y
        }
    }

    // Double middle click always fits; a double left click only when no tool
    // is active, since every tool uses the left button.
    TapHandler {
        acceptedButtons: Qt.MiddleButton
        onDoubleTapped: canvas.fitToView()
    }
    TapHandler {
        acceptedButtons: Qt.LeftButton
        enabled: canvas.tool === ""
        onDoubleTapped: canvas.fitToView()
    }

    // Freehand drawing: only active for the drawing tools, so it never
    // swallows the text tool's drags.
    MouseArea {
        id: surface
        anchors.fill: parent
        enabled: canvas.drawingTool
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton
        cursorShape: Qt.CrossCursor

        onPressed: (mouse) => {
            if (!canvas.drawingTool || !canvas.hasImage)
                return
            const point = canvas.imagePoint(mouse.x, mouse.y)
            if (!canvas.insideImage(point))
                return
            if (canvas.blurTool) {
                document.annotations.beginBlurStroke(
                    canvas.blurMode, canvas.blurSize, canvas.blurStrength,
                    point.x, point.y)
                return
            }
            if (canvas.isShape) {
                canvas.shapeAnchor = point
                const bounds = canvas.shapeBounds(
                    point, point, (mouse.modifiers & Qt.ShiftModifier) !== 0,
                    (mouse.modifiers & Qt.AltModifier) !== 0)
                document.annotations.beginShape(
                    canvas.shapeKind, canvas.strokeColor.toString(),
                    canvas.strokeWidth,
                    canvas.filled ? canvas.fillColor.toString() : "",
                    bounds[0].x, bounds[0].y, bounds[1].x, bounds[1].y)
                return
            }
            document.annotations.beginStroke(canvas.tool, canvas.strokeColor,
                                             canvas.strokeWidth,
                                             canvas.highlightOpacity,
                                             point.x, point.y)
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
            if (canvas.isShape) {
                const bounds = canvas.shapeBounds(
                    canvas.shapeAnchor, point,
                    (mouse.modifiers & Qt.ShiftModifier) !== 0,
                    (mouse.modifiers & Qt.AltModifier) !== 0)
                document.annotations.updateShape(bounds[0].x, bounds[0].y,
                                                 bounds[1].x, bounds[1].y)
                return
            }
            document.annotations.appendStrokePoint(point.x, point.y)
        }

        onReleased: document.annotations.endStroke()
        onCanceled: document.annotations.cancelStroke()
    }

    // Live selection while dragging; hidden the moment the mouse is released.
    Rectangle {
        visible: textDrag.pressed && dragRect.width > 0 && dragRect.height > 0
        x: dragRect.x
        y: dragRect.y
        width: dragRect.width
        height: dragRect.height
        color: "#22ffffff"
        border.color: "#ffffff"
        border.width: 1
    }

    MouseArea {
        id: textDrag
        anchors.fill: parent
        enabled: canvas.tool === "text"
        cursorShape: Qt.CrossCursor

        onPressed: (mouse) => {
            const p = canvas.clampToImage(mouse.x, mouse.y)
            canvas.dragStart = p
            canvas.dragRect = Qt.rect(p.x, p.y, 0, 0)
        }

        onPositionChanged: (mouse) => {
            if (!pressed)
                return
            const p = canvas.clampToImage(mouse.x, mouse.y)
            canvas.dragRect = Qt.rect(Math.min(canvas.dragStart.x, p.x),
                                      Math.min(canvas.dragStart.y, p.y),
                                      Math.abs(p.x - canvas.dragStart.x),
                                      Math.abs(p.y - canvas.dragStart.y))
        }

        onReleased: {
            // Read the values out: assigning dragRect back below would also
            // zero a rect taken straight from the property (QML value alias).
            const r = Qt.rect(canvas.dragRect.x, canvas.dragRect.y,
                              canvas.dragRect.width, canvas.dragRect.height)
            if (r.width < 3 || r.height < 3) {
                canvas.dragRect = Qt.rect(0, 0, 0, 0)
                return
            }
            const topLeft = canvas.imagePoint(r.x, r.y)
            const bottomRight = canvas.imagePoint(r.x + r.width, r.y + r.height)
            const x = Math.round(Math.min(topLeft.x, bottomRight.x))
            const y = Math.round(Math.min(topLeft.y, bottomRight.y))
            const width = Math.round(Math.max(topLeft.x, bottomRight.x)) - x
            const height = Math.round(Math.max(topLeft.y, bottomRight.y)) - y
            canvas.dragRect = Qt.rect(0, 0, 0, 0)
            canvas.ocrRegionSelected(x, y, width, height)
        }
    }
}
