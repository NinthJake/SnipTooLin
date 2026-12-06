#pragma once

#include <QObject>
#include <QSettings>
#include <QString>
#include <QStringList>

// Editor settings, persisted in ~/.config/snip/snip.ini (QSettings, INI).
//
// QML edits the properties; every write is synced immediately so the next
// capture sees it without a restart. --config-get / --config-set use the same
// keys through value()/setValue() (see README, "Settings").
class Settings : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool autosave READ autosave WRITE setAutosave NOTIFY autosaveChanged)
    Q_PROPERTY(QString saveDirectory READ saveDirectory WRITE setSaveDirectory
                   NOTIFY saveDirectoryChanged)
    Q_PROPERTY(QString penColor READ penColor WRITE setPenColor NOTIFY penColorChanged)
    Q_PROPERTY(int penWidth READ penWidth WRITE setPenWidth NOTIFY penWidthChanged)
    Q_PROPERTY(QString highlightColor READ highlightColor WRITE setHighlightColor
                   NOTIFY highlightColorChanged)
    Q_PROPERTY(int highlightWidth READ highlightWidth WRITE setHighlightWidth
                   NOTIFY highlightWidthChanged)
    Q_PROPERTY(double highlightOpacity READ highlightOpacity
                   WRITE setHighlightOpacity NOTIFY highlightOpacityChanged)
    Q_PROPERTY(QString blurMode READ blurMode WRITE setBlurMode NOTIFY blurModeChanged)
    Q_PROPERTY(int blurStrength READ blurStrength WRITE setBlurStrength
                   NOTIFY blurStrengthChanged)
    Q_PROPERTY(qint64 historyMaxBytes READ historyMaxBytes WRITE setHistoryMaxBytes
                   NOTIFY historyMaxBytesChanged)

public:
    explicit Settings(QObject *parent = nullptr);

    static QString configFilePath();

    // --- CLI support --------------------------------------------------------
    // Keys are "<group>/<key>"; only these are accepted.
    static QStringList knownKeys();
    static bool isKnownKey(const QString &key);
    // Canonical text for --config-get: true/false for bool, decimal for int.
    QString value(const QString &key) const;
    // Parses and stores one text value for --config-set; false if invalid.
    bool setValue(const QString &key, const QString &text);

    static constexpr int minBrushWidth = 1;
    static constexpr int maxBrushWidth = 64;
    static constexpr int minBlurStrength = 1;
    static constexpr int maxBlurStrength = 64;
    // Highlighter multiply strength: how much of the colour replaces the
    // pixels underneath.
    static constexpr double minHighlightOpacity = 0.2;
    static constexpr double maxHighlightOpacity = 0.9;
    static constexpr double defaultHighlightOpacity = 0.75;
    // Undo history budget: drop oldest snapshots past this many bytes.
    static constexpr qint64 minHistoryMaxBytes = 64LL * 1024 * 1024;
    static constexpr qint64 defaultHistoryMaxBytes = 512LL * 1024 * 1024;

    static QString defaultSaveDirectory();

    bool autosave() const { return m_autosave; }
    QString saveDirectory() const { return m_saveDirectory; }
    QString penColor() const { return m_penColor; }
    int penWidth() const { return m_penWidth; }
    QString highlightColor() const { return m_highlightColor; }
    int highlightWidth() const { return m_highlightWidth; }
    double highlightOpacity() const { return m_highlightOpacity; }
    QString blurMode() const { return m_blurMode; }
    int blurStrength() const { return m_blurStrength; }
    qint64 historyMaxBytes() const { return m_historyMaxBytes; }

    void setAutosave(bool autosave);
    void setSaveDirectory(const QString &directory);
    void setPenColor(const QString &color);
    void setPenWidth(int width);
    void setHighlightColor(const QString &color);
    void setHighlightWidth(int width);
    void setHighlightOpacity(double opacity);
    void setBlurMode(const QString &mode);
    void setBlurStrength(int strength);
    void setHistoryMaxBytes(qint64 bytes);

signals:
    void autosaveChanged();
    void saveDirectoryChanged();
    void penColorChanged();
    void penWidthChanged();
    void highlightColorChanged();
    void highlightWidthChanged();
    void highlightOpacityChanged();
    void blurModeChanged();
    void blurStrengthChanged();
    void historyMaxBytesChanged();

private:
    void store(const QString &key, const QVariant &value);

    QSettings m_store;
    bool m_autosave = true;
    QString m_saveDirectory;
    QString m_penColor;
    int m_penWidth = 4;
    QString m_highlightColor;
    int m_highlightWidth = 18;
    double m_highlightOpacity = defaultHighlightOpacity;
    QString m_blurMode;
    int m_blurStrength = 12;
    qint64 m_historyMaxBytes = defaultHistoryMaxBytes;
};
