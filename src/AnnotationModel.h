#pragma once

#include "Annotation.h"

#include <QImage>
#include <QObject>
#include <QString>
#include <QVector>

// The annotations above the base image: pen and highlighter strokes plus the
// stroke being drawn right now. History and redaction baking live in
// ImageDocument, because a redaction changes the base image itself.
class AnnotationModel : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool drawing READ isDrawing NOTIFY strokeChanged)

public:
    explicit AnnotationModel(QObject *parent = nullptr);

    const QVector<Annotation> &annotations() const { return m_annotations; }
    void setAnnotations(const QVector<Annotation> &annotations);
    void appendAnnotation(const Annotation &annotation);

    bool isDrawing() const { return m_drawing; }
    const Annotation &activeStroke() const { return m_active; }

    // Live input from QML. Coordinates are image pixels.
    Q_INVOKABLE void beginStroke(const QString &tool, const QString &color,
                                 qreal width, qreal highlightOpacity,
                                 qreal x, qreal y);
    Q_INVOKABLE void beginBlurStroke(const QString &mode, qreal diameter,
                                     int strength, qreal x, qreal y);
    Q_INVOKABLE void appendStrokePoint(qreal x, qreal y);
    // Shapes: drag bounds in image pixels; width 0 means no outline, an empty
    // fill colour means transparent. endStroke()/cancelStroke() finish them.
    Q_INVOKABLE void beginShape(const QString &kind, const QString &stroke,
                                qreal strokeWidth, const QString &fill,
                                qreal x0, qreal y0, qreal x1, qreal y1);
    Q_INVOKABLE void updateShape(qreal x0, qreal y0, qreal x1, qreal y1);
    Q_INVOKABLE void endStroke();
    Q_INVOKABLE void cancelStroke();

    // Composed image of base + finished annotations.
    QImage renderFinished(const QImage &base) const;
    // Draws one pen/highlighter annotation onto a composed image.
    static void drawStroke(QImage &canvas, const Annotation &annotation);
    // Blurs/scrambles the stroke area of the composite in place. Used for the
    // live preview and, on commit, to bake the redaction into a new base.
    static void applyRedaction(QImage &canvas, const Annotation &annotation);
    // Pixels the redaction can touch (the brush outline, clipped to the image).
    static QRect redactionBounds(const Annotation &annotation, const QSize &size);

signals:
    void strokeChanged();
    // A stroke just finished; the document decides whether it becomes an
    // annotation or bakes into the image (blur).
    void strokeFinished(const Annotation &stroke);

private:
    QVector<Annotation> m_annotations;
    Annotation m_active;
    bool m_drawing = false;
};
