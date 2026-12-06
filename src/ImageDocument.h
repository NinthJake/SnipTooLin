#pragma once

#include "AnnotationModel.h"

#include <QByteArray>
#include <QColor>
#include <QImage>
#include <QJsonArray>
#include <QObject>
#include <QRect>
#include <QQuickImageProvider>
#include <QSize>
#include <QUrl>
#include <QVector>

// One image being edited: the base pixels plus the annotation stack above it.
// It also owns undo/redo, because a redaction brush stroke changes the base
// image itself (see commitAnnotation).
class ImageDocument : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QUrl imageUrl READ imageUrl NOTIFY imageChanged)
    Q_PROPERTY(QSize imageSize READ imageSize NOTIFY imageChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY undoRedoChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY undoRedoChanged)
    Q_PROPERTY(AnnotationModel *annotations READ annotations CONSTANT)

public:
    explicit ImageDocument(QObject *parent = nullptr);

    void setImage(const QImage &image);
    QImage image() const { return m_image; }
    QSize imageSize() const { return m_image.size(); }

    // Base image with finished annotations composited on top, or the live
    // stroke (including a real redaction preview) while drawing.
    QImage renderedImage();

    QUrl imageUrl() const;
    AnnotationModel *annotations() const { return m_annotations; }

    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();

    // Undo history budget in bytes, from settings (history/maxBytes). A step
    // that changes the base image stores only the pixels it touched, so the
    // budget is real memory, not a count of 33 MB snapshots.
    void setHistoryBudget(qint64 bytes);

    // Defaults for --script ops that omit colour, size, mode or strength.
    void setDefaults(const QColor &penColor, qreal penWidth,
                     const QColor &highlightColor, qreal highlightWidth,
                     qreal highlightOpacity, const QString &blurMode,
                     int blurStrength);
    bool applyScript(const QJsonArray &ops, QString *error);

signals:
    void imageChanged();
    void undoRedoChanged();

private:
    // One undo step. Annotation-only steps leave rect empty; a redaction step
    // stores the base pixels before and after the change for that rectangle
    // (the brush plus anything that was baked in).
    struct Step
    {
        QVector<Annotation> before;
        QVector<Annotation> after;
        QRect rect;
        QByteArray beforePixels;
        QByteArray afterPixels;
    };

    void commitAnnotation(const Annotation &annotation);
    void trimHistory();
    qint64 retainedHistoryBytes() const;
    void invalidate();

    QImage m_image;
    QImage m_finished;
    bool m_finishedValid = false;
    quint64 m_revision = 0;
    AnnotationModel *m_annotations;
    QVector<Step> m_undo;
    QVector<Step> m_redo;

    QColor m_penColor;
    QColor m_highlightColor;
    qreal m_penWidth = 0;
    qreal m_highlightWidth = 0;
    qreal m_highlightOpacity = 0.75;
    QString m_blurMode;
    int m_blurStrength = 0;

    static constexpr int kMaxHistorySteps = 30;
    qint64 m_maxHistoryBytes = 512LL * 1024 * 1024;
};

// Serves ImageDocument::renderedImage() to QML as image://doc/base?<revision>.
class ImageDocumentProvider : public QQuickImageProvider
{
public:
    explicit ImageDocumentProvider(ImageDocument *document);

    QImage requestImage(const QString &id, QSize *size,
                        const QSize &requestedSize) override;

private:
    ImageDocument *m_document;
};
