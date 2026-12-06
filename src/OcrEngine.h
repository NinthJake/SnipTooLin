#pragma once

#include <QImage>
#include <QRect>
#include <QRectF>
#include <QString>
#include <QVector>

// One recognised word. The box is in the coordinates of the image that was
// passed to OcrEngine::recognize(), confidence is tesseract's 0..100 score.
struct OcrWord
{
    QString text;
    QRectF box;
    double confidence = 0.0;
};

struct OcrResult
{
    enum class Error {
        None,
        EngineMissing, // tesseract is not installed
        EngineFailed,  // tesseract ran but failed
    };

    QString text;            // recognised lines, words separated by one space
    QVector<OcrWord> words;  // in reading order
    Error error = Error::None;
    QString errorString;

    bool ok() const { return error == Error::None; }
};

// Runs tesseract on a QImage. Everything happens synchronously, so callers
// should run it off the GUI thread when the image is large.
class OcrEngine
{
public:
    struct Settings
    {
        // Measured on testdata/ocr/: greying changed no word and 0.1 of
        // confidence; 2x upscale takes the 10 px fixture from 58.3 to 89.3.
        bool grayscale = true;
        // Doubles regions narrower than 800 px before recognition.
        bool upscaleSmall = true;
    };

    OcrEngine();
    explicit OcrEngine(const Settings &settings);

    // Recognises the whole image, or `region` inside it. Boxes come back in
    // image coordinates. An empty or invalid region means the whole image.
    OcrResult recognize(const QImage &image, const QRect &region = QRect()) const;

    Settings settings() const { return m_settings; }
    void setSettings(const Settings &settings) { m_settings = settings; }

    static bool tesseractAvailable();

private:
    Settings m_settings;
};
