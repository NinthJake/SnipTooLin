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

#include <QClipboard>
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
#include <QPointingDevice>
#include <QWheelEvent>
#include <cmath>

#include <cstdio>

namespace {

// Stand-in for the real AppController: records copy requests instead of
// touching the user's clipboard. The QML only calls these two methods.
class FakeApp : public QObject
{
    Q_OBJECT

public:
    int copies = 0;

    Q_INVOKABLE bool copyToClipboard()
    {
        ++copies;
        return true;
    }
    Q_INVOKABLE bool saveImage(const QUrl &) { return true; }
};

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
// Collects items that expose a property, walking childItems() (QML items are
// not always QObject-children of the content item).
void collectWithProperty(QQuickItem *root, const char *name, QList<QQuickItem *> *out)
{
    if (root->property(name).isValid())
        out->append(root);
    for (QQuickItem *child : root->childItems())
        collectWithProperty(child, name, out);
}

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
    FakeApp fakeApp;

    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("doc"), new ImageDocumentProvider(&document));
    engine.addImportPath(importPath);
    engine.rootContext()->setContextProperty(QStringLiteral("document"), &document);
    engine.rootContext()->setContextProperty(QStringLiteral("ocr"), &ocr);
    engine.rootContext()->setContextProperty(QStringLiteral("settings"), &settings);
    engine.rootContext()->setContextProperty(QStringLiteral("app"), &fakeApp);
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
    // --- keyboard map ------------------------------------------------------
    const auto pressKey = [&](Qt::Key key,
                              Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        window->requestActivate();
        QTest::qWait(5);
        QTest::keyClick(window, key, modifiers);
        QTest::qWait(30);
    };
    const auto toolIs = [&](const char *tool) {
        return canvas->property("tool").toString() == QLatin1String(tool);
    };

    pressKey(Qt::Key_H);
    check(toolIs("highlight"), QStringLiteral("H selects the highlighter"));
    pressKey(Qt::Key_S);
    check(toolIs("shape"), QStringLiteral("S selects the shape tool"));
    pressKey(Qt::Key_B);
    check(toolIs("blur"), QStringLiteral("B selects the blur tool"));
    pressKey(Qt::Key_T);
    check(toolIs("text"), QStringLiteral("T selects the text tool"));
    pressKey(Qt::Key_P);
    check(toolIs("pen"), QStringLiteral("P selects the pen"));

    // Tool letters must not fire while the settings overlay is open (its
    // controls keep the keyboard).
    window->setProperty("settingsOpen", true);
    QTest::qWait(30);
    canvas->setFocus(true); // focus is not on the canvas, but the shortcut
    pressKey(Qt::Key_T);    // must stay quiet regardless
    check(toolIs("pen"), QStringLiteral("T is ignored while settings is open"));
    pressKey(Qt::Key_Escape);
    QTest::qWait(30);
    check(!window->property("settingsOpen").toBool(),
          QStringLiteral("Esc closes the settings overlay first"));
    check(window->isVisible(), QStringLiteral("the window stays open after Esc"));

    // --- the settings dialog's strength slider drives the next stroke --------
    window->setProperty("settingsOpen", true);
    QTest::qWait(50);
    QQuickItem *strengthSlider = nullptr;
    {
        QList<QQuickItem *> items;
        collectWithProperty(window->contentItem(), "from", &items);
        for (QQuickItem *item : items) {
            const double fromValue = item->property("from").toDouble();
            const double toValue = item->property("to").toDouble();
            if (fromValue > 0.19 && fromValue < 0.21
                && toValue > 0.89 && toValue < 0.91) {
                strengthSlider = item;
                break;
            }
        }
    }
    check(strengthSlider != nullptr,
          QStringLiteral("the settings dialog has a strength slider"));
    if (strengthSlider) {
        const QPoint endPoint = windowPoint(strengthSlider,
                                            strengthSlider->width() - 3,
                                            strengthSlider->height() / 2);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, endPoint);
        QTest::qWait(50);
    }
    check(qAbs(settings.highlightOpacity() - 0.9) < 0.001,
          QStringLiteral("dragging the slider writes highlight/opacity 0.9"));
    pressKey(Qt::Key_Escape);
    QTest::qWait(30);
    check(!window->property("settingsOpen").toBool(),
          QStringLiteral("Esc closes the settings dialog again"));

    pressKey(Qt::Key_H);
    QImage strengthBase(714, 714, QImage::Format_RGB32);
    strengthBase.fill(QColor(QStringLiteral("#ffffff")));
    document.setImage(strengthBase);
    QTest::qWait(50);
    const QRectF strengthRect = canvas->property("imageRect").toRectF();
    const qreal strengthScale = canvas->property("pixelScale").toDouble();
    const QPoint strengthFrom = windowPoint(canvas,
                                           strengthRect.x() + 40 * strengthScale,
                                           strengthRect.y() + 40 * strengthScale);
    const QPoint strengthTo = windowPoint(canvas,
                                         strengthRect.x() + 200 * strengthScale,
                                         strengthRect.y() + 40 * strengthScale);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, strengthFrom);
    QTest::mouseMove(window, strengthTo);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, strengthTo);
    QTest::qWait(50);
    const QVector<Annotation> strokes = document.annotations()->annotations();
    check(!strokes.isEmpty()
              && qAbs(strokes.last().highlightOpacity - 0.9) < 0.001,
          QStringLiteral("the next highlight stroke uses the dialog strength"));
    check(document.renderedImage().pixelColor(120, 40).blue() < 60,
          QStringLiteral("the drawn highlight is strong on white"));

    // --- multi-step undo and redo -------------------------------------------
    QImage historyBase(714, 714, QImage::Format_RGB32);
    historyBase.fill(QColor(QStringLiteral("#303030")));
    document.setImage(historyBase);
    QTest::qWait(50);
    const QImage historyStart = document.renderedImage();
    const QRectF historyRect = canvas->property("imageRect").toRectF();
    const qreal historyScale = canvas->property("pixelScale").toDouble();
    const auto historyPos = [&](qreal x, qreal y) {
        return windowPoint(canvas, historyRect.x() + x * historyScale,
                           historyRect.y() + y * historyScale);
    };
    const auto drawStroke = [&](qreal y) {
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier,
                          historyPos(40, y));
        QTest::mouseMove(window, historyPos(120, y));
        QTest::mouseMove(window, historyPos(200, y));
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier,
                            historyPos(200, y));
        QTest::qWait(30);
    };

    drawStroke(100);
    drawStroke(200);
    drawStroke(300);
    const QImage afterThree = document.renderedImage();
    check(document.canUndo(), QStringLiteral("three strokes are undoable"));

    pressKey(Qt::Key_Z, Qt::ControlModifier);
    pressKey(Qt::Key_Z, Qt::ControlModifier);
    pressKey(Qt::Key_Z, Qt::ControlModifier);
    check(!document.canUndo() && document.renderedImage() == historyStart,
          QStringLiteral("three Ctrl+Z steps return to the base image"));

    pressKey(Qt::Key_Y, Qt::ControlModifier);
    pressKey(Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
    pressKey(Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
    check(document.renderedImage() == afterThree && !document.canRedo(),
          QStringLiteral("Ctrl+Y and two Ctrl+Shift+Z redo all three strokes"));

    pressKey(Qt::Key_Z, Qt::ControlModifier);
    drawStroke(420);
    check(!document.canRedo(), QStringLiteral("a new stroke clears redo"));

    // A stroke cancelled mid-drag leaves the histories alone.
    const QImage beforeCancel = document.renderedImage();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier,
                      historyPos(40, 500));
    QTest::mouseMove(window, historyPos(120, 500));
    pressKey(Qt::Key_Escape);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier,
                        historyPos(120, 500));
    QTest::qWait(30);
    check(!document.annotations()->isDrawing()
              && document.renderedImage() == beforeCancel,
          QStringLiteral("Esc cancels the stroke without adding history"));

    // --- Ctrl+C, Ctrl+S -----------------------------------------------------
    pressKey(Qt::Key_C, Qt::ControlModifier);
    check(fakeApp.copies == 1,
          QStringLiteral("Ctrl+C asks the app to copy"));

    pressKey(Qt::Key_S, Qt::ControlModifier);
    QTest::qWait(100);
    QObject *saveDialog = window->findChild<QObject *>(QStringLiteral("saveDialog"));
    check(saveDialog && saveDialog->property("visible").toBool(),
          QStringLiteral("Ctrl+S opens the save dialog"));
    if (saveDialog)
        QMetaObject::invokeMethod(saveDialog, "close");
    QTest::qWait(50);

    // --- Esc: cancel stroke, then close the OCR panel, then the window ------
    pressKey(Qt::Key_P);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier,
                      historyPos(40, 600));
    QTest::mouseMove(window, historyPos(100, 600));
    pressKey(Qt::Key_Escape);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier,
                        historyPos(100, 600));
    QTest::qWait(30);
    check(window->isVisible() && !document.annotations()->isDrawing(),
          QStringLiteral("Esc with a stroke cancels it, not the window"));

    document.setImage(QImage(sourceDir + QStringLiteral("/testdata/ocr/sample1.png")));
    QTest::qWait(50);
    ocr.recognizeRegion(60, 30, 640, 100);
    timer.restart();
    while (timer.elapsed() < 5000 && !(ocr.panelVisible() && !ocr.busy()))
        QTest::qWait(50);
    check(ocr.panelVisible(), QStringLiteral("the panel is open again"));

    // Ctrl+C with the focus in the panel's selectable text must not copy the
    // image; the document shortcut steps aside for the text.
    QQuickItem *textLine = findByProperty(window->contentItem(), "selectByMouse", true);
    if (textLine)
        textLine->forceActiveFocus();
    QTest::qWait(50);
    const int copiesBeforeText = fakeApp.copies;
    if (textLine) {
        QMetaObject::invokeMethod(textLine, "selectAll");
        QTest::qWait(20);
    }
    pressKey(Qt::Key_C, Qt::ControlModifier);
    check(!textLine || fakeApp.copies == copiesBeforeText,
          QStringLiteral("Ctrl+C in the OCR text does not copy the image"));
    check(!textLine
              || QGuiApplication::clipboard()->text()
                     == textLine->property("text").toString(),
          QStringLiteral("Ctrl+C in the OCR text copies the selected text"));

    // Tool letters and save stay inactive while the text has focus.
    const QString toolBeforeText = canvas->property("tool").toString();
    pressKey(Qt::Key_H);
    check(canvas->property("tool").toString() == toolBeforeText,
          QStringLiteral("tool keys are ignored while the OCR text has focus"));
    pressKey(Qt::Key_S, Qt::ControlModifier);
    QTest::qWait(80);
    QObject *saveWhileText = window->findChild<QObject *>(QStringLiteral("saveDialog"));
    check(!saveWhileText || !saveWhileText->property("visible").toBool(),
          QStringLiteral("Ctrl+S is ignored while the OCR text has focus"));

    pressKey(Qt::Key_Escape);
    QTest::qWait(50);
    check(!ocr.panelVisible() && window->isVisible(),
          QStringLiteral("Esc closes the OCR panel before the window"));

    // --- Zoom and pan --------------------------------------------------------
    {
        pressKey(Qt::Key_P);
        QTest::qWait(30);
        const auto num = [&](const char *name) { return canvas->property(name).toDouble(); };
        const auto ipt = [&](qreal x, qreal y) {
            QVariant r;
            QMetaObject::invokeMethod(canvas, "imagePoint", Q_RETURN_ARG(QVariant, r),
                                      Q_ARG(QVariant, x), Q_ARG(QVariant, y));
            return r.toPointF();
        };
        // Qt Wayland reports every wheel event from a device of type
        // TouchScreen with pointer type Finger and a pixelDelta of 15 per
        // notch (seen with SNIP_DEBUG_WHEEL=1 on Hyprland). Mimic that:
        // WheelHandler's default devices (mouse, touchpad) rejected it.
        static QPointingDevice waylandWheelDevice(
            QStringLiteral("wayland-wheel"), 1, QInputDevice::DeviceType::TouchScreen,
            QPointingDevice::PointerType::Finger, QInputDevice::Capability::Scroll
                | QInputDevice::Capability::Position, 1, 0);
        const auto wheel = [&](QPointF itemPos, int delta, Qt::KeyboardModifiers mods = {}) {
            const QPointF local = canvas->mapToScene(itemPos);
            QWheelEvent event(local, window->mapToGlobal(local), QPoint(0, delta / 8),
                              QPoint(0, delta), Qt::NoButton, mods, Qt::NoScrollPhase,
                              false, Qt::MouseEventNotSynthesized, &waylandWheelDevice);
            QGuiApplication::sendEvent(window, &event);
            QTest::qWait(30);
        };
        const qreal fit = num("fitScale");
        const QPointF centre(canvas->width() / 2, canvas->height() / 2);
        for (int i = 0; i < 6; ++i)
            wheel(centre, 120);
        // Off-centre cursor with both axes overflowing: no clamping, so the
        // anchor must hold exactly.
        const QPointF cursor(canvas->width() * 0.4, canvas->height() * 0.45);
        const QPointF under = ipt(cursor.x(), cursor.y());
        wheel(cursor, 120);
        const qreal zoomed = num("pixelScale");
        check(zoomed > fit * 3 && !canvas->property("fitMode").toBool(),
              QStringLiteral("wheel up zooms in"));
        const QPointF after = ipt(cursor.x(), cursor.y());
        check(std::abs(after.x() - under.x()) < 0.5 && std::abs(after.y() - under.y()) < 0.5,
              QStringLiteral("the pixel under the cursor stays put while zooming"));
        const QPointF back = canvas->property("imageRect").toRectF().topLeft()
                             + QPointF(100 * zoomed, 60 * zoomed);
        check(std::abs(ipt(back.x(), back.y()).x() - 100) < 1e-6,
              QStringLiteral("imagePoint inverts the zoomed mapping"));

        // A stroke at zoom lands on the image pixels under the pointer.
        const QRectF zr = canvas->property("imageRect").toRectF();
        const QPointF target(zr.x() + (-zr.x() + canvas->width() / 2) , canvas->height() / 2);
        const QPointF tImage = ipt(target.x(), target.y());
        const QImage beforeZoomStroke = document.renderedImage();
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier,
                          windowPoint(canvas, target.x(), target.y()));
        QTest::mouseMove(window, windowPoint(canvas, target.x() + 10, target.y()));
        QTest::mouseMove(window, windowPoint(canvas, target.x() + 40, target.y()));
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier,
                            windowPoint(canvas, target.x() + 40, target.y()));
        QTest::qWait(30);
        const QImage strokeImage = document.renderedImage();
        const int sx = int(tImage.x() + 20 / zoomed);
        const int sy = int(tImage.y());
        check(strokeImage.size() == beforeZoomStroke.size()
                  && strokeImage.pixel(sx, sy) != beforeZoomStroke.pixel(sx, sy),
              QStringLiteral("a stroke drawn while zoomed marks the image pixel under the pointer"));
        document.undo();
        QTest::qWait(20);

        // Middle drag pans; the image never leaves a gap on an overflowing side.
        const QRectF r0 = canvas->property("imageRect").toRectF();
        const QPoint mid = windowPoint(canvas, canvas->width() / 2, canvas->height() / 2);
        QTest::mousePress(window, Qt::MiddleButton, Qt::NoModifier, mid);
        QTest::mouseMove(window, mid + QPoint(15, 10));
        QTest::mouseMove(window, mid + QPoint(40, 25));
        QTest::mouseRelease(window, Qt::MiddleButton, Qt::NoModifier, mid + QPoint(40, 25));
        QTest::qWait(30);
        const QRectF r1 = canvas->property("imageRect").toRectF();
        check(std::abs((r1.x() - r0.x()) - 40) < 1.5 || r1.x() == 0,
              QStringLiteral("a middle drag pans the view"));
        for (int i = 0; i < 40; ++i)
            wheel(cursor, 120);
        check(num("pixelScale") == 32, QStringLiteral("zoom tops out at 32x"));
        // Free pan: far past the edge into empty canvas, but 64 px stay in view.
        // Pointer positions outside the window are not delivered, so a long
        // pan is several drags that stay inside the canvas.
        const auto drag = [&](QPoint by) {
            const int steps = std::max(1, int(std::max(std::abs(by.x()), std::abs(by.y())) / 150));
            const QPoint part = by / steps;
            for (int i = 0; i < steps; ++i) {
                QTest::mousePress(window, Qt::MiddleButton, Qt::NoModifier, mid);
                QTest::mouseMove(window, mid + part / 2);
                QTest::mouseMove(window, mid + part);
                QTest::mouseRelease(window, Qt::MiddleButton, Qt::NoModifier, mid + part);
                QTest::qWait(30);
            }
        };
        // Back to a modest zoom so the image is smaller than the drag range.
        for (int i = 0; i < 80 && num("pixelScale") > fit * 2; ++i)
            wheel(cursor, -120);
        drag(QPoint(3000, 3000));

        const QRectF r2 = canvas->property("imageRect").toRectF();
        check(r2.x() > 0 && r2.y() > 0,
              QStringLiteral("the image can be dragged past its edge into empty canvas"));
        check(std::abs(r2.x() - (canvas->width() - 64)) < 0.5
                  && std::abs(r2.y() - (canvas->height() - 64)) < 0.5,
              QStringLiteral("at least 64 px of the image stay in view (right/bottom)"));
        drag(QPoint(-6000, -6000));
        const QRectF r3 = canvas->property("imageRect").toRectF();
        check(std::abs(r3.right() - 64) < 0.5 && std::abs(r3.bottom() - 64) < 0.5,
              QStringLiteral("at least 64 px of the image stay in view (left/top)"));
        // An empty-canvas click must not draw or crash.
        const QImage beforeEmpty = document.renderedImage();
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                          windowPoint(canvas, canvas->width() - 10, canvas->height() - 10));
        QTest::qWait(30);
        check(document.renderedImage() == beforeEmpty,
              QStringLiteral("a click on empty canvas draws nothing"));
        // Zooming keeps the cursor point fixed, with no snap back.
        const QPointF underEmpty = ipt(cursor.x(), cursor.y());
        wheel(cursor, -120);
        const QPointF afterOut = ipt(cursor.x(), cursor.y());
        check(std::abs(afterOut.x() - underEmpty.x()) < 0.5
                  && std::abs(afterOut.y() - underEmpty.y()) < 0.5,
              QStringLiteral("zooming out keeps the point under the cursor"));

        for (int i = 0; i < 80; ++i)
            wheel(cursor, -120);
        check(num("pixelScale") == fit && canvas->property("fitMode").toBool(),
              QStringLiteral("wheel down stops at fit and re-enters fit mode"));
        // Panning at fit leaves fit mode; Ctrl+0 returns.
        drag(QPoint(30, 20));
        check(!canvas->property("fitMode").toBool(),
              QStringLiteral("panning at fit leaves fit mode"));
        pressKey(Qt::Key_0, Qt::ControlModifier);
        check(canvas->property("fitMode").toBool(), QStringLiteral("Ctrl+0 returns to fit"));
    }

    // --- Ctrl+Q quits -------------------------------------------------------
    pressKey(Qt::Key_Q, Qt::ControlModifier);
    QTest::qWait(100);
    check(!window->isVisible(), QStringLiteral("Ctrl+Q closes the window"));

    if (failures == 0)
        std::printf("all UI input checks passed\n");
    return failures == 0 ? 0 : 1;
}

#include "snip_ui_test.moc"
