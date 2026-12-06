#pragma once

#include "AnnotationModel.h"

#include <QColor>
#include <QImage>
#include <QJsonArray>
#include <QObject>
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

    // Defaults for --script ops that omit colour, size, mode or strength.
    void setDefaults(const QColor &penColor, qreal penWidth,
                     const QColor &highlightColor, qreal highlightWidth,
                     const QString &blurMode, int blurStrength);
    bool applyScript(const QJsonArray &ops, QString *error);

signals:
    void imageChanged();
    void undoRedoChanged();

private:
    struct Snapshot
    {
        QImage base;
        QVector<Annotation> annotations;
    };

    void pushUndo();
    void restore(const Snapshot &snapshot);
    void commitAnnotation(const Annotation &annotation);
    void invalidate();

    QImage m_image;
    QImage m_finished;
    bool m_finishedValid = false;
    quint64 m_revision = 0;
    AnnotationModel *m_annotations;
    QVector<Snapshot> m_undo;
    QVector<Snapshot> m_redo;

    QColor m_penColor;
    QColor m_highlightColor;
    qreal m_penWidth = 0;
    qreal m_highlightWidth = 0;
    QString m_blurMode;
    int m_blurStrength = 0;

    static constexpr int kMaxHistory = 30;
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
