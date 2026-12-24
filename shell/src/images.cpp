// SPDX-License-Identifier: GPL-2.0-or-later
#include "images.h"
#include "look.h"
#include <QFile>
#include <QIcon>
#include <QImageReader>
#include <QPainter>
#include <QSvgRenderer>
#include <vector>

QImage inDots(const QImage &picture, const QColor &ink)
{
    constexpr int DOT = 2; // screen pixels, as in the font
    const QImage in = picture.scaled(picture.size() / DOT, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_ARGB32);
    const int w = in.width(), h = in.height();
    QImage dots(in.size(), QImage::Format_ARGB32_Premultiplied);
    dots.fill(Qt::transparent);
    // Its darkest part becomes empty and its lightest full, or with dark ink the other way round.
    float low = 255, high = 0;
    std::vector<float> grey(size_t(w * h));
    const bool dark = qGray(ink.rgb()) < 100;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const QRgb p = reinterpret_cast<const QRgb *>(in.constScanLine(y))[x];
            float &g = grey[size_t(y * w + x)];
            g = float(dark ? 255 - qGray(p) : qGray(p));
            if (qAlpha(p) > 127) {
                low = std::min(low, g);
                high = std::max(high, g);
            } else {
                g = -1;
            }
        }
    for (float &g : grey)
        if (g >= 0)
            g = high - low < 24 ? 200 : 20 + (g - low) * 235 / (high - low);
    // Atkinson's way: a dot or none, and three quarters of the error to the neighbours.
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const float g = grey[size_t(y * w + x)];
            if (g < 0)
                continue;
            const bool on = g > 127;
            if (on)
                reinterpret_cast<QRgb *>(dots.scanLine(y))[x] = ink.rgb();
            const float error = (g - (on ? 255 : 0)) / 8;
            for (const auto &[dx, dy] : {std::pair{1, 0}, {2, 0}, {-1, 1}, {0, 1}, {1, 1}, {0, 2}})
                if (x + dx >= 0 && x + dx < w && y + dy < h)
                    if (float &n = grey[size_t((y + dy) * w + x + dx)]; n >= 0)
                        n = std::max(0.f, n + error);
        }
    return dots.scaled(in.size() * DOT, Qt::IgnoreAspectRatio, Qt::FastTransformation);
}

QImage asPage(const QImage &picture, const QColor &ground, const QColor &ink)
{
    QRgb by[256];
    for (int i = 0; i < 256; i++)
        by[i] = Look::mix(ink, ground, i / 255.0).rgb();
    QImage out = picture.convertToFormat(QImage::Format_RGB32);
    for (int y = 0; y < out.height(); y++) {
        auto *line = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < out.width(); x++)
            line[x] = by[qGray(line[x])];
    }
    return out;
}

QPixmap IconProvider::requestPixmap(const QString &request, QSize *size, const QSize &requested)
{
    const QSize want = requested.isValid() && !requested.isEmpty() ? requested : QSize(128, 128);
    const QString id = request.section('/', 1);
    QPixmap out;
    if (id.startsWith('/')) {
        QImageReader reader(id);
        reader.setScaledSize(reader.size().isValid() ? reader.size().scaled(want, Qt::KeepAspectRatio) : want);
        out = QPixmap::fromImageReader(&reader);
    } else if (QIcon::hasThemeIcon(id)) {
        out = QIcon::fromTheme(id).pixmap(want, 1.0);
    }
    if (!out.isNull())
        out = QPixmap::fromImage(inDots(out.toImage(), QColor('#' + request.section('/', 0, 0))));
    if (size)
        *size = out.size();
    return out; // null when there is none: the tile then shows the app's initial
}

QImage GlyphProvider::requestImage(const QString &id, QSize *size, const QSize &requested)
{
    QFile f(":/glyphs/" + id.section('/', 0, 0) + ".svg");
    QSvgRenderer renderer(f.open(QIODevice::ReadOnly) ? f.readAll().replace("currentColor", "#000000") : QByteArray());
    // Tiles are drawn as large as they are, twice; symbols as large as asked for, on a grid of dots.
    const bool tile = id.startsWith("tile-");
    const QSize want = tile ? renderer.defaultSize() * 2 : requested.isValid() && !requested.isEmpty() ? requested : QSize(48, 48);
    const int dot = tile ? 2 : std::max(2, qRound(want.width() / 48.0) * 2);
    const QSize grid = want / dot;
    constexpr int FINE = 4; // how much of a dot the line covers decides whether it is there
    QImage fine(grid * FINE, QImage::Format_ARGB32_Premultiplied);
    fine.fill(Qt::transparent);
    {
        QPainter p(&fine);
        renderer.render(&p);
    }
    QImage dots(grid, QImage::Format_ARGB32_Premultiplied);
    dots.fill(Qt::transparent);
    const QRgb ink = QColor('#' + id.section('/', 1, 1)).rgb();
    for (int y = 0; y < grid.height(); y++)
        for (int x = 0; x < grid.width(); x++) {
            int covered = 0;
            for (int i = 0; i < FINE * FINE; i++)
                covered += qAlpha(fine.pixel(x * FINE + i % FINE, y * FINE + i / FINE));
            if (covered > 255 * FINE * FINE * 45 / 100)
                reinterpret_cast<QRgb *>(dots.scanLine(y))[x] = ink;
        }
    const QImage out = dots.scaled(grid * dot, Qt::IgnoreAspectRatio, Qt::FastTransformation);
    if (size)
        *size = out.size();
    return out;
}
