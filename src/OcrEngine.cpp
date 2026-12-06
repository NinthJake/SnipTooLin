#include "OcrEngine.h"

#include <QDebug>

#include <algorithm>
#include <QDir>
#include <QProcess>
#include <QStandardPaths>
#include <QSize>
#include <QStringList>
#include <QTemporaryFile>
#include <QtMath>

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

// A full UI dump has most of its area empty; tesseract's auto layout then
// stops after the first block (the toolbar). Below this many words per
// megapixel the sparse retry is worth a second pass.
bool resultIsThin(const OcrResult &result, const QSize &sourceSize)
{
    constexpr double kThinDensity = 20.0;
    const double megapixels = double(sourceSize.width()) * sourceSize.height()
                              / 1000000.0;
    if (megapixels < 0.25)
        return false;
    return result.words.size() / megapixels < kThinDensity;
}

struct OcrRun
{
    OcrResult result;
    QVector<QString> lineKeys;
};

// The lines of a run as boxes, using tesseract's own line grouping.
QVector<QRectF> lineBoxes(const OcrRun &run)
{
    QVector<QRectF> boxes;
    QString lastKey;
    for (int i = 0; i < run.result.words.size(); ++i) {
        const QString &key = run.lineKeys.at(i);
        if (boxes.isEmpty() || key != lastKey)
            boxes.append(run.result.words.at(i).box);
        else
            boxes.last() = boxes.last().united(run.result.words.at(i).box);
        lastKey = key;
    }
    return boxes;
}

// Keeps the sparse pass' coverage but drops its words where the primary pass
// already read a line cleanly, then rebuilds the text in reading order. This
// keeps the toolbar sharp while the sparse pass adds the dialog labels.
OcrResult mergeSparse(const OcrRun &sparse, const OcrRun &primary)
{
    const QVector<QRectF> lines = lineBoxes(primary);
    QVector<OcrWord> words = primary.result.words;
    for (const OcrWord &word : sparse.result.words) {
        bool covered = false;
        for (const QRectF &line : lines) {
            if (line.adjusted(-6, -6, 6, 6).contains(word.box.center())) {
                covered = true;
                break;
            }
        }
        if (!covered)
            words.append(word);
    }

    std::stable_sort(words.begin(), words.end(),
                     [](const OcrWord &a, const OcrWord &b) {
                         return a.box.center().y() < b.box.center().y();
                     });

    QVector<QVector<OcrWord>> textLines;
    qreal lineStart = 0;
    qreal lineHeight = 0;
    for (const OcrWord &word : words) {
        const qreal y = word.box.center().y();
        if (textLines.isEmpty() || y - lineStart > qMax(8.0, lineHeight)) {
            textLines.append(QVector<OcrWord>());
            lineStart = y;
            lineHeight = word.box.height();
        } else {
            lineHeight = qMax(lineHeight, word.box.height());
        }
        textLines.last().append(word);
    }

    OcrResult merged;
    QStringList text;
    for (QVector<OcrWord> &line : textLines) {
        std::stable_sort(line.begin(), line.end(),
                         [](const OcrWord &a, const OcrWord &b) {
                             return a.box.left() < b.box.left();
                         });
        QStringList parts;
        for (const OcrWord &word : line) {
            parts.append(word.text);
            merged.words.append(word);
        }
        text.append(parts.join(QLatin1Char(' ')));
    }
    merged.text = text.join(QLatin1Char('\n'));
    return merged;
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
    if (!file.open()) {
        result.error = OcrResult::Error::EngineFailed;
        result.errorString = QStringLiteral("cannot write a temporary image in %1").arg(dir);
        return result;
    }

    // One tesseract run: write the image to the temp file, ask for TSV and
    // map the word boxes back to source pixels with the given scale.
    auto run = [&](const QImage &image, double imageScale, int psm,
                   const QStringList &extra) -> OcrRun {
        OcrResult runResult;
        file.resize(0);
        file.seek(0);
        if (!image.save(&file, "PNG") || !file.flush()) {
            runResult.error = OcrResult::Error::EngineFailed;
            runResult.errorString = QStringLiteral("cannot write a temporary image in %1").arg(dir);
            return {runResult, {}};
        }

        QStringList arguments{file.fileName(), QStringLiteral("stdout"),
                              QStringLiteral("-l"), QStringLiteral("eng"),
                              QStringLiteral("--psm"), QString::number(psm)};
        arguments << extra << QStringLiteral("tsv");

        QProcess process;
        process.start(executable, arguments);
        if (!process.waitForStarted(kTimeoutMs)) {
            runResult.error = OcrResult::Error::EngineFailed;
            runResult.errorString = QStringLiteral("cannot run tesseract: %1")
                                        .arg(process.errorString());
            return {runResult, {}};
        }
        if (!process.waitForFinished(kTimeoutMs)) {
            process.kill();
            process.waitForFinished();
            runResult.error = OcrResult::Error::EngineFailed;
            runResult.errorString = QStringLiteral("tesseract did not finish");
            return {runResult, {}};
        }
        if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
            const QString stderrText = QString::fromUtf8(process.readAllStandardError()).trimmed();
            runResult.error = OcrResult::Error::EngineFailed;
            runResult.errorString = stderrText.isEmpty()
                ? QStringLiteral("tesseract exited with code %1").arg(process.exitCode())
                : stderrText;
            return {runResult, {}};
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
                                 imageScale, source.topLeft());
            entry.confidence = fields.at(10).toDouble();
            runResult.words.append(entry);
            lineKeys.append(fields.at(1) + QLatin1Char('/') + fields.at(2) + QLatin1Char('/')
                            + fields.at(3) + QLatin1Char('/') + fields.at(4));
        }
        runResult.text = textFromWords(runResult.words, lineKeys);
        return {runResult, lineKeys};
    };

    const OcrRun primary = run(work, scale, 3, {});
    result = primary.result;

    if (result.ok() && resultIsThin(result, source.size())) {
        // Sparse text with Otsu thresholding; the extra half scale is what
        // makes the small dialog labels readable at all.
        constexpr double kSparseScale = 1.5;
        const QImage sparseImage = work.scaled(qRound(work.width() * kSparseScale),
                                               qRound(work.height() * kSparseScale),
                                               Qt::IgnoreAspectRatio,
                                               Qt::SmoothTransformation);
        const OcrRun sparse = run(sparseImage, scale * kSparseScale, 11,
                                  {QStringLiteral("-c"),
                                   QStringLiteral("thresholding_method=1")});
        if (sparse.result.ok() && sparse.result.words.size() > result.words.size())
            result = mergeSparse(sparse, primary);
    }
    return result;
}
