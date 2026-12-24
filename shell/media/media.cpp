// SPDX-License-Identifier: GPL-2.0-or-later
#include "media.h"
#include <QCoreApplication>
#include <QFileInfo>
#include <fileref.h>
#include <sndfile.h>
#include <tag.h>
#include <tpropertymap.h>
#include <tvariant.h>
#include <algorithm>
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
    *error = QFileInfo(path).isReadable() ? QCoreApplication::translate("Media", "Music can't play this kind of file.")
                                          : QCoreApplication::translate("Media", "This file is no longer there.");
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

extern "C" Q_DECL_EXPORT const Media *elios_media()
{
    static const Media media{openFile, tags, cover};
    return &media;
}
