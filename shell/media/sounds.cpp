// SPDX-License-Identifier: GPL-2.0-or-later
// Decodes songs and reads their tags for Music, in a sandbox (shell/src/helper.h): no network, no files but the one it is handed.
#include "media.h"
#include "../src/helper.h"
#include <QDataStream>
#include <QFileInfo>
#include <fileref.h>
#include <sndfile.h>
#include <tag.h>
#include <tpropertymap.h>
#include <tvariant.h>
#include <algorithm>
#include <cctype>
#include <fcntl.h>
#include <string>
#include <unistd.h>
#include <vector>

namespace {
class Snd : public Decoder {
public:
    ~Snd() override
    {
        if (m_file)
            sf_close(m_file);
    }
    bool open(const QString &path)
    {
        m_file = sf_open(path.toUtf8().constData(), SFM_READ, &m_info);
        if (!m_file || m_info.channels < 1 || m_info.channels > 16 || m_info.samplerate < 4000 || m_info.samplerate > 384000)
            return false;
        return true;
    }
    int rate() const override { return m_info.samplerate; }
    qint64 length() const override { return m_info.frames > 0 && m_info.frames < SF_COUNT_MAX ? m_info.frames : 0; }
    int read(qint16 *stereo, int frames) override
    {
        const int c = m_info.channels;
        m_buffer.resize(size_t(frames) * size_t(c));
        const int n = int(std::max<sf_count_t>(0, sf_readf_float(m_file, m_buffer.data(), frames)));
        for (int f = 0; f < n; f++) {
            const float *in = &m_buffer[size_t(f) * size_t(c)];
            float left = in[0], right = in[c > 1 ? 1 : 0];
            if (c > 2) { // surround: with some of the middle, where the voices are
                left = (left + 0.7f * in[2]) / 1.7f;
                right = (right + 0.7f * in[2]) / 1.7f;
            }
            stereo[2 * f] = whole(left);
            stereo[2 * f + 1] = whole(right);
        }
        return n;
    }
    void seek(qint64 frame) override { sf_seek(m_file, length() ? std::clamp<qint64>(frame, 0, length()) : std::max<qint64>(0, frame), SEEK_SET); }

private:
    SNDFILE *m_file = nullptr;
    SF_INFO m_info{};
    // Sound louder than full stays there instead of turning over.
    static qint16 whole(float v) { return qint16(std::clamp(v * 32767.f, -32768.f, 32767.f)); }
    std::vector<float> m_buffer;
};

std::unique_ptr<Decoder> openFile(const QString &path, QString *error)
{
    if (const QString type = QFileInfo(path).suffix().toLower(); type == "m4a" || type == "mp4" || type == "m4b")
        return openAac(path, error);
    auto d = std::make_unique<Snd>();
    if (d->open(path))
        return d;
    return nullptr;
}

QString text(const TagLib::String &s) { return QString::fromUtf8(s.toCString(true)).simplified().left(300); }

bool tags(const QString &path, Tags *out)
{
    const TagLib::FileRef f(path.toUtf8().constData(), true, TagLib::AudioProperties::Fast);
    if (f.isNull() || !f.tag())
        return false;
    out->title = text(f.tag()->title());
    out->artist = text(f.tag()->artist());
    out->album = text(f.tag()->album());
    out->track = int(f.tag()->track());
    out->year = int(f.tag()->year());
    const TagLib::PropertyMap map = f.file()->properties();
    if (map.contains("ALBUMARTIST") && !map["ALBUMARTIST"].isEmpty())
        out->albumArtist = text(map["ALBUMARTIST"].front());
    if (map.contains("DISCNUMBER") && !map["DISCNUMBER"].isEmpty())
        out->disc = map["DISCNUMBER"].front().toInt();
    if (f.audioProperties())
        out->seconds = f.audioProperties()->lengthInSeconds();
    return true;
}

QByteArray cover(const QString &path)
{
    const TagLib::FileRef f(path.toUtf8().constData(), false);
    if (f.isNull())
        return {};
    QByteArray out;
    for (const TagLib::VariantMap &picture : f.complexProperties("PICTURE")) {
        const TagLib::ByteVector data = picture.value("data").value<TagLib::ByteVector>();
        const bool front = picture.value("pictureType").value<TagLib::String>() == "Front Cover";
        if (!data.isEmpty() && data.size() < 32 * 1024 * 1024 && (out.isEmpty() || front))
            out = QByteArray(data.data(), qsizetype(data.size()));
        if (front)
            break;
    }
    return out;
}
}

int main(int argc, char *[])
{
    Helper::limit(200u << 20);
    if (argc > 1) // what plays is not to be the first to go when memory is short; Music itself says the same of itself
        if (QFile f("/proc/self/oom_score_adj"); f.open(QIODevice::WriteOnly))
            f.write("300");
    std::unique_ptr<Decoder> sound;
    std::vector<qint16> buffer;
    int kept = -1; // the open song
    const auto answer = [](const void *data, size_t size) {
        const qint32 n = qint32(size);
        Helper::say(&n, sizeof n);
        Helper::say(data, size);
    };
    Sounds::Question q;
    for (int file; Helper::hear(&q, sizeof q, &file, argc > 1 ? -1 : Helper::IDLE);) {
        // The libraries want a name, some of them with the right ending.
        QString path;
        if (file >= 0) {
            std::string name = "/tmp/song.";
            for (const char c : q.ending)
                if (isalnum(uchar(c)))
                    name += c;
            unlink(name.c_str());
            if (symlink(("/proc/self/fd/" + std::to_string(file)).c_str(), name.c_str()) == 0)
                path = QString::fromStdString(name);
        }
        if (q.kind == Sounds::Open) {
            sound.reset();
            if (kept >= 0)
                close(kept);
            kept = std::exchange(file, -1);
            QString error;
            sound = openFile(path, &error);
            const Sounds::Opened o{sound ? sound->rate() : 0, sound ? 0 : error == "protected" ? 2 : error == "damaged" ? 3 : 1, sound ? sound->length() : 0};
            answer(&o, sizeof o);
        } else if (q.kind == Sounds::Read) {
            const int want = int(std::clamp<qint64>(q.value, 1, 65536));
            buffer.resize(size_t(want) * 2);
            const int n = sound ? sound->read(buffer.data(), want) : 0;
            answer(buffer.data(), size_t(std::max(0, n)) * 4);
        } else if (q.kind == Sounds::Seek) {
            if (sound)
                sound->seek(q.value);
        } else if (q.kind == Sounds::Describe) {
            QByteArray out;
            QDataStream to(&out, QIODevice::WriteOnly);
            if (Tags t; tags(path, &t))
                to << t.title << t.artist << t.album << t.albumArtist << t.track << t.disc << t.year << t.seconds;
            answer(out.constData(), size_t(out.size()));
        } else if (q.kind == Sounds::Cover) {
            const QByteArray out = cover(path);
            answer(out.constData(), size_t(out.size()));
        }
        if (file >= 0)
            close(file);
        if (!path.isEmpty())
            unlink(path.toUtf8().constData());
    }
    return 0;
}
