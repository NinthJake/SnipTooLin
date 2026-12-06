#pragma once

#include "AnnotationModel.h"

#include <QImage>
#include <QObject>
#include <QQuickImageProvider>
#include <QSize>
#include <QUrl>

// One image being edited: the base pixels plus the annotation stack above it.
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

    // Base image with the annotations composited on top; this is what QML,
    // the clipboard and Ctrl+S see. The finished layer is cached, and a stroke
    // in progress is drawn onto a copy so dragging stays cheap.
    QImage renderedImage();

    QUrl imageUrl() const;
    AnnotationModel *annotations() const { return m_annotations; }

    bool canUndo() const;
    bool canRedo() const;
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();

signals:
    void imageChanged();
    void undoRedoChanged();

private:
    QImage m_image;
    QImage m_finished;
    bool m_finishedValid = false;
    quint64 m_revision = 0;
    AnnotationModel *m_annotations;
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
