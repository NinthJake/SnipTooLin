#pragma once

#include <QSize>
#include <QString>
#include <QtGlobal>

// Window size and title rules, shared by main.cpp and the headless tests.
// The chrome numbers mirror qml/Main.qml: ToolBar 46 px, ToolOptions 40 px,
// ToolStrip 56 px, minimum window 640x420.
namespace WindowGeometry {

constexpr int kHeaderHeight = 46;
constexpr int kOptionsHeight = 40;
constexpr int kStripWidth = 56;
constexpr int kMargin = 16;
constexpr int kMinimumWidth = 640;
constexpr int kMinimumHeight = 420;

// Window size that shows `image` at no more than 1:1, fitted into `available`
// (an output's usable area) with the editor chrome and a margin. Small images
// get the minimum window, never smaller than the toolbar needs.
inline QSize windowSizeForImage(const QSize &image, const QSize &available)
{
    if (image.isEmpty() || available.isEmpty())
        return {};
    const int chromeWidth = kStripWidth + 2 * kMargin;
    const int chromeHeight = kHeaderHeight + kOptionsHeight + 2 * kMargin;
    const int fitWidth = qMax(1, available.width() - chromeWidth);
    const int fitHeight = qMax(1, available.height() - chromeHeight);
    const qreal scale = qMin(qreal(1),
                             qMin(qreal(fitWidth) / image.width(),
                                  qreal(fitHeight) / image.height()));
    QSize size(qRound(image.width() * scale) + chromeWidth,
               qRound(image.height() * scale) + chromeHeight);
    // Keep the window inside the output even when the output is tiny.
    const int minWidth = qMin(kMinimumWidth, available.width());
    const int minHeight = qMin(kMinimumHeight, available.height());
    size.setWidth(qBound(minWidth, size.width(), available.width()));
    size.setHeight(qBound(minHeight, size.height(), available.height()));
    return size;
}

// "snip — name (WxH)"; the clipboard case has no file name.
inline QString windowTitle(const QString &path, const QSize &image)
{
    const QString name = path.isEmpty() ? QStringLiteral("clipboard")
                                        : path.section(QLatin1Char('/'), -1);
    return QStringLiteral("snip \u2014 %1 (%2x%3)")
        .arg(name)
        .arg(image.width())
        .arg(image.height());
}

} // namespace WindowGeometry
