// In-process Qt Quick input test: clicks the Text tool and drags a region,
// then checks that the OCR panel opens with the expected text. Uses
// QTest::mouse* directly on the window, so it needs no compositor and no
// ydotool — platform input delivery never enters the picture.
//
// Build: cmake -B build -DSNIP_BUILD_UI_TESTS=ON && cmake --build build
// Run:   ./build/snip_ui_test
#include "ImageDocument.h"
#include "OcrController.h"
#include "Settings.h"
#include "WindowGeometry.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTest>

#include <cstdio>

namespace {

int failures = 0;

void check(bool ok, const QString &what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", qPrintable(what));
    if (!ok)
        ++failures;
}

// Finds the first item (depth first) whose property has the given value.
QQuickItem *findByProperty(QQuickItem *root, const char *name, const QVariant &value)
{
    if (root->property(name) == value)
        return root;
    for (QQuickItem *child : root->childItems()) {
        if (QQuickItem *hit = findByProperty(child, name, value))
            return hit;
    }
    return nullptr;
}

// Makes a "Snip" QML module directory whose files are symlinks to the source
// qml/ folder, so the test always runs the QML of the checkout it was built in.
bool buildModuleDir(const QString &importPath, const QString &sourceDir, QString *error)
{
    const QString moduleDir = importPath + QStringLiteral("/Snip");
    if (!QDir().mkpath(moduleDir)) {
        *error = QStringLiteral("cannot create %1").arg(moduleDir);
        return false;
    }
    const QStringList types = {QStringLiteral("Main"), QStringLiteral("Canvas"),
                               QStringLiteral("ToolBar"), QStringLiteral("ToolStrip"),
                               QStringLiteral("ToolOptions"),
                               QStringLiteral("SettingsDialog"),
                               QStringLiteral("OcrPanel")};
    QString qmldir = QStringLiteral("module Snip\n");
    for (const QString &type : types) {
        const QString source = sourceDir + QStringLiteral("/qml/") + type
                               + QStringLiteral(".qml");
        const QString link = moduleDir + QLatin1Char('/') + type + QStringLiteral(".qml");
        QFile::remove(link);
        if (!QFile::link(source, link) && !QFile::copy(source, link)) {
            *error = QStringLiteral("cannot link %1").arg(source);
            return false;
        }
        qmldir += type + QStringLiteral(" 1.0 ") + type + QStringLiteral(".qml\n");
    }
    qmldir += QStringLiteral("depends QtQuick\n");
    QFile file(moduleDir + QStringLiteral("/qmldir"));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        *error = QStringLiteral("cannot write %1").arg(file.fileName());
        return false;
    }
    file.write(qmldir.toUtf8());
    return true;
}

// The canvas is the item that maps image pixels to its own pixels.
QQuickItem *findCanvas(QQuickItem *root)
{
    const QVariant scale = root->property("pixelScale");
    if (scale.isValid() && scale.toDouble() > 0)
        return root;
    for (QQuickItem *child : root->childItems()) {
        if (QQuickItem *hit = findCanvas(child))
            return hit;
    }
    return nullptr;
}

QPoint windowPoint(QQuickItem *item, qreal x, qreal y)
{
    return item->mapToScene(QPointF(x, y)).toPoint();
}

} // namespace

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);

    QTemporaryDir temp;
    if (!temp.isValid()) {
        std::fprintf(stderr, "cannot create a temporary directory\n");
        return 2;
    }
    // Settings writes to XDG_CONFIG_HOME; keep the user's config untouched.
    qputenv("XDG_CONFIG_HOME", (temp.path() + QStringLiteral("/config")).toUtf8());

    const QString sourceDir = QStringLiteral(SNIP_SOURCE_DIR);
    const QString importPath = temp.path() + QStringLiteral("/imports");
    QString error;
    if (!buildModuleDir(importPath, sourceDir, &error)) {
        std::fprintf(stderr, "%s\n", qPrintable(error));
        return 2;
    }

    ImageDocument document;
    document.setImage(QImage(sourceDir + QStringLiteral("/testdata/ocr/sample1.png")));
    if (document.image().isNull()) {
        std::fprintf(stderr, "cannot load the sample1 fixture\n");
        return 2;
    }
    Settings settings;
    OcrController ocr(&document);

    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("doc"), new ImageDocumentProvider(&document));
    engine.addImportPath(importPath);
    engine.rootContext()->setContextProperty(QStringLiteral("document"), &document);
    engine.rootContext()->setContextProperty(QStringLiteral("ocr"), &ocr);
    engine.rootContext()->setContextProperty(QStringLiteral("settings"), &settings);
    engine.loadFromModule("Snip", "Main");
    if (engine.rootObjects().isEmpty()) {
        std::fprintf(stderr, "cannot load Main.qml\n");
        return 2;
    }
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    window->show();
    QTest::qWait(200);

    QQuickItem *canvas = findCanvas(window->contentItem());
    QQuickItem *textButton = findByProperty(window->contentItem(), "symbol",
                                            QStringLiteral("T"));
    if (!canvas || !textButton) {
        std::fprintf(stderr, "canvas or the Text tool button is missing\n");
        return 2;
    }

    // 1. Clicking the T button selects the text tool.
    const QPoint buttonPoint = windowPoint(textButton, textButton->width() / 2,
                                           textButton->height() / 2);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, buttonPoint);
    QTest::qWait(50);
    check(canvas->property("tool").toString() == QLatin1String("text"),
          QStringLiteral("clicking T selects the text tool"));

    // 2. Dragging the documented region (60,30 640x100) opens the panel with
    //    the first line only.
    const QRectF imageRect = canvas->property("imageRect").toRectF();
    const qreal scale = canvas->property("pixelScale").toDouble();
    const QPointF from(imageRect.x() + 60 * scale, imageRect.y() + 30 * scale);
    const QPointF to(imageRect.x() + 700 * scale, imageRect.y() + 130 * scale);

    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier,
                      windowPoint(canvas, from.x(), from.y()));
    QTest::qWait(30);
    QTest::mouseMove(window, windowPoint(canvas,
                                         (from.x() + to.x()) / 2,
                                         (from.y() + to.y()) / 2));
    QTest::qWait(30);
    QTest::mouseMove(window, windowPoint(canvas, to.x(), to.y()));
    QTest::qWait(30);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier,
                        windowPoint(canvas, to.x(), to.y()));

    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 5000 && !(ocr.panelVisible() && !ocr.busy()))
        QTest::qWait(50);

    check(ocr.panelVisible(), QStringLiteral("the drag opens the panel"));
    check(!ocr.busy(), QStringLiteral("recognition finishes"));
    check(ocr.text() == QLatin1String("Read the text inside the box."),
          QStringLiteral("panel text is the dragged line"));
    check(ocr.wordCount() == 6, QStringLiteral("word count is 6"));
    check(ocr.lineCount() == 1, QStringLiteral("line count is 1"));

    // 3. An empty area reports no text instead of a blank panel. The panel
    //    narrowed the canvas, so take the current mapping again.
    const QRectF emptyRect = canvas->property("imageRect").toRectF();
    const qreal emptyScale = canvas->property("pixelScale").toDouble();
    const QPointF emptyFrom(emptyRect.x() + 60 * emptyScale,
                            emptyRect.y() + 300 * emptyScale);
    const QPointF emptyTo(emptyRect.x() + 500 * emptyScale,
                          emptyRect.y() + 380 * emptyScale);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier,
                      windowPoint(canvas, emptyFrom.x(), emptyFrom.y()));
    QTest::mouseMove(window, windowPoint(canvas, emptyTo.x(), emptyTo.y()));
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier,
                        windowPoint(canvas, emptyTo.x(), emptyTo.y()));
    timer.restart();
    while (timer.elapsed() < 5000 && ocr.busy())
        QTest::qWait(50);
    check(ocr.panelVisible() && !ocr.busy() && ocr.text().isEmpty()
              && ocr.error().isEmpty(),
          QStringLiteral("an empty crop finds no text"));

    // --- shapes: drag, preview == release, undo, Shift/Alt, Esc -----------
    // A 714x714 image lies 1:1 in the canvas below header/options, so image
    // pixels can be checked directly.
    ocr.closePanel();
    QImage shapeBase(714, 714, QImage::Format_RGB32);
    shapeBase.fill(QColor(QStringLiteral("#303030")));
    document.setImage(shapeBase);
    QTest::qWait(50);

    QQuickItem *shapeButton = findByProperty(window->contentItem(), "symbol",
                                             QStringLiteral("\u25C7"));
    if (!shapeButton) {
        std::fprintf(stderr, "the shape tool button is missing\n");
        return 2;
    }
    const QPoint shapePoint = windowPoint(shapeButton, shapeButton->width() / 2,
                                          shapeButton->height() / 2);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, shapePoint);
    QTest::qWait(50);
    check(canvas->property("tool").toString() == QLatin1String("shape"),
          QStringLiteral("clicking the shape button selects the shape tool"));

    window->setProperty("shapeKind", QStringLiteral("rect"));
    window->setProperty("shapeFilled", true);
    window->setProperty("shapeFillColor", QColor(QStringLiteral("#30d158")));
    window->setProperty("shapeStrokeColor", QColor(QStringLiteral("#ff453a")));
    window->setProperty("shapeStrokeWidth", 0.0);
    QTest::qWait(30);

    const QRectF shapeRect = canvas->property("imageRect").toRectF();
    const qreal shapeScale = canvas->property("pixelScale").toDouble();
    check(qFuzzyCompare(shapeScale, 1.0),
          QStringLiteral("the 714x714 image is shown 1:1"));
    const auto imagePos = [&](qreal x, qreal y) {
        return windowPoint(canvas, shapeRect.x() + x * shapeScale,
                           shapeRect.y() + y * shapeScale);
    };
    const auto pixel = [](const QImage &image, int x, int y) {
        return image.pixelColor(x, y).rgb();
    };

    const QImage before = document.renderedImage();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, imagePos(20, 20));
    QTest::qWait(20);
    QTest::mouseMove(window, imagePos(70, 50));
    QTest::qWait(20);
    QTest::mouseMove(window, imagePos(120, 80));
    QTest::qWait(20);
    const QImage preview = document.renderedImage();
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, imagePos(120, 80));
    QTest::qWait(20);
    const QImage released = document.renderedImage();

    check(preview == released,
          QStringLiteral("live preview equals the released shape"));
    check(pixel(released, 20, 20) == QColor(QStringLiteral("#30d158")).rgb()
              && pixel(released, 119, 79) == QColor(QStringLiteral("#30d158")).rgb(),
          QStringLiteral("filled rect covers its corners"));
    check(pixel(released, 19, 20) == pixel(before, 19, 20)
              && pixel(released, 120, 80) == pixel(before, 120, 80),
          QStringLiteral("filled rect leaves 1 px outside untouched"));
    check(document.canUndo(), QStringLiteral("one shape is one undo step"));
    document.undo();
    QTest::qWait(20);
    check(document.renderedImage() == before,
          QStringLiteral("undo restores the image"));
    check(!document.canUndo(), QStringLiteral("undo empties the stack"));

    // Shift/Alt are computed in shapeBounds(); QTest::mouseMove carries no
    // modifiers, so drive the function directly.
    const auto bounds = [&](QPointF anchor, QPointF current, bool shift, bool alt) {
        QVariant result;
        const bool invoked = QMetaObject::invokeMethod(
            canvas, "shapeBounds", Q_RETURN_ARG(QVariant, result),
            Q_ARG(QVariant, QVariant::fromValue(anchor)),
            Q_ARG(QVariant, QVariant::fromValue(current)),
            Q_ARG(QVariant, shift), Q_ARG(QVariant, alt));
        return invoked ? result.toList() : QVariantList();
    };

    QVariantList square = bounds(QPointF(20, 20), QPointF(120, 60), true, false);
    check(square.size() == 2
              && square.at(0).toPointF() == QPointF(20, 20)
              && square.at(1).toPointF() == QPointF(120, 120),
          QStringLiteral("Shift turns a 100x40 drag into a 100x100 square"));

    QVariantList centred = bounds(QPointF(70, 70), QPointF(90, 85), false, true);
    check(centred.size() == 2
              && centred.at(0).toPointF() == QPointF(50, 55)
              && centred.at(1).toPointF() == QPointF(90, 85),
          QStringLiteral("Alt grows the shape from the press point"));

    canvas->setProperty("shapeKind", QStringLiteral("line"));
    QVariantList diagonal = bounds(QPointF(10, 10), QPointF(100, 50), true, false);
    check(diagonal.size() == 2
              && diagonal.at(1).toPointF().x() == diagonal.at(1).toPointF().y(),
          QStringLiteral("Shift snaps a line to 45 degrees"));
    canvas->setProperty("shapeKind", QStringLiteral("rect"));

    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, imagePos(150, 150));
    QTest::qWait(20);
    QTest::mouseMove(window, imagePos(200, 200));
    QTest::qWait(20);
    check(document.annotations()->isDrawing(),
          QStringLiteral("a shape drag is in progress"));
    QTest::keyClick(window, Qt::Key_Escape);
    QTest::qWait(30);
    check(!document.annotations()->isDrawing(),
          QStringLiteral("Esc cancels the shape in progress"));
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, imagePos(200, 200));
    QTest::qWait(20);
    check(document.renderedImage() == before && !document.canUndo(),
          QStringLiteral("a cancelled shape leaves no pixels and no undo step"));

    // --- window size and title rules (pure functions) ---------------------
    const QSize output(2560, 1440);
    const QSize wide = WindowGeometry::windowSizeForImage(QSize(7680, 1440), output);
    check(wide.width() <= output.width() && wide.height() <= output.height(),
          QStringLiteral("a 7680x1440 capture fits one 2560x1440 output"));
    check(wide.width() == output.width(),
          QStringLiteral("a full-desktop capture uses the available width"));
    const int wideImageW = wide.width() - WindowGeometry::kStripWidth
                           - 2 * WindowGeometry::kMargin;
    const int wideImageH = wide.height() - WindowGeometry::kHeaderHeight
                           - WindowGeometry::kOptionsHeight
                           - 2 * WindowGeometry::kMargin;
    check(qAbs(wideImageW * 1440 - wideImageH * 7680) <= 7680,
          QStringLiteral("the fitted image keeps its aspect within one image px"));

    const QSize small = WindowGeometry::windowSizeForImage(QSize(100, 100), output);
    check(small == QSize(WindowGeometry::kMinimumWidth,
                         WindowGeometry::kMinimumHeight),
          QStringLiteral("a 100x100 capture opens in the minimum window"));
    check(small.width() - WindowGeometry::kStripWidth
              - 2 * WindowGeometry::kMargin >= 100,
          QStringLiteral("the minimum window leaves room for a 100x100 image"));

    const QSize tiny = WindowGeometry::windowSizeForImage(QSize(7680, 1440),
                                                          QSize(300, 200));
    check(tiny.width() <= 300 && tiny.height() <= 200,
          QStringLiteral("the window never exceeds a tiny usable area"));

    const QString title = WindowGeometry::windowTitle(
        QStringLiteral("/tmp/sample.png"), QSize(256, 256));
    check(title.contains(QStringLiteral("sample.png"))
              && title.contains(QStringLiteral("256x256")),
          QStringLiteral("the title has the file name and the image size"));
    check(WindowGeometry::windowTitle(QString(), QSize(10, 20))
              .contains(QStringLiteral("clipboard")),
          QStringLiteral("a clipboard image is named clipboard in the title"));

    if (failures == 0)
        std::printf("all UI input checks passed\n");
    return failures == 0 ? 0 : 1;
}
