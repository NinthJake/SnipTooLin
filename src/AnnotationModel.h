#pragma once

#include "Annotation.h"

#include <QImage>
#include <QJsonArray>
#include <QObject>
#include <QString>
#include <QVector>

// The annotation stack above the base image: finished strokes, the stroke
// being drawn right now, and the undo/redo history (one step per stroke).
class AnnotationModel : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
    Q_PROPERTY(bool drawing READ isDrawing NOTIFY strokeChanged)

public:
    explicit AnnotationModel(QObject *parent = nullptr);

    const QVector<Annotation> &annotations() const { return m_annotations; }
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }

    bool isDrawing() const { return m_drawing; }
    const Annotation &activeStroke() const { return m_active; }

    // Live input from QML. Coordinates are image pixels.
    Q_INVOKABLE void beginStroke(const QString &tool, const QString &color,
                                 qreal width, qreal x, qreal y);
    Q_INVOKABLE void appendStrokePoint(qreal x, qreal y);
    // Shapes: drag bounds in image pixels; width 0 means no outline, an empty
    // fill colour means transparent. endStroke()/cancelStroke() finish them.
    Q_INVOKABLE void beginShape(const QString &kind, const QString &stroke,
                                qreal strokeWidth, const QString &fill,
                                qreal x0, qreal y0, qreal x1, qreal y1);
    Q_INVOKABLE void updateShape(qreal x0, qreal y0, qreal x1, qreal y1);
    Q_INVOKABLE void endStroke();
    Q_INVOKABLE void cancelStroke();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();

    // One finished annotation == one undo step (used by --script too).
    void addAnnotation(const Annotation &annotation);

    // Defaults for --script ops that omit colour or width. The application
    // passes the values from its settings store; the model hardcodes none.
    void setDefaults(const QColor &penColor, qreal penWidth,
                     const QColor &highlightColor, qreal highlightWidth);

    // Composes the image for display/export, and the pieces of that used by
    // the live-stroke cache in ImageDocument.
    QImage render(const QImage &base) const;
    QImage renderFinished(const QImage &base) const;
    static void drawStroke(QImage &canvas, const Annotation &annotation);

    // Runs a --script op list; stops at the first invalid op with a message.
    bool applyScript(const QJsonArray &ops, QString *error);

signals:
    void changed();       // finished annotations or undo state changed
    void strokeChanged(); // live stroke began, grew, ended or was cancelled

private:
    void commit(const Annotation &annotation);

    QVector<Annotation> m_annotations;
    QVector<QVector<Annotation>> m_undo;
    QVector<QVector<Annotation>> m_redo;
    Annotation m_active;
    bool m_drawing = false;
    QColor m_defaultPenColor;
    QColor m_defaultHighlightColor;
    qreal m_defaultPenWidth = 0;
    qreal m_defaultHighlightWidth = 0;

    static constexpr int kMaxUndoDepth = 50;
};
