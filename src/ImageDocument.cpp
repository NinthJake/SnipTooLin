#include "ImageDocument.h"

#include <QJsonObject>
#include <QJsonValue>
#include <QtMath>

#include <cstring>

namespace {

QByteArray copyRegion(const QImage &image, const QRect &rect)
{
    if (rect.isEmpty())
        return {};
    const int lineBytes = rect.width() * 4;
    QByteArray bytes;
    bytes.resize(qsizetype(lineBytes) * rect.height());
    const uchar *base = image.constBits() + qsizetype(rect.y()) * image.bytesPerLine()
                        + qsizetype(rect.x()) * 4;
    for (int y = 0; y < rect.height(); ++y) {
        std::memcpy(bytes.data() + qsizetype(y) * lineBytes,
                    base + qsizetype(y) * image.bytesPerLine(), size_t(lineBytes));
    }
    return bytes;
}

void writeRegion(QImage &image, const QRect &rect, const QByteArray &bytes)
{
    if (rect.isEmpty() || bytes.isEmpty())
        return;
    const int lineBytes = rect.width() * 4;
    uchar *base = image.bits() + qsizetype(rect.y()) * image.bytesPerLine()
                  + qsizetype(rect.x()) * 4;
    for (int y = 0; y < rect.height(); ++y) {
        std::memcpy(base + qsizetype(y) * image.bytesPerLine(),
                    bytes.constData() + qsizetype(y) * lineBytes, size_t(lineBytes));
    }
}

// The rectangle annotations paint into: their points widened for caps, joins
// and arrow heads.
QRect paintedBounds(const QVector<Annotation> &annotations, const QSize &size)
{
    QRect painted;
    for (const Annotation &annotation : annotations) {
        if (annotation.points.isEmpty())
            continue;
        QRectF box(annotation.points.first(), QSizeF(1, 1));
        for (const QPointF &point : annotation.points)
            box |= QRectF(point, QSizeF(1, 1));
        const qreal pad = qMax<qreal>(8.0, annotation.width * 2.0) + 6.0;
        box = box.adjusted(-pad, -pad, pad, pad);
        painted = painted.isNull() ? box.toAlignedRect()
                                   : painted.united(box.toAlignedRect());
    }
    return painted.intersected(QRect(QPoint(0, 0), size));
}

} // namespace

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
    // One canonical format from the start: the compositor paints premultiplied
    // pixels, and an empty annotation list shares this image with the QML
    // provider instead of keeping a converted copy.
    m_image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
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

void ImageDocument::invalidate()
{
    m_finishedValid = false;
    ++m_revision;
    emit undoRedoChanged();
    emit imageChanged();
}

void ImageDocument::setHistoryBudget(qint64 bytes)
{
    m_maxHistoryBytes = qMax<qint64>(64LL * 1024 * 1024, bytes);
    trimHistory();
    emit undoRedoChanged();
}

qint64 ImageDocument::retainedHistoryBytes() const
{
    qint64 total = 0;
    const auto add = [&](const QVector<Step> &stack) {
        for (const Step &step : stack)
            total += step.beforePixels.size() + step.afterPixels.size();
    };
    add(m_undo);
    add(m_redo);
    return total;
}

void ImageDocument::trimHistory()
{
    while (m_undo.size() > kMaxHistorySteps)
        m_undo.removeFirst();
    while (m_undo.size() > 1 && retainedHistoryBytes() > m_maxHistoryBytes)
        m_undo.removeFirst();
    while (m_redo.size() > kMaxHistorySteps)
        m_redo.removeFirst();
    while (!m_redo.isEmpty() && retainedHistoryBytes() > m_maxHistoryBytes)
        m_redo.removeFirst();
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

    const Step step = m_undo.takeLast();
    if (!step.rect.isEmpty() && !step.beforePixels.isEmpty()) {
        m_image = m_image.copy(); // never write into pixels history may share
        writeRegion(m_image, step.rect, step.beforePixels);
    }
    m_annotations->setAnnotations(step.before);
    m_redo.append(step);
    trimHistory();
    invalidate();
}

void ImageDocument::redo()
{
    if (m_annotations->isDrawing()) {
        m_annotations->cancelStroke();
        return;
    }
    if (m_redo.isEmpty())
        return;

    const Step step = m_redo.takeLast();
    if (!step.rect.isEmpty() && !step.afterPixels.isEmpty()) {
        m_image = m_image.copy();
        writeRegion(m_image, step.rect, step.afterPixels);
    }
    m_annotations->setAnnotations(step.after);
    m_undo.append(step);
    trimHistory();
    invalidate();
}

void ImageDocument::commitAnnotation(const Annotation &annotation)
{
    if (annotation.points.isEmpty())
        return;

    const QVector<Annotation> before = m_annotations->annotations();
    Step step;
    step.before = before;

    if (annotation.tool != Annotation::Tool::Blur) {
        m_annotations->appendAnnotation(annotation);
        step.after = m_annotations->annotations();
        m_finishedValid = false;
    } else {
        // Deliberate: a redaction bakes everything already drawn into a new
        // base image before blurring it. If the pen strokes, highlights or
        // shapes underneath stayed as annotations above the blurred pixels,
        // the hidden text would still be in the exported image. The finished
        // annotations disappear into the composite, and the whole redaction is
        // one undo step.
        QImage composite = m_finishedValid
                               ? m_finished
                               : m_annotations->renderFinished(m_image);
        QImage newBase = composite;
        AnnotationModel::applyRedaction(newBase, annotation);

        // Undo has to bring back the old base *and* the annotations that were
        // baked in, so the stored patch covers both the brush and everything
        // those annotations painted.
        QRect rect = AnnotationModel::redactionBounds(annotation, newBase.size());
        rect = rect.united(paintedBounds(before, newBase.size()));
        rect = rect.intersected(newBase.rect());

        step.after = {};
        step.rect = rect;
        if (!rect.isEmpty()) {
            step.beforePixels = copyRegion(m_image, rect);
            step.afterPixels = copyRegion(newBase, rect);
        }

        m_image = newBase;
        m_finished = newBase;
        m_finishedValid = true;
        m_annotations->setAnnotations({});
    }

    m_undo.append(step);
    m_redo.clear();
    trimHistory();
    ++m_revision;
    emit undoRedoChanged();
    emit imageChanged();
}

void ImageDocument::setDefaults(const QColor &penColor, qreal penWidth,
                                const QColor &highlightColor, qreal highlightWidth,
                                qreal highlightOpacity, const QString &blurMode,
                                int blurStrength)
{
    m_penColor = penColor;
    m_penWidth = penWidth;
    m_highlightColor = highlightColor;
    m_highlightWidth = highlightWidth;
    m_highlightOpacity = highlightOpacity;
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

            const double defaultOpacity = m_highlightOpacity;
            const double opacity = op.value(QStringLiteral("opacity"))
                                       .toDouble(defaultOpacity);
            if (!qIsFinite(opacity) || opacity < 0.0 || opacity > 1.0) {
                *error = QStringLiteral("op %1: opacity must be 0-1")
                             .arg(index + 1);
                return false;
            }
            annotation.highlightOpacity = opacity;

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
