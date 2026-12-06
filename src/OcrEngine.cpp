#include "OcrEngine.h"

#include <QDebug>
#include <QDir>
#include <QProcess>
#include <QStandardPaths>
#include <QStringList>
#include <QTemporaryFile>

namespace {

constexpr auto kTesseract = "tesseract";
constexpr int kUpscaleBelowWidth = 800;
constexpr int kTimeoutMs = 30000;

QString runtimeDir()
{
    QString dir = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (dir.isEmpty())
        dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    return dir + QStringLiteral("/snip");
}

// Rounds a processed-image rectangle back into source image coordinates.
QRectF toSource(const QRectF &rect, double scale, const QPoint &offset)
{
    return QRectF(rect.x() / scale + offset.x(), rect.y() / scale + offset.y(),
                  rect.width() / scale, rect.height() / scale);
}

// Builds plain text from the word rows of the TSV output. Words that share a
// (page, block, paragraph, line) key belong to one line.
QString textFromWords(const QVector<OcrWord> &words,
                      const QVector<QString> &lineKeys)
{
    QString text;
    QString lastKey;
    bool first = true;
    for (int i = 0; i < words.size(); ++i) {
        const QString &key = lineKeys.at(i);
        if (!first && key != lastKey)
            text += QLatin1Char('\n');
        else if (!first)
            text += QLatin1Char(' ');
        text += words.at(i).text;
        lastKey = key;
        first = false;
    }
    return text;
}

} // namespace

OcrEngine::OcrEngine()
    : OcrEngine(Settings())
{
}

OcrEngine::OcrEngine(const Settings &settings)
    : m_settings(settings)
{
}

bool OcrEngine::tesseractAvailable()
{
    return !QStandardPaths::findExecutable(QString::fromLatin1(kTesseract)).isEmpty();
}

OcrResult OcrEngine::recognize(const QImage &image, const QRect &region) const
{
    OcrResult result;
    if (image.isNull()) {
        result.error = OcrResult::Error::EngineFailed;
        result.errorString = QStringLiteral("no image to recognise");
        return result;
    }

    const QString executable = QStandardPaths::findExecutable(QString::fromLatin1(kTesseract));
    if (executable.isEmpty()) {
        result.error = OcrResult::Error::EngineMissing;
        result.errorString =
            QStringLiteral("tesseract not installed: sudo pacman -S tesseract tesseract-data-eng");
        return result;
    }

    QRect source = region.isValid() ? region.intersected(image.rect()) : image.rect();
    if (source.isEmpty())
        source = image.rect();

    QImage work = image.copy(source);
    if (m_settings.grayscale)
        work = work.convertToFormat(QImage::Format_Grayscale8);

    double scale = 1.0;
    if (m_settings.upscaleSmall && work.width() < kUpscaleBelowWidth) {
        scale = 2.0;
        work = work.scaled(work.width() * 2, work.height() * 2,
                           Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }

    const QString dir = runtimeDir();
    if (!QDir().mkpath(dir)) {
        result.error = OcrResult::Error::EngineFailed;
        result.errorString = QStringLiteral("cannot create %1").arg(dir);
        return result;
    }

    QTemporaryFile file(dir + QStringLiteral("/ocr-XXXXXX.png"));
    file.setAutoRemove(true);
    if (!file.open() || !work.save(&file, "PNG")) {
        result.error = OcrResult::Error::EngineFailed;
        result.errorString = QStringLiteral("cannot write a temporary image in %1").arg(dir);
        return result;
    }
    file.close();

    QProcess process;
    process.start(executable,
                  {file.fileName(), QStringLiteral("stdout"), QStringLiteral("-l"),
                   QStringLiteral("eng"), QStringLiteral("--psm"), QStringLiteral("3"),
                   QStringLiteral("tsv")});
    if (!process.waitForStarted(kTimeoutMs)) {
        result.error = OcrResult::Error::EngineFailed;
        result.errorString = QStringLiteral("cannot run tesseract: %1").arg(process.errorString());
        return result;
    }
    if (!process.waitForFinished(kTimeoutMs)) {
        process.kill();
        process.waitForFinished();
        result.error = OcrResult::Error::EngineFailed;
        result.errorString = QStringLiteral("tesseract did not finish");
        return result;
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        const QString stderrText = QString::fromUtf8(process.readAllStandardError()).trimmed();
        result.error = OcrResult::Error::EngineFailed;
        result.errorString = stderrText.isEmpty()
            ? QStringLiteral("tesseract exited with code %1").arg(process.exitCode())
            : stderrText;
        return result;
    }

    const QString output = QString::fromUtf8(process.readAllStandardOutput());
    const QStringList lines = output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    QVector<QString> lineKeys;
    lineKeys.reserve(lines.size());
    for (const QString &line : lines) {
        const QStringList fields = line.split(QLatin1Char('\t'), Qt::KeepEmptyParts);
        if (fields.size() < 12 || fields.at(0).trimmed() != QLatin1String("5"))
            continue;
        QString word = fields.at(11);
        if (word.endsWith(QLatin1Char('\r')))
            word.chop(1);
        if (word.trimmed().isEmpty())
            continue;

        OcrWord entry;
        entry.text = word;
        entry.box = toSource(QRectF(fields.at(6).toDouble(), fields.at(7).toDouble(),
                                    fields.at(8).toDouble(), fields.at(9).toDouble()),
                             scale, source.topLeft());
        entry.confidence = fields.at(10).toDouble();
        result.words.append(entry);
        lineKeys.append(fields.at(1) + QLatin1Char('/') + fields.at(2) + QLatin1Char('/')
                        + fields.at(3) + QLatin1Char('/') + fields.at(4));
    }
    result.text = textFromWords(result.words, lineKeys);
    return result;
}
