// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QQuickImageProvider>

// A picture in dots of one colour, as an old screen would show it.
QImage inDots(const QImage &picture, const QColor &ink);
// A page as that screen would show it: the paper becomes the ground, and black the ink.
QImage asPage(const QImage &picture, const QColor &ground, const QColor &ink);

// image://icon/RRGGBB/NAME  an app's icon by theme name or absolute path, in dots
class IconProvider : public QQuickImageProvider {
public:
    IconProvider() : QQuickImageProvider(QQuickImageProvider::Pixmap) {}
    QPixmap requestPixmap(const QString &id, QSize *size, const QSize &requested) override;
};

// image://glyph/NAME/RRGGBB  one of the shell's own line symbols in a colour, in dots; tile-NAME is a pattern
class GlyphProvider : public QQuickImageProvider {
public:
    GlyphProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &requested) override;
};
