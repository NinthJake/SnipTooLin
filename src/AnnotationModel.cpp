#include "AnnotationModel.h"

#include <QJsonObject>
#include <QJsonValue>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QtMath>

namespace {

QPainterPath strokePath(const QVector<QPointF> &points)
{
    QPainterPath path;
    if (points.isEmpty())
        return path;
    path.moveTo(points.first());
    if (points.size() == 2) {
        path.lineTo(points.at(1));
        return path;
    }
    // Quadratic smoothing through the sampled points: each control point pulls
    // the curve, segment ends sit on the midpoints of neighbouring samples.
    for (int i = 1; i < points.size() - 1; ++i)
        path.quadTo(points.at(i), (points.at(i) + points.at(i + 1)) / 2.0);
    path.lineTo(points.last());
    return path;
}

void drawShape(QPainter &painter, const Annotation &annotation)
{
    if (annotation.points.size() < 2)
        return;
    const QPointF p0 = annotation.points.first();
    const QPointF p1 = annotation.points.last();
    const QRectF bounds = QRectF(p0, p1).normalized();

    QColor stroke = annotation.color;
    stroke.setAlpha(255);
    QPen pen(stroke);
    pen.setWidthF(qMax<qreal>(0.0, annotation.width));
    pen.setJoinStyle(Qt::MiterJoin);
    pen.setCapStyle(Qt::RoundCap);
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);

    switch (annotation.shapeKind) {
    case Annotation::ShapeKind::Rect:
    case Annotation::ShapeKind::Ellipse:
        if (annotation.fill.isValid()) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(annotation.fill);
            if (annotation.shapeKind == Annotation::ShapeKind::Rect)
                painter.drawRect(bounds);
            else
                painter.drawEllipse(bounds);
        }
        if (annotation.width > 0) {
            painter.setPen(pen);
            painter.setBrush(Qt::NoBrush);
            if (annotation.shapeKind == Annotation::ShapeKind::Rect)
                painter.drawRect(bounds);
            else
                painter.drawEllipse(bounds);
        }
        break;
    case Annotation::ShapeKind::Line:
        if (annotation.width <= 0)
            return;
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        painter.drawLine(p0, p1);
        break;
    case Annotation::ShapeKind::Arrow: {
        if (annotation.width <= 0)
            return;
        const QLineF line(p0, p1);
        const qreal length = line.length();
        if (length < 0.5)
            return;
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        painter.drawLine(p0, p1);

        // Head size follows the stroke width, but never outgrows the arrow.
        const qreal headLength =
            qMin(length, qMax<qreal>(6.0, annotation.width * 4.0));
        const qreal halfWidth = headLength * 0.45;
        const QPointF unit = (p1 - p0) / length;
        const QPointF base = p1 - unit * headLength;
        const QPointF normal(-unit.y(), unit.x());
        QPolygonF head;
        head << p1 << base + normal * halfWidth << base - normal * halfWidth;
        painter.setPen(Qt::NoPen);
        painter.setBrush(stroke);
        painter.drawPolygon(head);
        break;
    }
    }
}

void drawAnnotation(QPainter &painter, const Annotation &annotation)
{
    if (annotation.tool == Annotation::Tool::Shape) {
        drawShape(painter, annotation);
        return;
    }

    QColor color = annotation.color;
    if (annotation.tool == Annotation::Tool::Highlight) {
        // Flat, translucent yellow by default, multiplied so dark text below
        // stays dark instead of being painted over.
        color.setAlpha(qRound(255 * 0.35));
        painter.setCompositionMode(QPainter::CompositionMode_Multiply);
    } else {
        color.setAlpha(255);
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    }

    if (annotation.points.isEmpty())
        return;

    if (annotation.points.size() == 1) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        const qreal radius = qMax<qreal>(0.5, annotation.width / 2.0);
        painter.drawEllipse(annotation.points.first(), radius, radius);
        return;
    }

    QPen pen(color);
    pen.setWidthF(qMax<qreal>(0.5, annotation.width));
    pen.setJoinStyle(Qt::RoundJoin);
    pen.setCapStyle(annotation.tool == Annotation::Tool::Pen ? Qt::RoundCap
                                                             : Qt::FlatCap);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(strokePath(annotation.points));
}

} // namespace

QString Annotation::toolName(Tool tool)
{
    switch (tool) {
    case Tool::Pen:
        return QStringLiteral("pen");
    case Tool::Highlight:
        return QStringLiteral("highlight");
    case Tool::Shape:
        return QStringLiteral("shape");
    }
    return {};
}

bool Annotation::toolFromName(const QString &name, Tool *tool)
{
    if (name == QLatin1String("pen")) {
        *tool = Tool::Pen;
        return true;
    }
    if (name == QLatin1String("highlight") || name == QLatin1String("highlighter")) {
        *tool = Tool::Highlight;
        return true;
    }
    if (name == QLatin1String("shape")) {
        *tool = Tool::Shape;
        return true;
    }
    return false;
}

QString Annotation::shapeName(ShapeKind kind)
{
    switch (kind) {
    case ShapeKind::Rect:
        return QStringLiteral("rect");
    case ShapeKind::Ellipse:
        return QStringLiteral("ellipse");
    case ShapeKind::Arrow:
        return QStringLiteral("arrow");
    case ShapeKind::Line:
        return QStringLiteral("line");
    }
    return {};
}

bool Annotation::shapeFromName(const QString &name, ShapeKind *kind)
{
    for (const ShapeKind candidate : {ShapeKind::Rect, ShapeKind::Ellipse,
                                      ShapeKind::Arrow, ShapeKind::Line}) {
        if (name == shapeName(candidate)) {
            *kind = candidate;
            return true;
        }
    }
    return false;
}

AnnotationModel::AnnotationModel(QObject *parent)
    : QObject(parent)
{
}

void AnnotationModel::beginStroke(const QString &tool, const QString &color,
                                  qreal width, qreal x, qreal y)
{
    Annotation::Tool parsedTool = Annotation::Tool::Pen;
    if (!Annotation::toolFromName(tool, &parsedTool))
        return;

    QColor parsedColor(color);
    if (!parsedColor.isValid()) {
        parsedColor = parsedTool == Annotation::Tool::Highlight
                          ? QColor(QStringLiteral("#ffeb3b"))
                          : QColor(QStringLiteral("#ff0000"));
    }

    m_active = Annotation();
    m_active.tool = parsedTool;
    m_active.color = parsedColor;
    m_active.width = qMax<qreal>(0.5, width);
    m_active.points = {QPointF(x, y)};
    m_drawing = true;
    emit strokeChanged();
}

void AnnotationModel::appendStrokePoint(qreal x, qreal y)
{
    if (!m_drawing)
        return;
    m_active.points.append(QPointF(x, y));
    emit strokeChanged();
}

void AnnotationModel::beginShape(const QString &kind, const QString &stroke,
                                 qreal strokeWidth, const QString &fill,
                                 qreal x0, qreal y0, qreal x1, qreal y1)
{
    Annotation::ShapeKind parsedKind = Annotation::ShapeKind::Rect;
    if (!Annotation::shapeFromName(kind, &parsedKind))
        return;
    const QColor strokeColor(stroke);
    if (!strokeColor.isValid())
        return;

    m_active = Annotation();
    m_active.tool = Annotation::Tool::Shape;
    m_active.shapeKind = parsedKind;
    m_active.color = strokeColor;
    m_active.width = qMax<qreal>(0.0, strokeWidth);
    m_active.fill = QColor(fill); // invalid when QML passes "" = transparent
    m_active.points = {QPointF(x0, y0), QPointF(x1, y1)};
    m_drawing = true;
    emit strokeChanged();
}

void AnnotationModel::updateShape(qreal x0, qreal y0, qreal x1, qreal y1)
{
    if (!m_drawing || m_active.tool != Annotation::Tool::Shape)
        return;
    m_active.points = {QPointF(x0, y0), QPointF(x1, y1)};
    emit strokeChanged();
}

void AnnotationModel::endStroke()
{
    if (!m_drawing)
        return;
    m_drawing = false;
    const Annotation finished = m_active;
    m_active = Annotation();
    bool keep = !finished.points.isEmpty();
    if (finished.tool == Annotation::Tool::Shape) {
        // A click (or a drag that returns to its anchor) is not a shape.
        keep = keep && finished.points.size() >= 2
               && finished.points.first() != finished.points.last();
    }
    if (keep)
        commit(finished);
    emit strokeChanged();
}

void AnnotationModel::cancelStroke()
{
    if (!m_drawing)
        return;
    m_drawing = false;
    m_active = Annotation();
    emit strokeChanged();
}

void AnnotationModel::setDefaults(const QColor &penColor, qreal penWidth,
                                  const QColor &highlightColor,
                                  qreal highlightWidth)
{
    m_defaultPenColor = penColor;
    m_defaultPenWidth = penWidth;
    m_defaultHighlightColor = highlightColor;
    m_defaultHighlightWidth = highlightWidth;
}

void AnnotationModel::addAnnotation(const Annotation &annotation)
{
    if (annotation.points.isEmpty())
        return;
    commit(annotation);
}

void AnnotationModel::commit(const Annotation &annotation)
{
    m_undo.append(m_annotations);
    if (m_undo.size() > kMaxUndoDepth)
        m_undo.removeFirst();
    m_redo.clear();
    m_annotations.append(annotation);
    emit changed();
}

void AnnotationModel::undo()
{
    if (m_drawing) {
        cancelStroke();
        return;
    }
    if (m_undo.isEmpty())
        return;
    m_redo.append(m_annotations);
    m_annotations = m_undo.takeLast();
    emit changed();
}

void AnnotationModel::redo()
{
    if (m_drawing)
        return;
    if (m_redo.isEmpty())
        return;
    m_undo.append(m_annotations);
    m_annotations = m_redo.takeLast();
    emit changed();
}

QImage AnnotationModel::renderFinished(const QImage &base) const
{
    QImage canvas = base.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::Antialiasing, true);
    for (const Annotation &annotation : m_annotations)
        drawAnnotation(painter, annotation);
    return canvas;
}

QImage AnnotationModel::render(const QImage &base) const
{
    QImage canvas = renderFinished(base);
    if (m_drawing)
        drawStroke(canvas, m_active);
    return canvas;
}

void AnnotationModel::drawStroke(QImage &canvas, const Annotation &annotation)
{
    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::Antialiasing, true);
    drawAnnotation(painter, annotation);
}

bool AnnotationModel::applyScript(const QJsonArray &ops, QString *error)
{
    for (int index = 0; index < ops.size(); ++index) {
        const QJsonValue value = ops.at(index);
        if (!value.isObject()) {
            *error = QStringLiteral("op %1 is not a JSON object").arg(index + 1);
            return false;
        }
        const QJsonObject op = value.toObject();
        const QString toolName = op.value(QStringLiteral("tool")).toString();
        if (toolName == QLatin1String("undo")) {
            undo();
            continue;
        }
        if (toolName == QLatin1String("redo")) {
            redo();
            continue;
        }
        if (toolName == QLatin1String("shape")) {
            Annotation shape;
            shape.tool = Annotation::Tool::Shape;
            const QString kindName = op.value(QStringLiteral("kind")).toString();
            if (!Annotation::shapeFromName(kindName, &shape.shapeKind)) {
                *error = QStringLiteral(
                             "op %1: kind must be rect, ellipse, arrow or line")
                             .arg(index + 1);
                return false;
            }
            const QJsonValue x0 = op.value(QStringLiteral("x0"));
            const QJsonValue y0 = op.value(QStringLiteral("y0"));
            const QJsonValue x1 = op.value(QStringLiteral("x1"));
            const QJsonValue y1 = op.value(QStringLiteral("y1"));
            if (!x0.isDouble() || !y0.isDouble() || !x1.isDouble() || !y1.isDouble()) {
                *error = QStringLiteral("op %1: shape needs numeric x0, y0, x1, y1")
                             .arg(index + 1);
                return false;
            }
            shape.points = {QPointF(x0.toDouble(), y0.toDouble()),
                            QPointF(x1.toDouble(), y1.toDouble())};

            const QColor stroke(op.value(QStringLiteral("stroke")).toString());
            if (!stroke.isValid()) {
                *error = QStringLiteral("op %1: needs a stroke colour")
                             .arg(index + 1);
                return false;
            }
            shape.color = stroke;

            const qreal strokeWidth =
                op.value(QStringLiteral("strokeWidth")).toDouble(3.0);
            const bool lineLike = shape.shapeKind == Annotation::ShapeKind::Line
                                  || shape.shapeKind == Annotation::ShapeKind::Arrow;
            if (!qIsFinite(strokeWidth) || strokeWidth < 0.0 || strokeWidth > 16.0
                || (lineLike && strokeWidth <= 0.0)) {
                *error = QStringLiteral("op %1: strokeWidth must be 0-16 "
                                        "(positive for line/arrow)")
                             .arg(index + 1);
                return false;
            }
            shape.width = strokeWidth;

            const QJsonValue fillValue = op.value(QStringLiteral("fill"));
            if (!fillValue.isNull() && !fillValue.isUndefined()) {
                const QColor fill(fillValue.toString());
                if (!fill.isValid()) {
                    *error = QStringLiteral("op %1: fill must be a colour or null")
                                 .arg(index + 1);
                    return false;
                }
                shape.fill = fill;
            }
            addAnnotation(shape);
            continue;
        }

        Annotation annotation;
        if (!Annotation::toolFromName(toolName, &annotation.tool)) {
            *error = QStringLiteral("op %1: unknown tool \"%2\"")
                         .arg(index + 1)
                         .arg(toolName);
            return false;
        }

        const bool highlight = annotation.tool == Annotation::Tool::Highlight;
        QColor color = QColor(op.value(QStringLiteral("color")).toString());
        if (!color.isValid())
            color = highlight ? m_defaultHighlightColor : m_defaultPenColor;
        if (!color.isValid()) {
            *error = QStringLiteral("op %1: needs a colour").arg(index + 1);
            return false;
        }
        annotation.color = color;

        const qreal defaultWidth =
            highlight ? m_defaultHighlightWidth : m_defaultPenWidth;
        const qreal width = op.value(QStringLiteral("width")).toDouble(defaultWidth);
        if (!qIsFinite(width) || width <= 0.0) {
            *error = QStringLiteral("op %1: width must be a positive number")
                         .arg(index + 1);
            return false;
        }
        annotation.width = width;

        const QJsonValue pointsValue = op.value(QStringLiteral("points"));
        if (!pointsValue.isArray()) {
            *error = QStringLiteral("op %1: points must be an array of [x, y] pairs")
                         .arg(index + 1);
            return false;
        }
        const QJsonArray points = pointsValue.toArray();
        if (points.isEmpty()) {
            *error = QStringLiteral("op %1: needs at least one point").arg(index + 1);
            return false;
        }
        for (int i = 0; i < points.size(); ++i) {
            const QJsonValue pointValue = points.at(i);
            const QJsonArray point = pointValue.toArray();
            if (!pointValue.isArray() || point.size() < 2
                || !point.at(0).isDouble() || !point.at(1).isDouble()) {
                *error = QStringLiteral("op %1: point %2 is not [x, y]")
                             .arg(index + 1)
                             .arg(i + 1);
                return false;
            }
            annotation.points.append(
                QPointF(point.at(0).toDouble(), point.at(1).toDouble()));
        }

        addAnnotation(annotation);
    }
    return true;
}
