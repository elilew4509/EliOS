// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QQuickImageProvider>

// image://icon/NAME        an app's icon by theme name or absolute path
class IconProvider : public QQuickImageProvider {
public:
    IconProvider() : QQuickImageProvider(QQuickImageProvider::Pixmap) {}
    QPixmap requestPixmap(const QString &id, QSize *size, const QSize &requested) override;
};

// image://glyph/NAME/RRGGBB  one of the shell's own line symbols in a colour
class GlyphProvider : public QQuickImageProvider {
public:
    GlyphProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &requested) override;
};
