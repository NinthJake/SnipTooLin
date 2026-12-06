#include "OcrController.h"

#include "ImageDocument.h"
#include "OcrEngine.h"

#include <QClipboard>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>

OcrController::OcrController(ImageDocument *document, QObject *parent)
    : QObject(parent)
    , m_document(document)
{
}

void OcrController::setShowBoxes(bool show)
{
    if (m_showBoxes == show)
        return;
    m_showBoxes = show;
    emit showBoxesChanged();
}

void OcrController::recognizeRegion(int x, int y, int width, int height)
{
    if (!m_document || m_document->image().isNull()) {
        emit finished();
        return;
    }
    QRect region = QRect(x, y, width, height).intersected(m_document->image().rect());
    if (region.width() < 2 || region.height() < 2) {
        // Nothing to read; still answer, so a --dump wait does not time out.
        emit finished();
        return;
    }

    const QImage image = m_document->image();
    const quint64 generation = ++m_generation;

    m_text.clear();
    m_lines.clear();
    m_error.clear();
    m_boxes.clear();
    m_wordCount = 0;
    m_lineCount = 0;
    m_copiedLine = -1;
    m_panelVisible = true;
    m_busy = true;
    emit panelVisibleChanged();
    emit busyChanged();
    emit copiedLineChanged();
    emit resultChanged();

    auto *watcher = new QFutureWatcher<OcrResult>(this);
    connect(watcher, &QFutureWatcher<OcrResult>::finished, this,
            [this, watcher, generation]() {
                const OcrResult result = watcher->result();
                watcher->deleteLater();
                if (generation != m_generation)
                    return;
                applyResult(result);
            });
    watcher->setFuture(QtConcurrent::run(
        [image, region]() { return OcrEngine().recognize(image, region); }));
}

void OcrController::applyResult(const OcrResult &result)
{
    m_busy = false;
    if (!result.ok()) {
        m_error = result.errorString;
        m_text.clear();
        m_lines.clear();
        m_boxes.clear();
        m_wordCount = 0;
        m_lineCount = 0;
    } else {
        m_error.clear();
        m_text = result.text;
        m_lines = m_text.isEmpty() ? QStringList() : m_text.split(QLatin1Char('\n'));
        m_boxes.clear();
        m_boxes.reserve(result.words.size());
        for (const OcrWord &word : result.words)
            m_boxes.append(QVariant::fromValue(word.box));
        m_wordCount = result.words.size();
        m_lineCount = m_lines.size();
    }
    emit busyChanged();
    emit resultChanged();
    emit finished();
}

void OcrController::closePanel()
{
    ++m_generation; // pending runs may finish, but their result is dropped
    m_panelVisible = false;
    m_busy = false;
    m_text.clear();
    m_lines.clear();
    m_error.clear();
    m_boxes.clear();
    m_wordCount = 0;
    m_lineCount = 0;
    emit panelVisibleChanged();
    emit busyChanged();
    emit resultChanged();
}

bool OcrController::copyAll()
{
    if (m_text.isEmpty())
        return false;
    QGuiApplication::clipboard()->setText(m_text);
    return true;
}

bool OcrController::copyLine(int index)
{
    if (index < 0 || index >= m_lines.size())
        return false;
    const QString line = m_lines.at(index);
    QGuiApplication::clipboard()->setText(line);
    m_copiedLine = index;
    emit copiedLineChanged();
    QTimer::singleShot(900, this, [this, index]() {
        if (m_copiedLine == index) {
            m_copiedLine = -1;
            emit copiedLineChanged();
        }
    });
    return true;
}
