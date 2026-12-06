#pragma once

#include <QObject>
#include <QRectF>
#include <QStringList>
#include <QVariantList>

class ImageDocument;
struct OcrResult;

// Runs OcrEngine off the GUI thread and exposes one result to the QML panel.
// Each request gets a generation number, so a slow, superseded run cannot
// overwrite a newer one.
class OcrController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool panelVisible READ panelVisible NOTIFY panelVisibleChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString text READ text NOTIFY resultChanged)
    Q_PROPERTY(QStringList lines READ lines NOTIFY resultChanged)
    Q_PROPERTY(QString error READ error NOTIFY resultChanged)
    Q_PROPERTY(QVariantList boxes READ boxes NOTIFY resultChanged)
    Q_PROPERTY(int wordCount READ wordCount NOTIFY resultChanged)
    Q_PROPERTY(int lineCount READ lineCount NOTIFY resultChanged)
    Q_PROPERTY(bool showBoxes READ showBoxes WRITE setShowBoxes
                   NOTIFY showBoxesChanged)
    Q_PROPERTY(int copiedLine READ copiedLine NOTIFY copiedLineChanged)

public:
    explicit OcrController(ImageDocument *document, QObject *parent = nullptr);

    bool panelVisible() const { return m_panelVisible; }
    bool busy() const { return m_busy; }
    QString text() const { return m_text; }
    QStringList lines() const { return m_lines; }
    QString error() const { return m_error; }
    QVariantList boxes() const { return m_boxes; }
    int wordCount() const { return m_wordCount; }
    int lineCount() const { return m_lineCount; }
    bool showBoxes() const { return m_showBoxes; }
    void setShowBoxes(bool show);
    int copiedLine() const { return m_copiedLine; }

    // Region in image pixels. Returns immediately; the result arrives later.
    Q_INVOKABLE void recognizeRegion(int x, int y, int width, int height);
    Q_INVOKABLE void closePanel();
    Q_INVOKABLE bool copyAll();
    Q_INVOKABLE bool copyLine(int index);

signals:
    void panelVisibleChanged();
    void busyChanged();
    void resultChanged();
    void showBoxesChanged();
    void copiedLineChanged();
    // The most recent request has been applied (text, empty text or an error).
    void finished();

private:
    void applyResult(const OcrResult &result);

    ImageDocument *m_document;
    bool m_panelVisible = false;
    bool m_busy = false;
    bool m_showBoxes = false;
    int m_copiedLine = -1;
    QString m_text;
    QStringList m_lines;
    QString m_error;
    QVariantList m_boxes;
    int m_wordCount = 0;
    int m_lineCount = 0;
    quint64 m_generation = 0;
};
