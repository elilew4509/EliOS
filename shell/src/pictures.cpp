// SPDX-License-Identifier: GPL-2.0-or-later
#include "pictures.h"
#include <QFile>
#include <QSemaphore>
#include <QUrl>
#include <fcntl.h>
#include <unistd.h>

constexpr int WIDEST = 8192;

Pictures *Pictures::shared()
{
    static auto *one = new Pictures;
    return one;
}

QImage Pictures::decode(int fd, QSize box, bool crop)
{
    QImage out;
    const Request r{std::clamp(box.width(), 1, WIDEST), std::clamp(box.height(), 1, WIDEST), crop};
    Answer a{};
    if (m_helper.start() && m_helper.ask(&r, sizeof r, fd) && m_helper.take(&a, sizeof a)) {
        if (a.width < 0 || a.height < 0 || a.width > r.width || a.height > r.height) {
            m_helper.stop();
        } else if (a.width && a.height) {
            out = QImage(a.width, a.height, QImage::Format_ARGB32_Premultiplied);
            if (out.isNull())
                m_helper.stop();
            else if (!m_helper.take(out.bits(), size_t(out.sizeInBytes())))
                out = {};
        }
    }
    ::close(fd);
    return out;
}

QImage Pictures::read(int fd, QSize box, bool crop)
{
    QImage out;
    QSemaphore done;
    later([&] { out = decode(fd, box, crop); done.release(); });
    done.acquire();
    return out;
}

namespace {
class Response : public QQuickImageResponse {
public:
    QImage image;
    std::atomic<bool> cancelled{false};
    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(image); }
    QString errorString() const override { return image.isNull() && !cancelled ? "it can't be shown" : QString(); }
    void cancel() override { cancelled = true; }
};
}

QQuickImageResponse *PictureProvider::requestImageResponse(const QString &id, const QSize &requested)
{
    auto *r = new Response;
    const bool crop = id.startsWith("crop/");
    const QByteArray path = QFile::encodeName(QUrl::fromPercentEncoding(id.section('/', 1).toUtf8()));
    const QSize box = requested.width() > 0 && requested.height() > 0 ? requested : QSize(1024, 1024);
    Pictures::shared()->later([=] {
        if (!r->cancelled)
            if (const int fd = ::open(path.constData(), O_RDONLY | O_CLOEXEC | O_NONBLOCK); fd >= 0) // a pipe with that name would wait forever
                r->image = Pictures::shared()->decode(fd, box, crop);
        emit r->finished();
    });
    return r;
}
