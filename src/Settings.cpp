#include "Settings.h"

#include <QColor>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QtMath>
#include <QUrl>
#include <QVariant>

#include <cstdio>

namespace {

constexpr auto kAutosaveKey = "save/autosave";
constexpr auto kSaveDirectoryKey = "save/directory";
constexpr auto kPenColorKey = "pen/color";
constexpr auto kPenWidthKey = "pen/width";
constexpr auto kHighlightColorKey = "highlight/color";
constexpr auto kHighlightWidthKey = "highlight/width";
constexpr auto kHighlightOpacityKey = "highlight/opacity";
constexpr auto kBlurModeKey = "blur/mode";
constexpr auto kBlurStrengthKey = "blur/strength";
constexpr auto kHistoryMaxBytesKey = "history/maxBytes";

constexpr auto kDefaultPenColor = "#ff453a";
constexpr auto kDefaultHighlightColor = "#ffd60a";

bool parseBool(const QString &text, bool *ok)
{
    const QString value = text.trimmed().toLower();
    if (value == QLatin1String("true") || value == QLatin1String("1")
        || value == QLatin1String("yes") || value == QLatin1String("on")) {
        *ok = true;
        return true;
    }
    if (value == QLatin1String("false") || value == QLatin1String("0")
        || value == QLatin1String("no") || value == QLatin1String("off")) {
        *ok = true;
        return false;
    }
    *ok = false;
    return false;
}

bool parseBoolValue(const QVariant &value, bool fallback)
{
    if (value.metaType().id() == QMetaType::Bool)
        return value.toBool();
    bool ok = false;
    const bool parsed = parseBool(value.toString(), &ok);
    return ok ? parsed : fallback;
}

int parseIntValue(const QVariant &value, int fallback, int minimum, int maximum)
{
    bool ok = false;
    const int number = value.toString().toInt(&ok);
    if (!ok || number < minimum || number > maximum)
        return fallback;
    return number;
}

qint64 parseByteValue(const QVariant &value, qint64 fallback, qint64 minimum)
{
    bool ok = false;
    const qint64 number = value.toString().trimmed().toLongLong(&ok);
    if (!ok || number < minimum)
        return fallback;
    return number;
}

double parseDoubleValue(const QVariant &value, double fallback, double minimum,
                        double maximum)
{
    bool ok = false;
    const double number = value.toString().trimmed().toDouble(&ok);
    if (!ok || number < minimum || number > maximum)
        return fallback;
    return number;
}

QString colorValue(const QVariant &value, const char *fallback)
{
    const QColor color(value.toString());
    return color.isValid() ? color.name(QColor::HexRgb) : QString::fromLatin1(fallback);
}

QString normalizeDirectory(const QString &text)
{
    QString path = text.trimmed();
    if (path.startsWith(QLatin1String("file:")))
        path = QUrl(path).toLocalFile();
    if (path == QLatin1String("~"))
        path = QDir::homePath();
    else if (path.startsWith(QLatin1String("~/")))
        path = QDir::homePath() + path.mid(1);
    return path;
}

bool isBlurMode(const QString &mode)
{
    return mode == QLatin1String("blur") || mode == QLatin1String("scramble");
}

// Warnings go straight to stderr: Qt sends its log to journald on this system
// when stderr is a pipe, and a corrupt config is worth seeing in the terminal.
void logWarning(const QString &message)
{
    const QByteArray bytes = message.toLocal8Bit();
    fwrite(bytes.constData(), 1, size_t(bytes.size()), stderr);
    fputc('\n', stderr);
    fflush(stderr);
}

// QSettings is lenient: it silently ignores lines it cannot parse. Detect a
// file that is not INI at all so the app can say so and keep using defaults.
bool iniLooksBroken(const QString &path)
{
    QFile file(path);
    if (!file.exists())
        return false;
    if (!file.open(QIODevice::ReadOnly))
        return true;
    const QByteArray data = file.readAll();
    if (data.contains('\0'))
        return true;
    const QString text = QString::fromUtf8(data);
    if (text.contains(QChar::ReplacementCharacter))
        return true;
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char('#'))
            || trimmed.startsWith(QLatin1Char(';')))
            continue;
        if (trimmed.startsWith(QLatin1Char('['))) {
            if (!trimmed.endsWith(QLatin1Char(']')))
                return true;
            continue;
        }
        if (!trimmed.contains(QLatin1Char('=')))
            return true;
    }
    return false;
}

} // namespace

Settings::Settings(QObject *parent)
    : QObject(parent)
    , m_store(configFilePath(), QSettings::IniFormat)
{
    // Read everything once; this also makes QSettings parse the file, so a
    // broken INI shows up in status(). Nothing is written from the constructor.
    const auto read = [this](const char *key, const QVariant &fallback) {
        return m_store.value(QString::fromLatin1(key), fallback);
    };

    m_autosave = parseBoolValue(read(kAutosaveKey, true), true);
    m_saveDirectory = normalizeDirectory(
        read(kSaveDirectoryKey, defaultSaveDirectory()).toString());
    if (m_saveDirectory.isEmpty())
        m_saveDirectory = defaultSaveDirectory();
    m_penColor = colorValue(read(kPenColorKey, kDefaultPenColor), kDefaultPenColor);
    m_penWidth = parseIntValue(read(kPenWidthKey, 4), 4, minBrushWidth, maxBrushWidth);
    m_highlightColor = colorValue(read(kHighlightColorKey, kDefaultHighlightColor),
                                  kDefaultHighlightColor);
    m_highlightWidth = parseIntValue(read(kHighlightWidthKey, 18), 18,
                                     minBrushWidth, maxBrushWidth);
    m_highlightOpacity = parseDoubleValue(read(kHighlightOpacityKey, defaultHighlightOpacity),
                                          defaultHighlightOpacity,
                                          minHighlightOpacity, maxHighlightOpacity);
    m_blurMode = read(kBlurModeKey, QStringLiteral("scramble")).toString().trimmed().toLower();
    if (!isBlurMode(m_blurMode))
        m_blurMode = QStringLiteral("scramble");
    m_blurStrength = parseIntValue(read(kBlurStrengthKey, 12), 12,
                                   minBlurStrength, maxBlurStrength);
    m_historyMaxBytes = parseByteValue(read(kHistoryMaxBytesKey, defaultHistoryMaxBytes),
                                       defaultHistoryMaxBytes, minHistoryMaxBytes);

    if (iniLooksBroken(configFilePath())) {
        logWarning(QStringLiteral("snip: %1 is not a readable INI file; "
                                  "using defaults and leaving it untouched")
                       .arg(configFilePath()));
    } else if (m_store.status() == QSettings::FormatError) {
        logWarning(QStringLiteral("snip: %1 is not valid INI; "
                                  "using defaults and leaving it untouched")
                       .arg(configFilePath()));
    } else if (m_store.status() == QSettings::AccessError) {
        logWarning(QStringLiteral("snip: cannot read %1 - using defaults")
                       .arg(configFilePath()));
    }
}

QString Settings::configFilePath()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
           + QStringLiteral("/snip/snip.ini");
}

QString Settings::defaultSaveDirectory()
{
    QString pictures = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (pictures.isEmpty())
        pictures = QDir::homePath() + QStringLiteral("/Pictures");
    return pictures + QStringLiteral("/Screenshots");
}

QStringList Settings::knownKeys()
{
    return {
        QString::fromLatin1(kAutosaveKey),      QString::fromLatin1(kSaveDirectoryKey),
        QString::fromLatin1(kPenColorKey),      QString::fromLatin1(kPenWidthKey),
        QString::fromLatin1(kHighlightColorKey), QString::fromLatin1(kHighlightWidthKey),
        QString::fromLatin1(kHighlightOpacityKey),
        QString::fromLatin1(kBlurModeKey),      QString::fromLatin1(kBlurStrengthKey),
        QString::fromLatin1(kHistoryMaxBytesKey),
    };
}

bool Settings::isKnownKey(const QString &key)
{
    return knownKeys().contains(key);
}

QString Settings::value(const QString &key) const
{
    if (key == QLatin1String(kAutosaveKey))
        return m_autosave ? QStringLiteral("true") : QStringLiteral("false");
    if (key == QLatin1String(kSaveDirectoryKey))
        return m_saveDirectory;
    if (key == QLatin1String(kPenColorKey))
        return m_penColor;
    if (key == QLatin1String(kPenWidthKey))
        return QString::number(m_penWidth);
    if (key == QLatin1String(kHighlightColorKey))
        return m_highlightColor;
    if (key == QLatin1String(kHighlightWidthKey))
        return QString::number(m_highlightWidth);
    if (key == QLatin1String(kHighlightOpacityKey))
        return QString::number(m_highlightOpacity, 'g', 3);
    if (key == QLatin1String(kBlurModeKey))
        return m_blurMode;
    if (key == QLatin1String(kBlurStrengthKey))
        return QString::number(m_blurStrength);
    if (key == QLatin1String(kHistoryMaxBytesKey))
        return QString::number(m_historyMaxBytes);
    return {};
}

bool Settings::setValue(const QString &key, const QString &text)
{
    if (!isKnownKey(key))
        return false;
    if (key == QLatin1String(kAutosaveKey)) {
        bool ok = false;
        const bool enabled = parseBool(text, &ok);
        if (!ok)
            return false;
        setAutosave(enabled);
        return true;
    }
    if (key == QLatin1String(kSaveDirectoryKey)) {
        const QString directory = normalizeDirectory(text);
        if (directory.isEmpty())
            return false;
        setSaveDirectory(directory);
        return true;
    }
    if (key == QLatin1String(kPenColorKey) || key == QLatin1String(kHighlightColorKey)) {
        const QColor color(text);
        if (!color.isValid())
            return false;
        if (key == QLatin1String(kPenColorKey))
            setPenColor(color.name(QColor::HexRgb));
        else
            setHighlightColor(color.name(QColor::HexRgb));
        return true;
    }
    if (key == QLatin1String(kPenWidthKey) || key == QLatin1String(kHighlightWidthKey)
        || key == QLatin1String(kBlurStrengthKey)) {
        bool ok = false;
        const int number = text.trimmed().toInt(&ok);
        if (!ok)
            return false;
        if (key == QLatin1String(kPenWidthKey) && number >= minBrushWidth
            && number <= maxBrushWidth)
            setPenWidth(number);
        else if (key == QLatin1String(kHighlightWidthKey) && number >= minBrushWidth
                 && number <= maxBrushWidth)
            setHighlightWidth(number);
        else if (key == QLatin1String(kBlurStrengthKey) && number >= minBlurStrength
                 && number <= maxBlurStrength)
            setBlurStrength(number);
        else
            return false;
        return true;
    }
    if (key == QLatin1String(kBlurModeKey)) {
        const QString mode = text.trimmed().toLower();
        if (!isBlurMode(mode))
            return false;
        setBlurMode(mode);
        return true;
    }
    if (key == QLatin1String(kHighlightOpacityKey)) {
        bool ok = false;
        const double opacity = text.trimmed().toDouble(&ok);
        if (!ok || opacity < minHighlightOpacity || opacity > maxHighlightOpacity)
            return false;
        setHighlightOpacity(opacity);
        return true;
    }
    if (key == QLatin1String(kHistoryMaxBytesKey)) {
        bool ok = false;
        const qint64 bytes = text.trimmed().toLongLong(&ok);
        if (!ok || bytes < minHistoryMaxBytes)
            return false;
        setHistoryMaxBytes(bytes);
        return true;
    }
    return false;
}

void Settings::store(const QString &key, const QVariant &value)
{
    m_store.setValue(key, value);
    m_store.sync();
    if (m_store.status() != QSettings::NoError)
        qWarning().noquote() << "snip: cannot write" << configFilePath();
}

void Settings::setAutosave(bool autosave)
{
    if (m_autosave == autosave)
        return;
    m_autosave = autosave;
    store(QString::fromLatin1(kAutosaveKey), autosave);
    emit autosaveChanged();
}

void Settings::setSaveDirectory(const QString &directory)
{
    const QString normalized = normalizeDirectory(directory);
    if (normalized.isEmpty() || m_saveDirectory == normalized)
        return;
    m_saveDirectory = normalized;
    store(QString::fromLatin1(kSaveDirectoryKey), m_saveDirectory);
    emit saveDirectoryChanged();
}

void Settings::setPenColor(const QString &color)
{
    const QColor parsed(color);
    if (!parsed.isValid())
        return;
    const QString normalized = parsed.name(QColor::HexRgb);
    if (m_penColor == normalized)
        return;
    m_penColor = normalized;
    store(QString::fromLatin1(kPenColorKey), m_penColor);
    emit penColorChanged();
}

void Settings::setPenWidth(int width)
{
    const int clamped = qBound(minBrushWidth, width, maxBrushWidth);
    if (m_penWidth == clamped)
        return;
    m_penWidth = clamped;
    store(QString::fromLatin1(kPenWidthKey), m_penWidth);
    emit penWidthChanged();
}

void Settings::setHighlightColor(const QString &color)
{
    const QColor parsed(color);
    if (!parsed.isValid())
        return;
    const QString normalized = parsed.name(QColor::HexRgb);
    if (m_highlightColor == normalized)
        return;
    m_highlightColor = normalized;
    store(QString::fromLatin1(kHighlightColorKey), m_highlightColor);
    emit highlightColorChanged();
}

void Settings::setHighlightOpacity(double opacity)
{
    const double clamped = qBound(minHighlightOpacity, opacity, maxHighlightOpacity);
    if (qFuzzyCompare(m_highlightOpacity, clamped))
        return;
    m_highlightOpacity = clamped;
    store(QString::fromLatin1(kHighlightOpacityKey), m_highlightOpacity);
    emit highlightOpacityChanged();
}

void Settings::setHighlightWidth(int width)
{
    const int clamped = qBound(minBrushWidth, width, maxBrushWidth);
    if (m_highlightWidth == clamped)
        return;
    m_highlightWidth = clamped;
    store(QString::fromLatin1(kHighlightWidthKey), m_highlightWidth);
    emit highlightWidthChanged();
}

void Settings::setBlurMode(const QString &mode)
{
    const QString normalized = mode.trimmed().toLower();
    if (!isBlurMode(normalized) || m_blurMode == normalized)
        return;
    m_blurMode = normalized;
    store(QString::fromLatin1(kBlurModeKey), m_blurMode);
    emit blurModeChanged();
}

void Settings::setHistoryMaxBytes(qint64 bytes)
{
    if (bytes < minHistoryMaxBytes || m_historyMaxBytes == bytes)
        return;
    m_historyMaxBytes = bytes;
    store(QString::fromLatin1(kHistoryMaxBytesKey), bytes);
    emit historyMaxBytesChanged();
}

void Settings::setBlurStrength(int strength)
{
    const int clamped = qBound(minBlurStrength, strength, maxBlurStrength);
    if (m_blurStrength == clamped)
        return;
    m_blurStrength = clamped;
    store(QString::fromLatin1(kBlurStrengthKey), m_blurStrength);
    emit blurStrengthChanged();
}
