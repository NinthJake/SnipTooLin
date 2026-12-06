#include "ImageDocument.h"

#include <QJsonObject>
#include <QJsonValue>
#include <QtMath>

ImageDocument::ImageDocument(QObject *parent)
    : QObject(parent)
    , m_annotations(new AnnotationModel(this))
{
    connect(m_annotations, &AnnotationModel::strokeFinished, this,
            &ImageDocument::commitAnnotation);
    connect(m_annotations, &AnnotationModel::strokeChanged, this, [this]() {
        ++m_revision;
        emit imageChanged();
    });
}

void ImageDocument::setImage(const QImage &image)
{
    m_image = image;
    m_finishedValid = false;
    m_undo.clear();
    m_redo.clear();
    ++m_revision;
    emit undoRedoChanged();
    emit imageChanged();
}

QUrl ImageDocument::imageUrl() const
{
    return QUrl(QStringLiteral("image://doc/base?%1").arg(m_revision));
}

QImage ImageDocument::renderedImage()
{
    if (!m_finishedValid) {
        m_finished = m_annotations->renderFinished(m_image);
        m_finishedValid = true;
    }
    if (!m_annotations->isDrawing())
        return m_finished;

    const Annotation &active = m_annotations->activeStroke();
    if (active.tool == Annotation::Tool::Blur) {
        // Preview the actual redaction: same effect, same mask, applied to the
        // same composite that commitAnnotation will bake.
        QImage preview = m_finished;
        AnnotationModel::applyRedaction(preview, active);
        return preview;
    }

    QImage live = m_finished.copy();
    AnnotationModel::drawStroke(live, active);
    return live;
}

void ImageDocument::pushUndo()
{
    m_undo.append(Snapshot{m_image, m_annotations->annotations()});
    if (m_undo.size() > kMaxHistory)
        m_undo.removeFirst();
    m_redo.clear();
}

void ImageDocument::restore(const Snapshot &snapshot)
{
    m_image = snapshot.base;
    m_annotations->setAnnotations(snapshot.annotations);
    invalidate();
}

void ImageDocument::invalidate()
{
    m_finishedValid = false;
    ++m_revision;
    emit undoRedoChanged();
    emit imageChanged();
}

void ImageDocument::undo()
{
    // A stroke in progress is its own action: cancel it and leave the history
    // alone, so Ctrl+Z while dragging never eats the previous edit.
    if (m_annotations->isDrawing()) {
        m_annotations->cancelStroke();
        return;
    }
    if (m_undo.isEmpty())
        return;
    m_redo.append(Snapshot{m_image, m_annotations->annotations()});
    const Snapshot state = m_undo.takeLast();
    restore(state);
}

void ImageDocument::redo()
{
    if (m_annotations->isDrawing()) {
        m_annotations->cancelStroke();
        return;
    }
    if (m_redo.isEmpty())
        return;
    m_undo.append(Snapshot{m_image, m_annotations->annotations()});
    const Snapshot state = m_redo.takeLast();
    restore(state);
}

void ImageDocument::commitAnnotation(const Annotation &annotation)
{
    if (annotation.points.isEmpty())
        return;
    pushUndo();

    if (annotation.tool == Annotation::Tool::Blur) {
        // Deliberate: a redaction bakes everything already drawn into a new
        // base image before blurring it. If the pen strokes, highlights or
        // shapes underneath stayed as annotations above the blurred pixels,
        // the hidden text would still be in the exported image. The finished
        // annotations disappear into the composite, and the whole redaction is
        // one undo step.
        QImage composite = m_finishedValid
                               ? m_finished
                               : m_annotations->renderFinished(m_image);
        AnnotationModel::applyRedaction(composite, annotation);
        m_image = composite;
        m_finished = composite;
        m_finishedValid = true;
        m_annotations->setAnnotations({});
    } else {
        m_annotations->appendAnnotation(annotation);
        m_finishedValid = false;
    }

    ++m_revision;
    emit undoRedoChanged();
    emit imageChanged();
}

void ImageDocument::setDefaults(const QColor &penColor, qreal penWidth,
                                const QColor &highlightColor, qreal highlightWidth,
                                const QString &blurMode, int blurStrength)
{
    m_penColor = penColor;
    m_penWidth = penWidth;
    m_highlightColor = highlightColor;
    m_highlightWidth = highlightWidth;
    m_blurMode = blurMode;
    m_blurStrength = blurStrength;
}

bool ImageDocument::applyScript(const QJsonArray &ops, QString *error)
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
            if (!x0.isDouble() || !y0.isDouble() || !x1.isDouble()
                || !y1.isDouble()) {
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
            commitAnnotation(shape);
            continue;
        }

        Annotation annotation;
        if (!Annotation::toolFromName(toolName, &annotation.tool)) {
            *error = QStringLiteral("op %1: unknown tool \"%2\"")
                         .arg(index + 1)
                         .arg(toolName);
            return false;
        }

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

        if (annotation.tool == Annotation::Tool::Blur) {
            const QString modeText = op.value(QStringLiteral("mode")).toString();
            const QString mode = modeText.isEmpty() ? m_blurMode : modeText;
            if (!Annotation::blurModeFromName(mode, &annotation.blurMode)) {
                *error = QStringLiteral("op %1: mode must be \"blur\" or \"scramble\"")
                             .arg(index + 1);
                return false;
            }

            const double radius = op.value(QStringLiteral("radius")).toDouble(24.0);
            if (!qIsFinite(radius) || radius < 4.0) {
                *error = QStringLiteral("op %1: radius must be at least 4")
                             .arg(index + 1);
                return false;
            }
            annotation.width = qBound<qreal>(8.0, radius * 2.0, 200.0);

            const int defaultStrength = m_blurStrength > 0 ? m_blurStrength : 12;
            const int strength = op.value(QStringLiteral("strength"))
                                     .toInt(defaultStrength);
            if (strength < 1) {
                *error = QStringLiteral("op %1: strength must be positive")
                             .arg(index + 1);
                return false;
            }
            annotation.strength = qBound(1, strength, 64);
        } else {
            const bool highlight =
                annotation.tool == Annotation::Tool::Highlight;
            QColor color = QColor(op.value(QStringLiteral("color")).toString());
            if (!color.isValid())
                color = highlight ? m_highlightColor : m_penColor;
            if (!color.isValid()) {
                *error = QStringLiteral("op %1: needs a colour").arg(index + 1);
                return false;
            }
            annotation.color = color;

            const qreal defaultWidth =
                highlight ? m_highlightWidth : m_penWidth;
            const qreal width =
                op.value(QStringLiteral("width")).toDouble(defaultWidth);
            if (!qIsFinite(width) || width <= 0.0) {
                *error = QStringLiteral("op %1: width must be a positive number")
                             .arg(index + 1);
                return false;
            }
            annotation.width = width;
        }

        commitAnnotation(annotation);
    }
    return true;
}

ImageDocumentProvider::ImageDocumentProvider(ImageDocument *document)
    : QQuickImageProvider(QQuickImageProvider::Image)
    , m_document(document)
{
}

QImage ImageDocumentProvider::requestImage(const QString &id, QSize *size,
                                           const QSize &requestedSize)
{
    Q_UNUSED(id)
    QImage image = m_document->renderedImage();
    if (image.isNull())
        image = QImage(1, 1, QImage::Format_ARGB32_Premultiplied);
    if (size)
        *size = image.size();
    if (requestedSize.isValid() && requestedSize != image.size())
        image = image.scaled(requestedSize, Qt::IgnoreAspectRatio,
                             Qt::SmoothTransformation);
    return image;
}
