// Generates the committed OCR fixtures under testdata/ocr/: four PNGs plus the
// exact text each one contains (sample.expected.txt). The PNGs are committed,
// so building this is only needed to regenerate them.
//
// Build:
//   cmake -B build -DSNIP_BUILD_FIXTURES=ON && cmake --build build -j
// Run (from the repository root):
//   QT_QPA_PLATFORM=offscreen ./build/make_ocr_fixtures testdata/ocr
#include <QDir>
#include <QFont>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QStringList>
#include <QTextStream>

namespace {

QFont font(int pixelSize)
{
    QFont f(QStringLiteral("Noto Sans"));
    f.setPixelSize(pixelSize);
    return f;
}

void save(const QImage &image, const QString &path)
{
    if (!image.save(path, "PNG"))
        qFatal("cannot write %s", qUtf8Printable(path));
}

void saveExpected(const QString &path, const QStringList &lines)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        qFatal("cannot write %s", qUtf8Printable(path));
    QTextStream out(&file);
    for (const QString &line : lines)
        out << line << '\n';
}

void drawLines(QPainter *p, int x, int y, int lineHeight, const QStringList &lines)
{
    for (int i = 0; i < lines.size(); ++i)
        p->drawText(QRect(x, y + i * lineHeight, 2000, lineHeight),
                    Qt::AlignLeft | Qt::AlignVCenter, lines.at(i));
}

// 1. Normal UI text on a light background.
void normalUiText(const QString &dir)
{
    const QStringList lines = {
        QStringLiteral("Capture the screen, mark it up, copy the result."),
        QStringLiteral("Every snip is saved to the pictures folder."),
    };
    QImage image(900, 200, QImage::Format_RGB32);
    image.fill(QColor(0xfa, 0xfa, 0xf7));
    QPainter p(&image);
    p.setPen(QColor(0x1f, 0x23, 0x28));
    p.setFont(font(28));
    drawLines(&p, 40, 30, 70, lines);
    p.end();
    save(image, dir + "/ui-light.png");
    saveExpected(dir + "/ui-light.expected.txt", lines);
}

// 2. White text on a dark background.
void darkText(const QString &dir)
{
    const QStringList lines = {
        QStringLiteral("Night mode keeps the text easy to read."),
        QStringLiteral("The bright letters stand out clearly."),
    };
    QImage image(860, 200, QImage::Format_RGB32);
    image.fill(QColor(0x1d, 0x1f, 0x23));
    QPainter p(&image);
    p.setPen(QColor(0xf0, 0xf2, 0xf5));
    p.setFont(font(30));
    drawLines(&p, 40, 40, 70, lines);
    p.end();
    save(image, dir + "/dark-mode.png");
    saveExpected(dir + "/dark-mode.expected.txt", lines);
}

// 3. Small 10 px text.
void smallText(const QString &dir)
{
    const QStringList lines = {
        QStringLiteral("Small print is still readable after a screenshot."),
        QStringLiteral("The zoom keeps the letters sharp and clear."),
    };
    QImage image(700, 90, QImage::Format_RGB32);
    image.fill(QColor(0xff, 0xff, 0xff));
    QPainter p(&image);
    p.setPen(QColor(0x10, 0x10, 0x10));
    p.setFont(font(10));
    drawLines(&p, 20, 20, 30, lines);
    p.end();
    save(image, dir + "/small-text.png");
    saveExpected(dir + "/small-text.expected.txt", lines);
}

// 4. Screenshot-like block of several short lines.
void screenshotBlock(const QString &dir)
{
    const QStringList lines = {
        QStringLiteral("Build finished in 12 seconds."),
        QStringLiteral("Warning: one file was skipped."),
        QStringLiteral("Open the output folder to inspect it."),
        QStringLiteral("Press Enter to run the task again."),
    };
    QImage image(760, 320, QImage::Format_RGB32);
    image.fill(QColor(0xf6, 0xf7, 0xf9));
    QPainter p(&image);
    p.setPen(QColor(0x24, 0x29, 0x2e));
    p.setFont(font(20));
    drawLines(&p, 30, 30, 70, lines);
    p.end();
    save(image, dir + "/screenshot-block.png");
    saveExpected(dir + "/screenshot-block.expected.txt", lines);
}

// 5. Full 1200x800 frame, used for the timing check in the acceptance.
void wideCapture(const QString &dir)
{
    const QStringList lines = {
        QStringLiteral("The wide capture holds a whole desktop."),
        QStringLiteral("Line two stays readable at normal size."),
        QStringLiteral("Line three checks the middle of the frame."),
        QStringLiteral("Line four keeps going down the page."),
        QStringLiteral("Line five is near the lower half."),
        QStringLiteral("Line six is almost at the bottom."),
        QStringLiteral("Line seven finishes the block."),
    };
    QImage image(1200, 800, QImage::Format_RGB32);
    image.fill(QColor(0xf7, 0xf8, 0xfa));
    QPainter p(&image);
    p.setPen(QColor(0x20, 0x24, 0x29));
    p.setFont(font(26));
    drawLines(&p, 60, 80, 90, lines);
    p.end();
    save(image, dir + "/wide-1200.png");
    saveExpected(dir + "/wide-1200.expected.txt", lines);
}

// 6. Fixes the region used by the --ocr-panel round trip in the README:
//    60,30 640x100 holds only the first line.
void sampleOne(const QString &dir)
{
    const QStringList lines = {
        QStringLiteral("Read the text inside the box."),
        QStringLiteral("Copy all puts every line on the clipboard."),
        QStringLiteral("Click a line to copy just that line."),
    };
    QImage image(1000, 400, QImage::Format_RGB32);
    image.fill(QColor(0xfa, 0xfa, 0xf7));
    QPainter p(&image);
    p.setPen(QColor(0x1f, 0x23, 0x28));
    p.setFont(font(28));
    drawLines(&p, 80, 50, 80, lines);
    p.end();
    save(image, dir + "/sample1.png");
    saveExpected(dir + "/sample1.expected.txt", lines);
}

} // namespace

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    const QString dir = argc > 1 ? QString::fromLocal8Bit(argv[1])
                                 : QStringLiteral("testdata/ocr");
    if (!QDir().mkpath(dir)) {
        qFatal("cannot create %s", qUtf8Printable(dir));
    }
    normalUiText(dir);
    darkText(dir);
    smallText(dir);
    screenshotBlock(dir);
    wideCapture(dir);
    sampleOne(dir);
    return 0;
}
