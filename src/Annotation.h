#pragma once

#include <QColor>
#include <QPointF>
#include <QString>
#include <QVector>

// One mark on the image. Points and sizes are in image pixels, so a mark
// looks the same at any window size.
struct Annotation
{
    enum class Tool {
        Pen,
        Highlight,
        Shape,
        Blur, // redaction brush; never stored above the image, see below
        // Text is added by the later tool task.
    };

    enum class ShapeKind {
        Rect,
        Ellipse,
        Arrow,
        Line,
    };

    enum class BlurMode {
        Gaussian,
        Scramble,
    };

    Tool tool = Tool::Pen;
    QColor color = Qt::red;   // stroke colour (pen/highlight too)
    qreal width = 4.0;        // stroke/outline width; 0 = no outline for shapes
    QVector<QPointF> points;  // pen path; shapes use first/last as the bounds
    ShapeKind shapeKind = ShapeKind::Rect;
    QColor fill;              // shape interior; invalid = transparent

    int strength = 0;         // blur radius / scramble block size
    BlurMode blurMode = BlurMode::Gaussian;
    qreal highlightOpacity = 0.75; // multiply strength for the highlighter

    static QString toolName(Tool tool);
    static bool toolFromName(const QString &name, Tool *tool);
    static QString shapeName(ShapeKind kind);
    static bool shapeFromName(const QString &name, ShapeKind *kind);
    static QString blurModeName(BlurMode mode);
    static bool blurModeFromName(const QString &name, BlurMode *mode);
};
