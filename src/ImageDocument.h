#pragma once

#include <QImage>
#include <QObject>
#include <QQuickImageProvider>
#include <QSize>
#include <QUrl>
#include <QVector>

// One image being edited. For now it holds a single base image and an
// undo/redo stack that is not wired to any tool yet: the API is here so
// later tasks (pen, blur, text) can push states without changing the QML.
class ImageDocument : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QUrl imageUrl READ imageUrl NOTIFY imageChanged)
    Q_PROPERTY(QSize imageSize READ imageSize NOTIFY imageChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY undoRedoChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY undoRedoChanged)

public:
    explicit ImageDocument(QObject *parent = nullptr);

    void setImage(const QImage &image);
    QImage image() const { return m_image; }
    QSize imageSize() const { return m_image.size(); }

    // Stable while the image contents stay the same; changes whenever the
    // image is replaced so QML reloads the provider image.
    QUrl imageUrl() const;

    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }

    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();

    // Snapshot the current image before a destructive edit.
    void pushUndoState();

signals:
    void imageChanged();
    void undoRedoChanged();

private:
    QImage m_image;
    quint64 m_revision = 0;
    QVector<QImage> m_undo;
    QVector<QImage> m_redo;
    static constexpr int kMaxUndoDepth = 20;
};

// Serves ImageDocument::image() to QML as image://doc/base?<revision>.
class ImageDocumentProvider : public QQuickImageProvider
{
public:
    explicit ImageDocumentProvider(ImageDocument *document);

    QImage requestImage(const QString &id, QSize *size,
                        const QSize &requestedSize) override;

private:
    ImageDocument *m_document;
};
