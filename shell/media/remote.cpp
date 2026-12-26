// SPDX-License-Identifier: GPL-2.0-or-later
#include "media.h"
#include "../src/helper.h"
#include <QCoreApplication>
#include <QDataStream>
#include <QFile>
#include <QFileInfo>
#include <algorithm>
#include <cstring>
#include <fcntl.h>
#include <mutex>
#include <unistd.h>

using namespace Sounds;

namespace {
bool ask(Helper &h, Kind kind, qint64 value, const QString &path = {})
{
    Question q{kind, {}, value};
    int file = -1;
    if (!path.isEmpty()) {
        const QByteArray ending = QFileInfo(path).suffix().toLower().toLatin1();
        memcpy(q.ending, ending.constData(), std::min<size_t>(size_t(ending.size()), sizeof q.ending));
        file = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_CLOEXEC | O_NONBLOCK);
        if (file < 0)
            return false;
    }
    const bool good = h.start() && h.ask(&q, sizeof q, file);
    if (file >= 0)
        ::close(file);
    return good;
}

// What it says is checked: a song may have taken it over.
qint32 size(Helper &h, qint32 most)
{
    qint32 n = -1;
    if (!h.take(&n, sizeof n))
        return -1;
    if (n < 0 || n > most) {
        h.stop();
        return -1;
    }
    return n;
}

QByteArray bytes(Helper &h, qint32 most)
{
    QByteArray out(std::max(0, size(h, most)), Qt::Uninitialized);
    return out.isEmpty() || h.take(out.data(), size_t(out.size())) ? out : QByteArray();
}

// Tags are asked for from several threads; what plays has a helper of its own, which only the player's thread uses.
struct Asker {
    std::mutex mutex;
    Helper helper{"sounds"};
};
Asker &asker()
{
    static auto *one = new Asker;
    return *one;
}
Helper &player()
{
    static auto *one = new Helper("sounds", "playing");
    return *one;
}
int current = 0; // the last one opened

class Remote : public Decoder {
public:
    explicit Remote(const Opened &o) : m_rate(o.rate), m_length(o.length), m_number(++current) {}
    int rate() const override { return m_rate; }
    qint64 length() const override { return m_length; }
    int read(qint16 *stereo, int frames) override
    {
        if (m_number != current)
            return 0;
        const bool good = player().running() && ask(player(), Read, frames);
        const qint32 n = good ? size(player(), frames * 4) : -1;
        if (n < 0 || n % 4 || (n && !player().take(stereo, size_t(n))))
            return 0;
        return n / 4;
    }
    void seek(qint64 frame) override
    {
        if (m_number == current && player().running())
            ask(player(), Seek, std::max<qint64>(0, frame));
    }

private:
    int m_rate;
    qint64 m_length;
    int m_number;
};
}

std::unique_ptr<Decoder> Media::open(const QString &path, QString *error)
{
    Opened o{};
    if (!QFileInfo(path).isReadable()) {
        *error = QCoreApplication::translate("Media", "This file is no longer there.");
        return nullptr;
    }
    if (ask(player(), Open, 0, path) && size(player(), sizeof o) == sizeof o && player().take(&o, sizeof o) && !o.trouble && o.rate >= 4000 && o.rate <= 384000)
        return std::make_unique<Remote>(Opened{o.rate, 0, std::clamp<qint64>(o.length, 0, qint64(o.rate) * 3600 * 1000)});
    *error = o.trouble == 2 ? QCoreApplication::translate("Media", "This file is copy-protected.")
        : o.trouble == 3 ? QCoreApplication::translate("Media", "This file is damaged.")
        : QCoreApplication::translate("Media", "Music can't play this kind of file.");
    return nullptr;
}

bool Media::tags(const QString &path, Tags *out)
{
    Asker &a = asker();
    const std::lock_guard lock(a.mutex);
    const QByteArray data = ask(a.helper, Describe, 0, path) ? bytes(a.helper, 65536) : QByteArray();
    QDataStream in(data);
    Tags t;
    in >> t.title >> t.artist >> t.album >> t.albumArtist >> t.track >> t.disc >> t.year >> t.seconds;
    if (data.isEmpty() || in.status() != QDataStream::Ok)
        return false;
    for (QString *s : {&t.title, &t.artist, &t.album, &t.albumArtist})
        *s = s->simplified().left(300);
    t.seconds = std::max(0, t.seconds);
    *out = t;
    return true;
}

QByteArray Media::cover(const QString &path)
{
    Asker &a = asker();
    const std::lock_guard lock(a.mutex);
    return ask(a.helper, Cover, 0, path) ? bytes(a.helper, MOST) : QByteArray();
}
