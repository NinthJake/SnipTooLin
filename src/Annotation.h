#pragma once

#include <QColor>
#include <QPointF>
#include <QString>
#include <QVector>

// One mark on the image. Points and width are in image pixels, so a stroke
// looks the same at any window size. T5/T6 extend this with their own fields.
struct Annotation
{
    enum class Tool {
        Pen,
        Highlight,
        Shape,
        // Blur and Text are added by the later tool tasks.
    };

    enum class ShapeKind {
        Rect,
        Ellipse,
        Arrow,
        Line,
    };

    Tool tool = Tool::Pen;
    QColor color = Qt::red;   // stroke colour (pen/highlight too)
    qreal width = 4.0;        // stroke/outline width; 0 = no outline for shapes
    QVector<QPointF> points;  // pen path; shapes use first/last as the bounds
    ShapeKind shapeKind = ShapeKind::Rect;
    QColor fill;              // shape interior; invalid = transparent

    static QString toolName(Tool tool);
    static bool toolFromName(const QString &name, Tool *tool);
    static QString shapeName(ShapeKind kind);
    static bool shapeFromName(const QString &name, ShapeKind *kind);
};
