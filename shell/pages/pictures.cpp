// SPDX-License-Identifier: GPL-2.0-or-later
// Decodes pictures for Pictures and Music. They come from strangers, so this runs in a sandbox (shell/src/helper.h): no network, no files.
// Requests come with an open file each; the answer is the picture's size, 0 0 for none, and its pixels.
#include "../src/pictures.h"
#include <QFile>
#include <QGuiApplication>
#include <QImageReader>
#include <unistd.h>

static QImage decode(int fd, const Pictures::Request &r)
{
    QFile file;
    if (!file.open(fd, QIODevice::ReadOnly) || !file.seek(0))
        return {};
    QImageReader reader(&file);
    reader.setDecideFormatFromContent(true);
    reader.setAutoTransform(true);
    const QSize real = reader.size(), box(r.width, r.height);
    const bool turned = reader.transformation() & QImageIOHandler::TransformationRotate90;
    const QSize want = turned ? box.transposed() : box;
    const Qt::AspectRatioMode mode = r.crop ? Qt::KeepAspectRatioByExpanding : Qt::KeepAspectRatio;
    if (real.isValid()) {
        const QSize size = real.scaled(want, mode);
        if (reader.format().startsWith("svg") || size.width() < real.width())
            reader.setScaledSize(size.expandedTo({1, 1})); // photos are decoded smaller at once, which saves most of the memory
    }
    QImage out = reader.read();
    if (out.isNull())
        return {};
    if (r.crop ? out.width() > box.width() && out.height() > box.height() : out.width() > box.width() || out.height() > box.height())
        out = out.scaled(box, mode, Qt::SmoothTransformation); // it had not said its size before
    if (r.crop)
        out = out.copy(QRect(QPoint(std::max(0, (out.width() - box.width()) / 2), std::max(0, (out.height() - box.height()) / 2)), out.size().boundedTo(box)));
    return out.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

int main(int argc, char *argv[])
{
    Helper::limit(500u << 20);
    qputenv("QT_QPA_PLATFORM", "offscreen"); // drawings may have text
    QGuiApplication app(argc, argv);
    Pictures::Request r;
    for (int file; Helper::hear(&r, sizeof r, &file, Helper::IDLE);) { // memory is short: without work it ends
        const QImage out = decode(file, r);
        close(file);
        const Pictures::Answer a{out.width(), out.height()};
        Helper::say(&a, sizeof a);
        for (int y = 0; y < out.height(); y++)
            Helper::say(out.constScanLine(y), size_t(out.width()) * 4);
    }
    return 0;
}
