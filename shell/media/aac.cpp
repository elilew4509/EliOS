// SPDX-License-Identifier: GPL-2.0-or-later
// AAC in MP4 files (.m4a), as iTunes makes them. The file is not trusted: every number in it is
// checked against what is really there.
#include "media.h"
#include <QCoreApplication>
#include <QFile>
#include <neaacdec.h>
#include <algorithm>
#include <cstring>
#include <vector>

namespace {
struct Span {
    const uchar *p = nullptr;
    qsizetype n = 0;
    quint32 u32(qsizetype at) const { return at >= 0 && at <= n - 4 ? quint32(p[at]) << 24 | p[at + 1] << 16 | p[at + 2] << 8 | p[at + 3] : 0; }
    quint64 u64(qsizetype at) const { return quint64(u32(at)) << 32 | u32(at + 4); }
    quint32 u16(qsizetype at) const { return at >= 0 && at <= n - 2 ? quint32(p[at] << 8 | p[at + 1]) : 0; }
    Span from(qsizetype at) const { return at >= 0 && at <= n ? Span{p + at, n - at} : Span{}; }
    // The first box of this type directly inside, without its header.
    Span box(const char *type) const
    {
        for (qsizetype at = 0; at <= n - 8;) {
            quint64 size = u32(at);
            qsizetype head = 8;
            if (size == 1) {
                size = u64(at + 8);
                head = 16;
            } else if (size == 0) {
                size = quint64(n - at);
            }
            if (size < quint64(head) || size > quint64(n - at))
                break;
            if (memcmp(p + at + 4, type, 4) == 0)
                return {p + at + head, qsizetype(size) - head};
            at += qsizetype(size);
        }
        return {};
    }
    Span path(std::initializer_list<const char *> types) const
    {
        Span s = *this;
        for (const char *t : types)
            s = s.box(t);
        return s;
    }
};

// The decoder's setup, inside the descriptors of an esds box.
Span setup(Span s)
{
    s = s.from(4);
    const auto open = [&](uchar tag) { // steps into a descriptor
        if (s.n < 2 || s.p[0] != tag)
            return false;
        qsizetype size = 0, at = 1;
        for (int i = 0; i < 4 && at < s.n; i++) {
            const uchar b = s.p[at++];
            size = size << 7 | (b & 0x7f);
            if (!(b & 0x80))
                break;
        }
        s = s.from(at);
        s.n = std::min(s.n, size);
        return true;
    };
    if (!open(3) || s.n < 3)
        return {};
    const uchar flags = s.p[2];
    qsizetype skip = 3 + (flags & 0x80 ? 2 : 0);
    if (flags & 0x40)
        skip += skip < s.n ? 1 + s.p[skip] : 1;
    s = s.from(skip + (flags & 0x20 ? 2 : 0));
    if (!open(4))
        return {};
    s = s.from(13);
    return open(5) ? s : Span{};
}

class Aac : public Decoder {
public:
    ~Aac() override
    {
        if (m_decoder)
            NeAACDecClose(m_decoder);
    }
    bool open(const QString &path, QString *error)
    {
        *error = QCoreApplication::translate("Media", "This file is damaged.");
        m_file.setFileName(path);
        if (!m_file.open(QIODevice::ReadOnly))
            return false;
        // The index, "moov", stands before or after the sound.
        const qint64 size = m_file.size();
        QByteArray index;
        for (qint64 at = 0; at <= size - 8;) {
            m_file.seek(at);
            const QByteArray h = m_file.read(16);
            const Span head{reinterpret_cast<const uchar *>(h.constData()), h.size()};
            quint64 box = head.u32(0);
            qint64 skip = 8;
            if (box == 1) {
                box = head.u64(8);
                skip = 16;
            } else if (box == 0) {
                box = quint64(size - at);
            }
            if (box < quint64(skip) || box > quint64(size - at))
                break;
            if (h.mid(4, 4) == "moov" && box < 64 * 1024 * 1024) {
                m_file.seek(at + skip);
                index = m_file.read(qint64(box) - skip);
                break;
            }
            at += qint64(box);
        }
        Span moov{reinterpret_cast<const uchar *>(index.constData()), index.size()};
        // The first track with sound. Covers can be tracks too.
        for (qsizetype at = 0; at <= moov.n - 8;) {
            const quint32 box = moov.u32(at);
            if (box < 8 || box > quint64(moov.n - at))
                break;
            if (memcmp(moov.p + at + 4, "trak", 4) == 0) {
                const Span mdia = Span{moov.p + at + 8, qsizetype(box) - 8}.box("mdia"), kind = mdia.box("hdlr");
                if (kind.n >= 12 && memcmp(kind.p + 8, "soun", 4) == 0)
                    return track(mdia, error);
            }
            at += box;
        }
        return false;
    }
    int rate() const override { return m_rate; }
    qint64 length() const override { return qint64(m_sizes.size()) * m_frame; }
    int read(qint16 *stereo, int frames) override
    {
        int done = 0;
        while (done < frames) {
            if (m_used == m_ready.size() / 2) {
                if (!decode())
                    break;
                continue;
            }
            const int n = int(std::min<size_t>(size_t(frames - done), m_ready.size() / 2 - m_used));
            memcpy(stereo + 2 * done, m_ready.data() + 2 * m_used, size_t(n) * 4);
            m_used += size_t(n);
            done += n;
        }
        return done;
    }
    void seek(qint64 frame) override
    {
        frame = std::clamp<qint64>(frame, 0, length());
        const size_t packet = size_t(frame / m_frame), from = packet > 2 ? packet - 2 : 0;
        NeAACDecPostSeekReset(m_decoder, long(from));
        m_next = from;
        clear();
        // The first packets after a jump sound wrong; decode them for nothing.
        while (m_next < packet && decode())
            clear();
        if (decode())
            m_used = std::min(size_t(frame % m_frame), m_ready.size() / 2);
    }

private:
    void clear()
    {
        m_ready.clear();
        m_used = 0;
    }
    bool track(Span mdia, QString *error)
    {
        const Span table = mdia.path({"minf", "stbl"}), kinds = table.box("stsd");
        const quint32 entry = kinds.u32(8);
        if (kinds.n < 16 + 28 || entry < 36 || entry > quint64(kinds.n - 8))
            return false;
        if (memcmp(kinds.p + 12, "mp4a", 4) != 0) {
            *error = memcmp(kinds.p + 12, "drms", 4) == 0 || memcmp(kinds.p + 12, "enca", 4) == 0
                ? QCoreApplication::translate("Media", "This file is copy-protected.")
                : QCoreApplication::translate("Media", "Music can't play this kind of file.");
            return false;
        }
        const Span sound{kinds.p + 16, qsizetype(entry) - 8};
        const int version = int(sound.u16(8));
        const Span inside = sound.from(28 + (version == 1 ? 16 : version == 2 ? 36 : 0));
        Span description = inside.box("esds");
        if (!description.n)
            description = inside.path({"wave", "esds"});
        const Span config = setup(description);
        if (!config.n || config.n > 64)
            return false;
        // Where each packet is.
        const Span sizes = table.box("stsz"), chunks = table.box("stco"), wide = table.box("co64"), runs = table.box("stsc");
        const quint32 fixed = sizes.u32(4), chunkCount = chunks.n ? chunks.u32(4) : wide.u32(4), runCount = runs.u32(4);
        quint64 count = sizes.u32(8);
        count = std::min<quint64>(count, fixed ? quint64(m_file.size()) / fixed : quint64(std::max<qsizetype>(0, sizes.n - 12)) / 4);
        if (!count || !chunkCount || !runCount || chunkCount > quint64(std::max(chunks.n / 4, wide.n / 8)) || runCount > quint64(runs.n) / 12)
            return false;
        m_sizes.reserve(count);
        m_places.reserve(count);
        quint32 run = 0;
        for (quint32 c = 0; c < chunkCount && m_sizes.size() < count; c++) {
            while (run + 1 < runCount && runs.u32(8 + 12 * qsizetype(run + 1)) <= c + 1)
                run++;
            quint64 place = chunks.n ? chunks.u32(8 + 4 * qsizetype(c)) : wide.u64(8 + 8 * qsizetype(c));
            for (quint32 i = runs.u32(8 + 12 * qsizetype(run) + 4); i > 0 && m_sizes.size() < count; i--) {
                const quint32 size = fixed ? fixed : sizes.u32(12 + 4 * qsizetype(m_sizes.size()));
                m_places.push_back(place);
                m_sizes.push_back(size);
                place += size;
            }
        }
        if (m_sizes.empty())
            return false;
        m_decoder = NeAACDecOpen();
        NeAACDecConfigurationPtr c = NeAACDecGetCurrentConfiguration(m_decoder);
        c->outputFormat = FAAD_FMT_16BIT;
        c->downMatrix = 1; // surround becomes stereo
        NeAACDecSetConfiguration(m_decoder, c);
        unsigned long rate = 0;
        unsigned char channels = 0;
        if (NeAACDecInit2(m_decoder, const_cast<uchar *>(config.p), size_t(config.n), &rate, &channels) < 0 || rate < 8000 || rate > 96000) {
            *error = QCoreApplication::translate("Media", "Music can't play this kind of file.");
            return false;
        }
        m_rate = int(rate);
        // Some kinds give twice as much sound per packet; the first with any tells.
        for (int i = 0; i < 4 && m_ready.empty() && decode(); i++) { }
        if (m_ready.empty())
            return false;
        m_frame = int(m_ready.size() / 2);
        seek(0);
        error->clear();
        return true;
    }
    // The next packet. False at the end; one that is damaged is left out.
    bool decode()
    {
        clear();
        if (m_next >= m_sizes.size())
            return false;
        const size_t i = m_next++;
        if (m_sizes[i] > 65536 || !m_file.seek(qint64(std::min<quint64>(m_places[i], quint64(m_file.size())))))
            return true;
        QByteArray packet = m_file.read(m_sizes[i]);
        if (packet.isEmpty())
            return true;
        NeAACDecFrameInfo info{};
        const auto *out = static_cast<const qint16 *>(NeAACDecDecode(m_decoder, &info, reinterpret_cast<uchar *>(packet.data()), size_t(packet.size())));
        if (info.error || !out || !info.channels || int(info.samplerate) != m_rate)
            return true;
        const size_t frames = info.samples / info.channels;
        m_ready.resize(frames * 2);
        for (size_t f = 0; f < frames; f++) {
            m_ready[2 * f] = out[f * info.channels];
            m_ready[2 * f + 1] = out[f * info.channels + (info.channels > 1 ? 1 : 0)];
        }
        return true;
    }
    QFile m_file;
    NeAACDecHandle m_decoder = nullptr;
    int m_rate = 0, m_frame = 1024;
    std::vector<quint64> m_places;
    std::vector<quint32> m_sizes;
    size_t m_next = 0, m_used = 0;
    std::vector<qint16> m_ready;
};
}

std::unique_ptr<Decoder> openAac(const QString &path, QString *error)
{
    auto d = std::make_unique<Aac>();
    if (d->open(path, error))
        return d;
    return nullptr;
}
