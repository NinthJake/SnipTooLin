#include "ImageDocument.h"
#include "OcrController.h"
#include "OcrEngine.h"
#include "Settings.h"
#include "WindowGeometry.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include <QStandardPaths>
#include <QTextStream>
#include <QTimer>
#include <QUrl>
#include <QWheelEvent>
#include <QtMath>

#include <cstdio>
#include <limits>

namespace {

// Qt 6.12 drops qCritical output when stderr is not a terminal, but CLI
// diagnostics have to reach stderr when it is redirected too.
void reportError(const QString &message)
{
    const QByteArray bytes = message.toLocal8Bit();
    fwrite(bytes.constData(), 1, size_t(bytes.size()), stderr);
    fputc('\n', stderr);
    fflush(stderr);
}

struct Options
{
    QString inputFile;
    QString dumpFile;
    QString ocrRegion;
    QString scriptFile;
    QString ocrPanelRegion;
    bool dump = false;
    double dumpZoom = 0; // item px per image px; 0 = fit
    bool dumpCenterSet = false;
    double dumpCenterX = 0;
    double dumpCenterY = 0;
    bool captured = false;
    bool ocr = false;
    bool ocrBoxes = false;
    bool showSettings = false;
    bool help = false;
    bool hasOrigin = false;
    int originX = 0;
    int originY = 0;
    QString configGet;
    QString configSetKey;
    QString configSetValue;
    bool configSet = false;
    // Parsing errors exit 1, except for anything on the --ocr command line.
    int errorExitCode = 1;
};

void printUsage()
{
    QTextStream out(stdout);
    out << "usage: snip [--captured] [<file.png>]\n"
           "       snip --dump <out.png> [--settings] <file.png>\n"
           "       snip --ocr <file.png> [--ocr-region X,Y,W,H] [--ocr-boxes]\n"
           "       snip --captured --ocr-panel X,Y,W,H [--dump OUT] <file.png>\n"
           "       snip --config-get <group/key>\n"
           "       snip --config-set <group/key> <value>\n"
           "\n"
           "  <file.png>    image to open (default: read an image from the clipboard)\n"
           "  --captured    mark the image as a fresh capture: copy it to the clipboard,\n"
           "                auto-save it and delete its $XDG_RUNTIME_DIR/snip temp file\n"
           "                on exit (snip-capture passes this)\n"
           "  --script FILE apply annotation operations from FILE before showing the image\n"
           "  --dump OUT    render the editor window offscreen to OUT and exit\n"
           "  --zoom Z      with --dump: zoom factor (1 = 100%) instead of fit\n"
           "  --center X,Y  with --dump: image point at the view centre (default: middle)\n"
           "  --settings    start with the settings dialog open (use with --dump)\n"
           "  --ocr         print the text tesseract finds in the image and exit\n"
           "  --ocr-region  OCR only this rectangle (X,Y,W,H in image pixels)\n"
           "  --ocr-boxes   print one word per line: x y w h conf text\n"
           "  --ocr-panel   open the editor with the text panel for this rectangle\n"
           "                already filled in (headless test hook, works with --dump)\n"
           "  --origin X,Y  layout origin of the capture: open on the output that\n"
           "                contains it (snip-capture passes this)\n"
           "  --config-get KEY      print one setting and exit\n"
           "  --config-set KEY VAL  write one setting and exit\n"
           "  -h, --help    show this help\n";
    out.flush();
}

// Parses argv without touching Qt so that the platform can be chosen before
// QGuiApplication is constructed (--dump needs the offscreen platform).
bool parseOptions(const QStringList &args, Options *options)
{
    for (const QString &arg : args) {
        if (arg == QLatin1String("--ocr") || arg == QLatin1String("--ocr-boxes")
            || arg == QLatin1String("--ocr-region")
            || arg == QLatin1String("--ocr-panel")) {
            options->errorExitCode = 2;
            break;
        }
    }

    for (int i = 1; i < args.size(); ++i) {
        const QString &arg = args.at(i);
        if (arg == QLatin1String("--dump")) {
            if (i + 1 >= args.size()) {
                reportError(QStringLiteral("snip: --dump needs an output file"));
                return false;
            }
            options->dump = true;
            options->dumpFile = args.at(++i);
        } else if (arg == QLatin1String("--zoom")) {
            bool ok = false;
            if (i + 1 < args.size())
                options->dumpZoom = args.at(++i).toDouble(&ok);
            if (!ok || options->dumpZoom <= 0) {
                reportError(QStringLiteral("snip: --zoom needs a positive number"));
                return false;
            }
        } else if (arg == QLatin1String("--center")) {
            const QStringList parts = i + 1 < args.size()
                ? args.at(++i).split(QLatin1Char(',')) : QStringList();
            bool okX = false;
            bool okY = false;
            if (parts.size() == 2) {
                options->dumpCenterX = parts.at(0).toDouble(&okX);
                options->dumpCenterY = parts.at(1).toDouble(&okY);
            }
            if (!okX || !okY) {
                reportError(QStringLiteral("snip: --center needs X,Y"));
                return false;
            }
            options->dumpCenterSet = true;
        } else if (arg == QLatin1String("--script")) {
            if (i + 1 >= args.size()) {
                reportError(QStringLiteral("snip: --script needs a file"));
                return false;
            }
            options->scriptFile = args.at(++i);
        } else if (arg == QLatin1String("--captured")) {
            options->captured = true;
        } else if (arg == QLatin1String("--ocr")) {
            options->ocr = true;
        } else if (arg == QLatin1String("--ocr-boxes")) {
            options->ocrBoxes = true;
        } else if (arg == QLatin1String("--ocr-region")) {
            if (i + 1 >= args.size()) {
                reportError(QStringLiteral("snip: --ocr-region needs X,Y,W,H"));
                return false;
            }
            options->ocrRegion = args.at(++i);
        } else if (arg == QLatin1String("--ocr-panel")) {
            if (i + 1 >= args.size()) {
                reportError(QStringLiteral("snip: --ocr-panel needs X,Y,W,H"));
                return false;
            }
            options->ocrPanelRegion = args.at(++i);
        } else if (arg == QLatin1String("--origin")) {
            if (i + 1 >= args.size()) {
                reportError(QStringLiteral("snip: --origin needs X,Y"));
                return false;
            }
            const QStringList parts = args.at(++i).split(QLatin1Char(','));
            bool xOk = false;
            bool yOk = false;
            if (parts.size() == 2)
                options->originX = parts.at(0).trimmed().toInt(&xOk);
            if (parts.size() == 2)
                options->originY = parts.at(1).trimmed().toInt(&yOk);
            if (parts.size() != 2 || !xOk || !yOk) {
                reportError(QStringLiteral("snip: --origin needs X,Y in layout pixels"));
                return false;
            }
            options->hasOrigin = true;
        } else if (arg == QLatin1String("--config-get")) {
            if (i + 1 >= args.size()) {
                reportError(QStringLiteral("snip: --config-get needs a <group/key>"));
                return false;
            }
            options->configGet = args.at(++i);
        } else if (arg == QLatin1String("--config-set")) {
            if (i + 2 >= args.size()) {
                reportError(QStringLiteral("snip: --config-set needs a <group/key> and a value"));
                return false;
            }
            options->configSet = true;
            options->configSetKey = args.at(++i);
            options->configSetValue = args.at(++i);
        } else if (arg == QLatin1String("--settings")) {
            options->showSettings = true;
        } else if (arg == QLatin1String("--help") || arg == QLatin1String("-h")) {
            options->help = true;
        } else if (arg.startsWith(QLatin1Char('-'))) {
            reportError(QStringLiteral("snip: unknown option ") + arg);
            return false;
        } else if (options->inputFile.isEmpty()) {
            options->inputFile = arg;
        } else {
            reportError(QStringLiteral("snip: unexpected argument ") + arg);
            return false;
        }
    }
    if ((options->dumpZoom > 0 || options->dumpCenterSet) && !options->dump) {
        reportError(QStringLiteral("snip: --zoom and --center need --dump"));
        return false;
    }
    if (options->dump && options->inputFile.isEmpty()) {
        reportError(QStringLiteral("snip: --dump needs an image file"));
        return false;
    }
    if (options->ocr) {
        if (options->inputFile.isEmpty()) {
            reportError(QStringLiteral("snip: --ocr needs an image file"));
            return false;
        }
        if (options->dump) {
            reportError(QStringLiteral("snip: --ocr and --dump cannot be combined"));
            return false;
        }
        if (!options->ocrPanelRegion.isEmpty()) {
            reportError(QStringLiteral("snip: --ocr and --ocr-panel cannot be combined"));
            return false;
        }
    } else if (!options->ocrRegion.isEmpty()
               || (options->ocrBoxes && options->ocrPanelRegion.isEmpty())) {
        reportError(QStringLiteral(
            "snip: --ocr-region needs --ocr, --ocr-boxes needs --ocr or --ocr-panel"));
        return false;
    }
    if (!options->ocrPanelRegion.isEmpty() && options->inputFile.isEmpty()) {
        reportError(QStringLiteral("snip: --ocr-panel needs an image file"));
        return false;
    }
    if (options->configSet || !options->configGet.isEmpty()) {
        if (options->dump || options->captured || options->ocr || options->ocrBoxes
            || !options->ocrRegion.isEmpty() || options->showSettings
            || !options->inputFile.isEmpty()) {
            reportError(QStringLiteral(
                "snip: --config-get/--config-set cannot be combined with other arguments"));
            return false;
        }
    }
    return true;
}

// Parses X,Y,W,H where the width and height are positive.
bool parseOcrRegion(const QString &text, QRect *region)
{
    const QStringList parts = text.split(QLatin1Char(','));
    if (parts.size() != 4)
        return false;
    int values[4] = {0, 0, 0, 0};
    for (int i = 0; i < 4; ++i) {
        bool ok = false;
        values[i] = parts.at(i).trimmed().toInt(&ok);
        if (!ok)
            return false;
    }
    if (values[2] <= 0 || values[3] <= 0)
        return false;
    *region = QRect(values[0], values[1], values[2], values[3]);
    return true;
}

// The output whose physical layout rectangle contains the capture origin.
// QScreen reports layout positions unscaled but sizes divided by the device
// pixel ratio, so the physical rectangle is position + size*dpr. Anything
// outside the layout falls back to the nearest output.
QScreen *screenForOrigin(const QPoint &origin)
{
    QScreen *closest = nullptr;
    qint64 closestDistance = std::numeric_limits<qint64>::max();
    for (QScreen *screen : QGuiApplication::screens()) {
        const QRect rect(screen->geometry().topLeft(),
                         screen->geometry().size() * screen->devicePixelRatio());
        if (rect.contains(origin))
            return screen;
        const qint64 dx = origin.x() < rect.left() ? rect.left() - origin.x()
                          : origin.x() > rect.right() ? origin.x() - rect.right()
                                                      : 0;
        const qint64 dy = origin.y() < rect.top() ? rect.top() - origin.y()
                          : origin.y() > rect.bottom() ? origin.y() - rect.bottom()
                                                       : 0;
        if (dx * dx + dy * dy < closestDistance) {
            closestDistance = dx * dx + dy * dy;
            closest = screen;
        }
    }
    return closest ? closest : QGuiApplication::primaryScreen();
}

// Hyprland does not let Wayland clients position themselves, so after the
// window is mapped the editor asks the compositor to float its own window,
// resize it, move it to the capture's output and centre it. Skipped on other
// compositors (and in --dump), where the compositor's placement stands.
class HyprlandPlacement : public QObject
{
public:
    HyprlandPlacement(QString monitor, const QSize &size, QObject *parent)
        : QObject(parent)
        , m_monitor(std::move(monitor))
        , m_size(size)
    {
    }

    void start() { attempt(0); }

private:
    void attempt(int tries)
    {
        if (tries > 40 || m_monitor.isEmpty())
            return;
        QString address;
        bool floating = false;
        if (!findWindow(&address, &floating)) {
            QTimer::singleShot(50, this, [this, tries] { attempt(tries + 1); });
            return;
        }
        if (!floating)
            dispatch(QStringLiteral("hl.dsp.window.float({ window = \"address:%1\", "
                                    "action = \"toggle\" })")
                         .arg(address));
        dispatch(QStringLiteral("hl.dsp.window.resize({ window = \"address:%1\", "
                                "x = %2, y = %3 })")
                     .arg(address)
                     .arg(m_size.width())
                     .arg(m_size.height()));
        dispatch(QStringLiteral("hl.dsp.window.move({ window = \"address:%1\", "
                                "monitor = \"%2\" })")
                     .arg(address, m_monitor));
        dispatch(QStringLiteral("hl.dsp.window.center({ window = \"address:%1\" })")
                     .arg(address));
    }

    bool findWindow(QString *address, bool *floating)
    {
        QProcess process;
        process.start(QStringLiteral("hyprctl"),
                      {QStringLiteral("-j"), QStringLiteral("clients")});
        if (!process.waitForFinished(1000)) {
            process.kill();
            return false;
        }
        if (process.exitCode() != 0)
            return false;
        const QJsonArray clients =
            QJsonDocument::fromJson(process.readAllStandardOutput()).array();
        const qint64 pid = QCoreApplication::applicationPid();
        for (const QJsonValue &value : clients) {
            const QJsonObject client = value.toObject();
            if (client.value(QStringLiteral("pid")).toInteger() != pid)
                continue;
            *address = client.value(QStringLiteral("address")).toString();
            *floating = client.value(QStringLiteral("floating")).toBool();
            return !address->isEmpty();
        }
        return false;
    }

    void dispatch(const QString &expression)
    {
        QProcess process;
        process.start(QStringLiteral("hyprctl"),
                      {QStringLiteral("dispatch"), expression});
        if (!process.waitForFinished(1000) || process.exitCode() != 0)
            qWarning().noquote() << "snip: hyprctl could not apply" << expression;
    }

    QString m_monitor;
    QSize m_size;
};

QByteArray pngBytes(const QImage &image)
{
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return bytes;
}

// Reads the image/png clipboard via wl-paste; empty QImage if unavailable.
QImage imageFromClipboard()
{
    QProcess process;
    process.start(QStringLiteral("wl-paste"),
                  {QStringLiteral("--type"), QStringLiteral("image/png")});
    if (!process.waitForStarted(3000)) {
        qCritical("snip: cannot run wl-paste: %s",
                  qUtf8Printable(process.errorString()));
        return {};
    }
    process.closeWriteChannel();
    if (!process.waitForFinished(5000)) {
        process.kill();
        process.waitForFinished();
        qCritical("snip: wl-paste did not answer");
        return {};
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        qCritical("snip: clipboard has no image/png data (%s)",
                  qUtf8Printable(QString::fromUtf8(process.readAllStandardError()).trimmed()));
        return {};
    }
    const QByteArray data = process.readAllStandardOutput();
    if (data.isEmpty()) {
        qCritical("snip: clipboard image is empty");
        return {};
    }
    return QImage::fromData(data, "PNG");
}

// Puts the image on the Wayland clipboard. wl-copy forks a daemon that keeps
// serving the selection, so this works both at startup and for Ctrl+C.
bool copyImageToClipboard(const QImage &image, QString *error)
{
    if (image.isNull()) {
        *error = QStringLiteral("no image to copy");
        return false;
    }
    const QByteArray bytes = pngBytes(image);
    if (bytes.isEmpty()) {
        *error = QStringLiteral("could not encode the image as PNG");
        return false;
    }
    QProcess process;
    process.start(QStringLiteral("wl-copy"),
                  {QStringLiteral("--type"), QStringLiteral("image/png")});
    if (!process.waitForStarted(3000)) {
        *error = QStringLiteral("cannot run wl-copy: %1").arg(process.errorString());
        return false;
    }
    process.write(bytes);
    process.closeWriteChannel();
    if (!process.waitForFinished(5000)) {
        process.kill();
        process.waitForFinished();
        *error = QStringLiteral("wl-copy did not finish");
        return false;
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        *error = QStringLiteral("wl-copy failed: %1")
                     .arg(QString::fromUtf8(process.readAllStandardError()).trimmed());
        return false;
    }
    return true;
}

// Saves a fresh capture into the configured folder so it is never lost to a
// crash. Returns the written path, or empty if autosave is off or it failed.
QString autosaveCapture(const QImage &image, Settings &settings)
{
    if (image.isNull() || !settings.autosave())
        return {};
    const QString dirPath = settings.saveDirectory();
    QDir dir(dirPath);
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        qWarning().noquote() << "snip: cannot create" << dirPath;
        return {};
    }
    const QString base = QStringLiteral("snip-")
                         + QDateTime::currentDateTime().toString(
                             QStringLiteral("yyyyMMdd-HHmmss"));
    QString path = dir.filePath(base + QStringLiteral(".png"));
    for (int suffix = 1; QFileInfo::exists(path); ++suffix)
        path = dir.filePath(QStringLiteral("%1-%2.png").arg(base).arg(suffix));
    if (!image.save(path, "PNG")) {
        qWarning().noquote() << "snip: cannot autosave to" << path;
        return {};
    }
    return path;
}

// snip-capture puts its temp PNGs in $XDG_RUNTIME_DIR/snip/. --captured may
// delete those files when the window closes, but never a user's own image.
bool isCaptureTemp(const QString &path)
{
    const QString runtimeDir =
        QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtimeDir.isEmpty())
        return false;
    const QString tempDir =
        QFileInfo(QDir(runtimeDir).filePath(QStringLiteral("snip"))).canonicalFilePath();
    const QString canonical = QFileInfo(path).canonicalFilePath();
    return !tempDir.isEmpty() && !canonical.isEmpty()
           && canonical.startsWith(tempDir + QLatin1Char('/'));
}

void removeCaptureTemp(const QString &path)
{
    if (isCaptureTemp(path))
        QFile::remove(path);
}

// Reads the --script op list: a JSON array of annotation operations.
bool loadScript(const QString &path, QJsonArray *ops, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = QStringLiteral("cannot read %1: %2").arg(path, file.errorString());
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        *error = QStringLiteral("%1 is not valid JSON: %2")
                     .arg(path, parseError.errorString());
        return false;
    }
    if (!document.isArray()) {
        *error = QStringLiteral("%1 must be a JSON array of operations").arg(path);
        return false;
    }
    *ops = document.array();
    return true;
}

// QML-facing actions that need process or file I/O, which QML cannot do.
class AppController : public QObject
{
    Q_OBJECT

public:
    explicit AppController(ImageDocument *document, QObject *parent = nullptr)
        : QObject(parent)
        , m_document(document)
    {
    }

    Q_INVOKABLE bool copyToClipboard()
    {
        QString error;
        if (!copyImageToClipboard(m_document->renderedImage(), &error)) {
            qWarning("snip: %s", qUtf8Printable(error));
            m_lastError = error;
            return false;
        }
        m_lastError.clear();
        return true;
    }

    Q_INVOKABLE bool saveImage(const QUrl &fileUrl)
    {
        const QString path = fileUrl.isLocalFile() ? fileUrl.toLocalFile()
                                                   : fileUrl.toString();
        if (path.isEmpty()) {
            m_lastError = QStringLiteral("no file selected");
            return false;
        }
        if (!m_document->renderedImage().save(path, "PNG")) {
            m_lastError = QStringLiteral("cannot write %1").arg(path);
            qWarning("snip: %s", qUtf8Printable(m_lastError));
            return false;
        }
        m_lastError.clear();
        return true;
    }

    Q_INVOKABLE QString lastError() const { return m_lastError; }

private:
    ImageDocument *m_document;
    QString m_lastError;
};

// --config-get / --config-set: headless access to the same Settings store.
int runConfigCommand(const Options &options)
{
    Settings settings;
    if (!options.configGet.isEmpty()) {
        if (!Settings::isKnownKey(options.configGet)) {
            reportError(QStringLiteral("snip: unknown setting ") + options.configGet);
            return 2;
        }
        QTextStream out(stdout);
        out << settings.value(options.configGet) << '\n';
        out.flush();
        return 0;
    }
    if (!Settings::isKnownKey(options.configSetKey)) {
        reportError(QStringLiteral("snip: unknown setting ") + options.configSetKey);
        return 2;
    }
    if (!settings.setValue(options.configSetKey, options.configSetValue)) {
        reportError(QStringLiteral("snip: invalid value for ")
                    + options.configSetKey + QStringLiteral(": ")
                    + options.configSetValue);
        return 2;
    }
    return 0;
}

} // namespace

// SNIP_DEBUG_WHEEL=1 logs every wheel event the application receives, to
// tell a compositor/Qt delivery problem from a QML handling one. Qt logs to
// the journal unless QT_FORCE_STDERR_LOGGING=1.
class WheelLogger : public QObject
{
public:
    using QObject::QObject;
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Wheel && watched->isWindowType()) {
            auto *wheel = static_cast<QWheelEvent *>(event);
            qInfo().noquote()
                << "snip: wheel" << watched->metaObject()->className()
                << "angle" << wheel->angleDelta() << "pixel" << wheel->pixelDelta()
                << "phase" << int(wheel->phase()) << "mods" << int(wheel->modifiers())
                << "source" << int(wheel->source())
                << "device" << wheel->device()->name() << int(wheel->device()->type())
                << "pointer" << int(wheel->pointingDevice()->pointerType()) << "pos" << wheel->position();
        }
        return false;
    }
};

int main(int argc, char *argv[])
{
    QStringList args;
    args.reserve(argc);
    for (int i = 0; i < argc; ++i)
        args.append(QString::fromLocal8Bit(argv[i]));

    Options options;
    if (!parseOptions(args, &options)) {
        printUsage();
        return options.errorExitCode;
    }
    if (options.help) {
        printUsage();
        return 0;
    }

    if (!options.configGet.isEmpty() || options.configSet) {
        // No window and no Wayland connection: this branch must work headless.
        QCoreApplication app(argc, argv);
        QCoreApplication::setApplicationName(QStringLiteral("snip"));
        return runConfigCommand(options);
    }

    if (options.dump || options.ocr) {
        // Both modes have to work with no display and no GPU.
        qputenv("QT_QPA_PLATFORM", "offscreen");
        if (options.dump) {
            // Dumps are a 1x test hook: keep the PNG 1280x800 whatever
            // QT_SCALE_FACTOR the caller has set.
            qputenv("QT_SCALE_FACTOR", "1");
            QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
        }
    }

    QGuiApplication app(argc, argv);
    WheelLogger wheelLogger;
    if (qEnvironmentVariableIntValue("SNIP_DEBUG_WHEEL") != 0)
        app.installEventFilter(&wheelLogger);
    QGuiApplication::setApplicationName(QStringLiteral("snip"));
    QGuiApplication::setDesktopFileName(QStringLiteral("snip"));

    Settings settings;

    if (options.ocr) {
        const QString path = QFileInfo(options.inputFile).absoluteFilePath();
        const QImage image(path);
        if (image.isNull()) {
            reportError(QStringLiteral("snip: not a readable image: ") + options.inputFile);
            return 4;
        }

        QRect region;
        if (!options.ocrRegion.isEmpty()) {
            if (!parseOcrRegion(options.ocrRegion, &region)) {
                reportError(QStringLiteral(
                    "snip: --ocr-region needs X,Y,W,H with a positive width and height"));
                return 2;
            }
            if (!region.intersects(image.rect())) {
                reportError(QStringLiteral("snip: --ocr-region is outside the image"));
                return 2;
            }
            region = region.intersected(image.rect());
        }

        const OcrResult result = OcrEngine().recognize(image, region);
        if (result.error == OcrResult::Error::EngineMissing) {
            reportError(result.errorString);
            return 3;
        }
        if (!result.ok()) {
            reportError(QStringLiteral("snip: OCR failed: ") + result.errorString);
            return 1;
        }

        QTextStream out(stdout);
        if (options.ocrBoxes) {
            for (const OcrWord &word : result.words) {
                out << qRound(word.box.x()) << '\t' << qRound(word.box.y()) << '\t'
                    << qRound(word.box.width()) << '\t' << qRound(word.box.height())
                    << '\t' << QString::number(word.confidence, 'f', 1) << '\t'
                    << word.text << '\n';
            }
        } else {
            out << result.text;
            if (!result.text.isEmpty())
                out << '\n';
        }
        out.flush();
        return 0;
    }

    QString inputPath;
    QImage image;
    if (!options.inputFile.isEmpty()) {
        inputPath = QFileInfo(options.inputFile).absoluteFilePath();
        if (!QFileInfo::exists(inputPath)) {
            qCritical().noquote() << "snip: no such file:" << options.inputFile;
            if (options.captured)
                removeCaptureTemp(inputPath);
            return 1;
        }
        image = QImage(inputPath);
        if (image.isNull()) {
            qCritical().noquote()
                << "snip: not a readable image:" << options.inputFile;
            if (options.captured)
                removeCaptureTemp(inputPath);
            return 1;
        }
    } else {
        image = imageFromClipboard();
        if (image.isNull())
            return 2;
    }

    // A capture owns its temp file: drop it when the window closes.
    if (options.captured) {
        QObject::connect(&app, &QCoreApplication::aboutToQuit, &app,
                         [inputPath]() { removeCaptureTemp(inputPath); });
    }

    // --ocr-panel only fills the panel; the region is still validated here
    // because it depends on the loaded image.
    QRect panelRegion;
    if (!options.ocrPanelRegion.isEmpty()) {
        if (!parseOcrRegion(options.ocrPanelRegion, &panelRegion)
            || !panelRegion.intersects(image.rect())) {
            reportError(QStringLiteral("snip: --ocr-panel needs X,Y,W,H inside the image"));
            if (options.captured)
                removeCaptureTemp(inputPath);
            return 2;
        }
        panelRegion = panelRegion.intersected(image.rect());
        if (panelRegion.width() < 2 || panelRegion.height() < 2) {
            reportError(QStringLiteral("snip: --ocr-panel region is too small"));
            if (options.captured)
                removeCaptureTemp(inputPath);
            return 2;
        }
    }

    ImageDocument document;
    document.setImage(image);
    document.setHistoryBudget(settings.historyMaxBytes());

    if (!options.scriptFile.isEmpty()) {
        QJsonArray ops;
        QString error;
        document.setDefaults(QColor(settings.penColor()), settings.penWidth(),
                             QColor(settings.highlightColor()),
                             settings.highlightWidth(),
                             settings.highlightOpacity(), settings.blurMode(),
                             settings.blurStrength());
        if (!loadScript(options.scriptFile, &ops, &error)
            || !document.applyScript(ops, &error)) {
            reportError(QStringLiteral("snip: ") + error);
            if (options.captured)
                removeCaptureTemp(inputPath);
            return 1;
        }
    }

    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("doc"),
                            new ImageDocumentProvider(&document));
    AppController controller(&document);
    OcrController ocr(&document);
    // In --ocr-panel mode --ocr-boxes becomes the overlay toggle, so headless
    // dumps can show the boxes too.
    ocr.setShowBoxes(options.ocrBoxes);
    engine.rootContext()->setContextProperty(QStringLiteral("document"), &document);
    engine.rootContext()->setContextProperty(QStringLiteral("app"), &controller);
    engine.rootContext()->setContextProperty(QStringLiteral("settings"), &settings);
    engine.rootContext()->setContextProperty(QStringLiteral("ocr"), &ocr);

    engine.loadFromModule("Snip", "Main");
    if (engine.rootObjects().isEmpty()) {
        qCritical("snip: could not create the window");
        if (options.captured)
            removeCaptureTemp(inputPath);
        return 1;
    }
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    if (!window) {
        qCritical("snip: root object is not a window");
        if (options.captured)
            removeCaptureTemp(inputPath);
        return 1;
    }
    window->setTitle(WindowGeometry::windowTitle(inputPath, image.size()));

    const QSize imageSize = image.size();
    QScreen *targetScreen = options.hasOrigin
                                ? screenForOrigin(QPoint(options.originX, options.originY))
                                : nullptr;
    QSize windowSize = window->size();
    if (!options.dump) {
        QScreen *screen = targetScreen;
        if (!screen)
            screen = window->screen() ? window->screen()
                                      : QGuiApplication::primaryScreen();
        if (screen) {
            windowSize = WindowGeometry::windowSizeForImage(
                imageSize, screen->availableGeometry().size());
            window->resize(windowSize);
        }
    }

    if (options.showSettings)
        window->setProperty("settingsOpen", true);

    if (options.dump) {
        window->resize(1280, 800);
        window->show();
        // The view is applied once the canvas has its real size: before the
        // window is laid out the fit scale and the pan limits are meaningless.
        // No frame is grabbed until then (viewApplied).
        bool viewApplied = true;
        if (options.dumpZoom > 0 || options.dumpCenterSet) {
            QObject *canvas = window->findChild<QObject *>(QStringLiteral("canvas"));
            if (!canvas) {
                qCritical("snip: canvas not found");
                return 1;
            }
            viewApplied = false;
            auto applyView = [&, canvas]() {
                if (viewApplied || canvas->property("width").toDouble() <= 0
                    || canvas->property("height").toDouble() <= 0)
                    return;
                viewApplied = true;
                const double zoom = options.dumpZoom > 0
                    ? options.dumpZoom : canvas->property("fitScale").toDouble();
                const double cx = options.dumpCenterSet
                    ? options.dumpCenterX : image.width() / 2.0;
                const double cy = options.dumpCenterSet
                    ? options.dumpCenterY : image.height() / 2.0;
                QMetaObject::invokeMethod(canvas, "setView", Q_ARG(QVariant, zoom),
                                          Q_ARG(QVariant, cx), Q_ARG(QVariant, cy));
            };
            auto *canvasItem = qobject_cast<QQuickItem *>(canvas);
            QObject::connect(canvasItem, &QQuickItem::widthChanged, window, applyView);
            QObject::connect(canvasItem, &QQuickItem::heightChanged, window, applyView);
            applyView();
        }

        bool saved = false;
        int exitCode = 1;
        auto writeFrame = [&]() {
            if (saved)
                return;
            saved = true;
            QImage frame = window->grabWindow();
            if (frame.isNull()) {
                qCritical("snip: could not grab the window content");
                return;
            }
            frame.setDevicePixelRatio(1);
            const QString path = QFileInfo(options.dumpFile).absoluteFilePath();
            if (!frame.save(path, "PNG")) {
                qCritical().noquote() << "snip: cannot write" << path;
                return;
            }
            exitCode = 0;
        };

        // Render at least one frame before grabbing: the image provider is
        // asked for its image when the scene graph is built. With --ocr-panel
        // the panel is only complete once OCR has finished, so the grab waits
        // for that result and then lets the updated frame render.
        if (panelRegion.isEmpty()) {
            QObject::connect(window, &QQuickWindow::frameSwapped, window,
                             [&]() {
                                 if (!viewApplied)
                                     return;
                                 writeFrame();
                                 app.quit();
                             });
            QTimer::singleShot(3000, &app, [&]() {
                qWarning("snip: timed out waiting for the first frame");
                writeFrame();
                app.quit();
            });
        } else {
            QObject::connect(&ocr, &OcrController::finished, window, [&]() {
                QTimer::singleShot(250, &app, [&]() {
                    writeFrame();
                    app.quit();
                });
            });
            QTimer::singleShot(10000, &app, [&]() {
                qWarning("snip: timed out waiting for the OCR panel");
                writeFrame();
                app.quit();
            });
            ocr.recognizeRegion(panelRegion.x(), panelRegion.y(),
                                panelRegion.width(), panelRegion.height());
        }

        app.exec();
        return exitCode;
    }

    if (!panelRegion.isEmpty())
        ocr.recognizeRegion(panelRegion.x(), panelRegion.y(),
                            panelRegion.width(), panelRegion.height());

    window->show();

    if (targetScreen && !qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE")) {
        auto *placement =
            new HyprlandPlacement(targetScreen->name(), windowSize, window);
        placement->start();
    }

    // Only a fresh capture has side effects. Opening an existing image with
    // `snip file.png` must not touch the clipboard or write anything.
    if (options.captured) {
        // Keep the SUPER+P workflow: the screenshot stays on the clipboard.
        QString clipboardError;
        if (!copyImageToClipboard(image, &clipboardError))
            qWarning("snip: %s", qUtf8Printable(clipboardError));

        // Every capture is kept on disk as well (unless autosave is off).
        const QString autosaved = autosaveCapture(image, settings);
        if (!autosaved.isEmpty())
            qInfo().noquote() << "snip: autosaved" << autosaved;
    }

    return app.exec();
}

#include "main.moc"
