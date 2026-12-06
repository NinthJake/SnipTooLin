#include "AnnotationModel.h"

#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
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
    if (annotation.tool == Annotation::Tool::Blur)
        return; // redactions are baked into the base image, never drawn here

    QColor color = annotation.color;
    if (annotation.tool == Annotation::Tool::Highlight) {
        // Translucent multiply: the strength is a setting, and because it
        // multiplies, dark text below stays dark instead of being painted over.
        color.setAlpha(qRound(255 * qBound<qreal>(0.0, annotation.highlightOpacity, 1.0)));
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

// Block pixelation: down/up with nearest sampling gives hard blocks, the
// strongest way to destroy text.
QImage pixelated(const QImage &source, int block)
{
    const int width = qMax(1, source.width() / block);
    const int height = qMax(1, source.height() / block);
    const QImage small = source.scaled(width, height, Qt::IgnoreAspectRatio,
                                       Qt::FastTransformation);
    return small.scaled(source.size(), Qt::IgnoreAspectRatio,
                        Qt::FastTransformation);
}

// Wide, gaussian-ish blur without a per-pixel convolution: resample down and
// back up smoothly. Cheap enough for the live preview on a 4K image.
QImage blurred(const QImage &source, int radius)
{
    const int factor = qBound(2, radius, 32);
    const int width = qMax(1, source.width() / factor);
    const int height = qMax(1, source.height() / factor);
    const QImage small = source.scaled(width, height, Qt::IgnoreAspectRatio,
                                       Qt::SmoothTransformation);
    return small.scaled(source.size(), Qt::IgnoreAspectRatio,
                        Qt::SmoothTransformation);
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
    case Tool::Blur:
        return QStringLiteral("blur");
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
    if (name == QLatin1String("blur")) {
        *tool = Tool::Blur;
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

QString Annotation::blurModeName(BlurMode mode)
{
    switch (mode) {
    case BlurMode::Gaussian:
        return QStringLiteral("blur");
    case BlurMode::Scramble:
        return QStringLiteral("scramble");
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

bool Annotation::blurModeFromName(const QString &name, BlurMode *mode)
{
    if (name == QLatin1String("blur")) {
        *mode = BlurMode::Gaussian;
        return true;
    }
    if (name == QLatin1String("scramble")) {
        *mode = BlurMode::Scramble;
        return true;
    }
    return false;
}

AnnotationModel::AnnotationModel(QObject *parent)
    : QObject(parent)
{
}

void AnnotationModel::setAnnotations(const QVector<Annotation> &annotations)
{
    m_annotations = annotations;
}

void AnnotationModel::appendAnnotation(const Annotation &annotation)
{
    m_annotations.append(annotation);
}

void AnnotationModel::beginStroke(const QString &tool, const QString &color,
                                  qreal width, qreal highlightOpacity, qreal x,
                                  qreal y)
{
    Annotation::Tool parsedTool = Annotation::Tool::Pen;
    if (!Annotation::toolFromName(tool, &parsedTool)
        || parsedTool == Annotation::Tool::Blur) {
        return;
    }

    QColor parsedColor(color);
    if (!parsedColor.isValid())
        parsedColor = Qt::red;

    m_active = Annotation();
    m_active.tool = parsedTool;
    m_active.color = parsedColor;
    m_active.width = qMax<qreal>(0.5, width);
    m_active.highlightOpacity = qBound<qreal>(0.0, highlightOpacity, 1.0);
    m_active.points = {QPointF(x, y)};
    m_drawing = true;
    emit strokeChanged();
}

void AnnotationModel::beginBlurStroke(const QString &mode, qreal diameter,
                                      int strength, qreal x, qreal y)
{
    Annotation::BlurMode parsedMode = Annotation::BlurMode::Gaussian;
    if (!Annotation::blurModeFromName(mode, &parsedMode))
        parsedMode = Annotation::BlurMode::Gaussian;

    m_active = Annotation{};
    m_active.tool = Annotation::Tool::Blur;
    m_active.blurMode = parsedMode;
    m_active.width = qBound<qreal>(8.0, diameter, 200.0);
    m_active.strength = qBound(1, strength, 64);
    m_active.points.append(QPointF(x, y));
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
        emit strokeFinished(finished);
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

QImage AnnotationModel::renderFinished(const QImage &base) const
{
    if (m_annotations.isEmpty()
        && base.format() == QImage::Format_ARGB32_Premultiplied) {
        return base; // share the pixels; nothing to paint
    }
    QImage canvas = base.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::Antialiasing, true);
    for (const Annotation &annotation : m_annotations)
        drawAnnotation(painter, annotation);
    return canvas;
}

void AnnotationModel::drawStroke(QImage &canvas, const Annotation &annotation)
{
    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::Antialiasing, true);
    drawAnnotation(painter, annotation);
}

QRect AnnotationModel::redactionBounds(const Annotation &annotation,
                                       const QSize &size)
{
    if (annotation.points.isEmpty() || size.isEmpty())
        return {};
    QPainterPath area;
    const qreal width = qMax<qreal>(2.0, annotation.width);
    if (annotation.points.size() == 1) {
        area.addEllipse(annotation.points.first(), width / 2.0, width / 2.0);
    } else {
        QPainterPathStroker stroker;
        stroker.setWidth(width);
        stroker.setCapStyle(Qt::RoundCap);
        stroker.setJoinStyle(Qt::RoundJoin);
        area = stroker.createStroke(strokePath(annotation.points));
    }
    return area.boundingRect().toAlignedRect().adjusted(-2, -2, 2, 2)
        .intersected(QRect(QPoint(0, 0), size));
}

void AnnotationModel::applyRedaction(QImage &canvas, const Annotation &annotation)
{
    if (annotation.points.isEmpty())
        return;

    // The brush is the stroke thickened to its width, so fast pointer samples
    // leave no gaps and the edge is exactly the brush outline.
    QPainterPath area;
    const qreal width = qMax<qreal>(2.0, annotation.width);
    if (annotation.points.size() == 1) {
        area.addEllipse(annotation.points.first(), width / 2.0, width / 2.0);
    } else {
        QPainterPathStroker stroker;
        stroker.setWidth(width);
        stroker.setCapStyle(Qt::RoundCap);
        stroker.setJoinStyle(Qt::RoundJoin);
        area = stroker.createStroke(strokePath(annotation.points));
    }

    const QRect bounds = redactionBounds(annotation, canvas.size());
    if (bounds.isEmpty())
        return;

    const QImage crop = canvas.copy(bounds);
    const int strength = qMax(1, annotation.strength);
    // Scramble's block size is the strength itself. A gaussian blur widens
    // with the brush as well, so a large brush hides text even below the
    // strength floor that would be enough for a small one.
    const int blurRadius = qMax(strength, qRound(width / 8.0));
    const QImage effect = annotation.blurMode == Annotation::BlurMode::Scramble
                              ? pixelated(crop, strength)
                              : blurred(crop, blurRadius);

    QPainter painter(&canvas);
    // A hard clip keeps every pixel outside the brush exactly as it was, so a
    // redaction never bleeds past its radius.
    painter.setClipPath(area);
    painter.drawImage(bounds.topLeft(), effect);
}
