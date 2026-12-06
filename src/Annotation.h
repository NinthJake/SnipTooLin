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
        // Shape, Blur and Text are added by the later tool tasks.
    };

    Tool tool = Tool::Pen;
    QColor color = Qt::red;
    qreal width = 4.0;
    QVector<QPointF> points;

    static QString toolName(Tool tool);
    static bool toolFromName(const QString &name, Tool *tool);
};
