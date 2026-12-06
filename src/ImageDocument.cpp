#include "ImageDocument.h"

ImageDocument::ImageDocument(QObject *parent)
    : QObject(parent)
    , m_annotations(new AnnotationModel(this))
{
    connect(m_annotations, &AnnotationModel::changed, this, [this]() {
        m_finishedValid = false;
        ++m_revision;
        emit undoRedoChanged();
        emit imageChanged();
    });
    connect(m_annotations, &AnnotationModel::strokeChanged, this, [this]() {
        ++m_revision;
        emit imageChanged();
    });
}

void ImageDocument::setImage(const QImage &image)
{
    m_image = image;
    m_finishedValid = false;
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
    QImage live = m_finished.copy();
    AnnotationModel::drawStroke(live, m_annotations->activeStroke());
    return live;
}

bool ImageDocument::canUndo() const
{
    return m_annotations->canUndo();
}

bool ImageDocument::canRedo() const
{
    return m_annotations->canRedo();
}

void ImageDocument::undo()
{
    m_annotations->undo();
}

void ImageDocument::redo()
{
    m_annotations->redo();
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
