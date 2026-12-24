// SPDX-License-Identifier: GPL-2.0-or-later
#include "images.h"
#include <QFile>
#include <QIcon>
#include <QImageReader>
#include <QPainter>
#include <QSvgRenderer>

QPixmap IconProvider::requestPixmap(const QString &id, QSize *size, const QSize &requested)
{
    const QSize want = requested.isValid() && !requested.isEmpty() ? requested : QSize(128, 128);
    QPixmap out;
    if (id.startsWith('/')) {
        QImageReader reader(id);
        reader.setScaledSize(reader.size().isValid() ? reader.size().scaled(want, Qt::KeepAspectRatio) : want);
        out = QPixmap::fromImageReader(&reader);
    } else if (QIcon::hasThemeIcon(id)) {
        out = QIcon::fromTheme(id).pixmap(want, 1.0);
    }
    if (size)
        *size = out.size();
    return out; // null when there is none: the tile then shows the app's initial
}

QImage GlyphProvider::requestImage(const QString &id, QSize *size, const QSize &requested)
{
    const QSize want = requested.isValid() && !requested.isEmpty() ? requested : QSize(48, 48);
    QFile f(":/glyphs/" + id.section('/', 0, 0) + ".svg");
    QImage out(want, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    if (f.open(QIODevice::ReadOnly)) {
        QByteArray svg = f.readAll();
        svg.replace("currentColor", '#' + id.section('/', 1, 1).toUtf8());
        QSvgRenderer renderer(svg);
        QPainter p(&out);
        renderer.render(&p);
    }
    if (size)
        *size = want;
    return out;
}
