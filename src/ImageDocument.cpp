#include "ImageDocument.h"

ImageDocument::ImageDocument(QObject *parent)
    : QObject(parent)
{
}

void ImageDocument::setImage(const QImage &image)
{
    m_image = image;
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

void ImageDocument::pushUndoState()
{
    if (m_image.isNull())
        return;
    m_undo.append(m_image);
    if (m_undo.size() > kMaxUndoDepth)
        m_undo.removeFirst();
    m_redo.clear();
    emit undoRedoChanged();
}

void ImageDocument::undo()
{
    if (m_undo.isEmpty())
        return;
    m_redo.append(m_image);
    m_image = m_undo.takeLast();
    ++m_revision;
    emit undoRedoChanged();
    emit imageChanged();
}

void ImageDocument::redo()
{
    if (m_redo.isEmpty())
        return;
    m_undo.append(m_image);
    m_image = m_redo.takeLast();
    ++m_revision;
    emit undoRedoChanged();
    emit imageChanged();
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
    QImage image = m_document->image();
    if (image.isNull())
        image = QImage(1, 1, QImage::Format_ARGB32_Premultiplied);
    if (size)
        *size = image.size();
    if (requestedSize.isValid() && requestedSize != image.size())
        image = image.scaled(requestedSize, Qt::IgnoreAspectRatio,
                             Qt::SmoothTransformation);
    return image;
}
