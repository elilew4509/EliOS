// SPDX-License-Identifier: GPL-2.0-or-later
#include "film.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QMatrix4x4>
#include <QPainter>
#include <QLocale>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSGRenderNode>
#include <QSettings>
#include <QTransform>
#include <alsa/asoundlib.h>
#include <algorithm>
#include <cmath>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/display.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

static constexpr int RATE = 48000;
static constexpr qint64 AHEAD = 12 * 1024 * 1024; // bytes read ahead at most

Film::Film(QQuickItem *parent) : QQuickItem(parent)
{
    setFlag(ItemHasContents);
    av_log_set_level(AV_LOG_QUIET);
}
Film::~Film() { close(); }

bool Film::playing() const { const std::lock_guard l(m_mutex); return m_playing; }
bool Film::ended() const { const std::lock_guard l(m_mutex); return m_ended; }
double Film::duration() const { const std::lock_guard l(m_mutex); return m_duration; }
QString Film::problem() const { const std::lock_guard l(m_mutex); return m_problem; }
QString Film::silence() const { const std::lock_guard l(m_mutex); return m_silence; }
QString Film::figures() const { const std::lock_guard l(m_mutex); return QString("%1 shown, %2 left out").arg(m_shown).arg(m_left); }
QStringList Film::captions() const
{
    const std::lock_guard l(m_mutex);
    QStringList out;
    for (const Captions &c : m_captions)
        out << c.name;
    return out;
}

QStringList Film::voices() const
{
    const std::lock_guard l(m_mutex);
    QStringList out;
    for (const Voice &v : m_voices)
        out << v.name;
    return out;
}

int Film::voice() const
{
    const std::lock_guard l(m_mutex);
    for (size_t i = 0; i < m_voices.size(); i++)
        if (m_voices[i].stream == m_sound.stream)
            return int(i);
    return -1;
}

static AVCodecContext *decoder(const AVStream *s, const AVCodec *codec)
{
    AVCodecContext *c = codec ? avcodec_alloc_context3(codec) : nullptr;
    if (!c || avcodec_parameters_to_context(c, s->codecpar) < 0 || (c->pkt_timebase = s->time_base, avcodec_open2(c, codec, nullptr) < 0))
        avcodec_free_context(&c);
    return c;
}

// From the same place on: what is read already has only the old one.
void Film::setVoice(int track)
{
    if (track < 0 || track == voice())
        return;
    {
        const std::lock_guard l(m_mutex);
        if (size_t(track) >= m_voices.size() || !m_sound.stream)
            return;
        AVStream *s = m_voices[size_t(track)].stream;
        AVCodecContext *c = decoder(s, avcodec_find_decoder(s->codecpar->codec_id));
        if (!c)
            return;
        avcodec_free_context(&m_other); // chosen a moment ago and never used
        m_other = c;
        m_sound.stream = s;
    }
    seek(position());
}

QString Film::words(int track) const
{
    const std::lock_guard l(m_mutex);
    if (track < 0 || track >= int(m_captions.size()) || m_ended)
        return {};
    const auto &cues = m_captions[size_t(track)].cues;
    const double t = now();
    QStringList out;
    // Those that began lately; two may speak at once.
    for (auto it = cues.lower_bound(t - 30); it != cues.end() && it->first <= t; ++it)
        if (it->second.to > t && !out.contains(it->second.text))
            out << it->second.text;
    return out.join('\n');
}

void Film::tell() { QMetaObject::invokeMethod(this, &Film::changed, Qt::QueuedConnection); }

double Film::now() const
{
    const double t = m_runs ? m_time + std::chrono::duration<double>(Clock::now() - m_since).count() : m_time;
    return m_duration > 0 ? std::min(t, m_duration) : t;
}

double Film::position() const
{
    const std::lock_guard l(m_mutex);
    return m_ended && m_duration > 0 ? m_duration : now();
}

void Film::close()
{
    {
        const std::lock_guard l(m_mutex);
        m_quit = true;
    }
    m_condition.notify_all();
    if (m_reader.joinable())
        m_reader.join(); // which started the others
    for (std::thread *t : {&m_ears, &m_eyes})
        if (t->joinable())
            t->join();
    for (Queue *q : {&m_sound, &m_pictures}) {
        clear(*q);
        avcodec_free_context(&q->codec);
        *q = {};
    }
    avcodec_free_context(&m_other);
    m_voices.clear();
    for (Captions &c : m_captions)
        avcodec_free_context(&c.codec);
    m_captions.clear();
    avformat_close_input(&m_format);
}

void Film::setFile(const QString &file)
{
    if (file == m_file)
        return;
    close();
    m_file = file;
    m_quit = m_playing = m_ended = m_eof = m_mute = m_again = m_fresh = m_runs = false;
    m_time = m_target = m_duration = 0;
    m_shown = m_left = m_turn = 0;
    m_serial++;
    m_problem.clear();
    m_silence.clear();
    m_image = {};
    if (!file.isEmpty()) {
        m_playing = true;
        m_reader = std::thread(&Film::read, this);
    }
    update();
    emit changed();
}

void Film::play()
{
    if (ended())
        seek(0);
    {
        const std::lock_guard l(m_mutex);
        if (m_file.isEmpty() || !m_problem.isEmpty())
            return;
        m_playing = true; // the clock runs again with the first sound, or picture
    }
    m_condition.notify_all();
    emit changed();
}

void Film::pause()
{
    {
        const std::lock_guard l(m_mutex);
        m_time = now();
        m_runs = m_playing = false;
    }
    m_condition.notify_all();
    emit changed();
}

void Film::seek(double seconds)
{
    {
        const std::lock_guard l(m_mutex);
        m_target = std::max(0.0, m_duration > 0 ? std::min(seconds, m_duration - 0.2) : seconds);
        m_time = m_target;
        m_runs = m_ended = m_eof = false;
        m_wanted = true;
        m_serial++;
        clear(m_sound);
        clear(m_pictures);
        for (Queue *q : {&m_sound, &m_pictures})
            q->done = !q->stream;
    }
    m_condition.notify_all();
    emit changed();
}

void Film::clear(Queue &q)
{
    for (Packet &p : q.packets)
        av_packet_free(&p.data);
    q.packets.clear();
    q.bytes = 0;
}

QString Film::nameOf(const AVStream *s)
{
    const auto tag = [s](const char *key) { const AVDictionaryEntry *e = av_dict_get(s->metadata, key, nullptr, 0); return e ? QString::fromUtf8(e->value).simplified().left(40) : QString(); };
    if (const QString title = tag("title"); !title.isEmpty())
        return title;
    const QLocale::Language l = QLocale::codeToLanguage(tag("language"));
    return l > QLocale::C ? QLocale::languageToString(l) : QString();
}

// The tracks of sound that can be decoded.
void Film::findVoices()
{
    const std::lock_guard l(m_mutex);
    for (unsigned i = 0; m_sound.stream && i < m_format->nb_streams && m_voices.size() < 24; i++) {
        AVStream *s = m_format->streams[i];
        if (s != m_sound.stream && (s->codecpar->codec_type != AVMEDIA_TYPE_AUDIO || !avcodec_find_decoder(s->codecpar->codec_id)))
            continue;
        QString name = nameOf(s);
        const auto taken = [&] { return std::any_of(m_voices.begin(), m_voices.end(), [&](const Voice &v) { return v.name == name; }); };
        if (name.isEmpty())
            name = tr("Track %1").arg(m_voices.size() + 1);
        else if (taken())
            name += QString(" %1").arg(m_voices.size() + 1); // the film and a commentary, both "English"
        m_voices.push_back({name, s});
    }
}

// Every track that is text. (Those of DVDs are pictures.)
void Film::addCaptions(AVFormatContext *format, const QString &name)
{
    for (unsigned i = 0; i < format->nb_streams && m_captions.size() < 24; i++) {
        AVStream *s = format->streams[i];
        const AVCodecDescriptor *d = avcodec_descriptor_get(s->codecpar->codec_id);
        const AVCodec *codec = s->codecpar->codec_type == AVMEDIA_TYPE_SUBTITLE && d && d->props & AV_CODEC_PROP_TEXT_SUB ? avcodec_find_decoder(d->id) : nullptr;
        if (!codec)
            continue;
        AVCodecContext *c = decoder(s, codec);
        if (!c)
            continue;
        const QString called = !name.isEmpty() ? name : nameOf(s);
        const std::lock_guard l(m_mutex);
        m_captions.push_back({called.isEmpty() ? tr("Track %1").arg(m_captions.size() + 1) : called, s, c, {}});
    }
}

void Film::addCue(Captions &c, AVPacket *p, double begin)
{
    AVSubtitle sub{};
    int got = 0;
    if (p->pts == AV_NOPTS_VALUE || avcodec_decode_subtitle2(c.codec, &sub, &got, p) < 0 || !got)
        return;
    QStringList lines;
    for (unsigned i = 0; i < sub.num_rects; i++) {
        // FFmpeg turns every kind into a line of ASS: eight fields, then the text with {commands} in it.
        QString text = QString::fromUtf8(sub.rects[i]->ass ? sub.rects[i]->ass : "").section(',', 8);
        static const QRegularExpression commands(R"(\{[^}]*\})");
        text = text.remove(commands).replace("\\N", "\n").replace("\\n", "\n").replace("\\h", " ").trimmed().left(500);
        if (!text.isEmpty())
            lines << text;
    }
    avsubtitle_free(&sub);
    const double base = av_q2d(c.stream->time_base), from = p->pts * base - begin, length = p->duration > 0 ? p->duration * base : 4;
    if (lines.isEmpty() || length > 30 * 60)
        return;
    const QString text = lines.join('\n');
    const std::lock_guard l(m_mutex);
    const auto [a, b] = c.cues.equal_range(from); // after a seek the same ones come again
    if (c.cues.size() < 50000 && std::none_of(a, b, [&](const auto &q) { return q.second.text == text; }))
        c.cues.insert({from, {from, from + length, text}});
}

// "Lecture.en.srt" beside "Lecture.mp4". Small files, read at once.
void Film::readBeside()
{
    const QFileInfo film(m_file);
    const QString stem = film.completeBaseName();
    for (const QFileInfo &f : film.dir().entryInfoList({"*.srt", "*.vtt", "*.ass"}, QDir::Files, QDir::Name)) {
        if (!f.fileName().startsWith(stem + '.') || f.size() > 8 << 20)
            continue;
        AVFormatContext *format = nullptr;
        if (avformat_open_input(&format, QFile::encodeName(f.filePath()).constData(), nullptr, nullptr) < 0)
            continue;
        const QString middle = f.completeBaseName().mid(stem.size() + 1);
        const QLocale::Language l = QLocale::codeToLanguage(middle.section('-', 0, 0));
        const size_t first = m_captions.size();
        addCaptions(format, l > QLocale::C ? QLocale::languageToString(l) : middle.isEmpty() ? f.suffix().toUpper() : middle.left(40));
        AVPacket *p = av_packet_alloc();
        while (av_read_frame(format, p) >= 0) {
            for (size_t i = first; i < m_captions.size(); i++)
                if (m_captions[i].stream && m_captions[i].stream->index == p->stream_index)
                    addCue(m_captions[i], p, 0);
            av_packet_unref(p);
        }
        av_packet_free(&p);
        for (size_t i = first; i < m_captions.size(); i++) {
            m_captions[i].stream = nullptr; // it goes with its file
            avcodec_free_context(&m_captions[i].codec);
        }
        avformat_close_input(&format);
    }
}

bool Film::open(QString *why)
{
    *why = tr("This file can't be played.");
    if (avformat_open_input(&m_format, QFile::encodeName(m_file).constData(), nullptr, nullptr) < 0 || avformat_find_stream_info(m_format, nullptr) < 0)
        return false;
    const auto begin = [&](AVMediaType type, Queue &q) {
        const AVCodec *codec = nullptr;
        const int n = av_find_best_stream(m_format, type, -1, -1, &codec, 0);
        if (n < 0 || !codec)
            return n == AVERROR_DECODER_NOT_FOUND ? -1 : 0;
        AVStream *s = m_format->streams[n];
        if (s->disposition & AV_DISPOSITION_ATTACHED_PIC)
            return 0; // a song's cover
        q.codec = avcodec_alloc_context3(codec);
        if (avcodec_parameters_to_context(q.codec, s->codecpar) < 0)
            return -1;
        q.codec->pkt_timebase = s->time_base;
        if (type == AVMEDIA_TYPE_VIDEO)
            q.codec->thread_count = std::clamp(int(std::thread::hardware_concurrency()), 1, 4);
        if (avcodec_open2(q.codec, codec, nullptr) < 0)
            return -1;
        q.stream = s;
        q.done = false;
        return 1;
    };
    const int pictures = begin(AVMEDIA_TYPE_VIDEO, m_pictures), sound = begin(AVMEDIA_TYPE_AUDIO, m_sound);
    if (pictures < 0)
        *why = tr("EliOS has no decoder for the pictures of this film.");
    if (pictures < 0 || (!pictures && sound <= 0))
        return false;
    readBeside();
    addCaptions(m_format, {});
    findVoices();
    for (unsigned i = 0; i < m_format->nb_streams; i++)
        if (AVStream *s = m_format->streams[i]; s != m_sound.stream && s != m_pictures.stream && std::none_of(m_captions.begin(), m_captions.end(), [s](const Captions &c) { return c.stream == s; }))
            m_format->streams[i]->discard = AVDISCARD_ALL;
    if (m_pictures.stream) {
        const AVCodecParameters *p = m_pictures.stream->codecpar;
        // Phones film upright by writing down that the picture has to be turned.
        if (const AVPacketSideData *m = av_packet_side_data_get(p->coded_side_data, p->nb_coded_side_data, AV_PKT_DATA_DISPLAYMATRIX); m && m->size >= 36) {
            const double angle = av_display_rotation_get(reinterpret_cast<const int32_t *>(m->data));
            if (!std::isnan(angle))
                m_turn = ((int(std::lround(-angle / 90)) % 4) + 4) % 4 * 90;
        }
    }
    const std::lock_guard l(m_mutex);
    m_begin = m_format->start_time == AV_NOPTS_VALUE ? 0 : double(m_format->start_time) / AV_TIME_BASE;
    m_duration = m_format->duration > 0 ? double(m_format->duration) / AV_TIME_BASE : 0;
    if (sound < 0)
        m_silence = tr("EliOS has no decoder for the sound of this film.");
    return true;
}

void Film::read()
{
    QString why;
    if (!open(&why)) {
        const std::lock_guard l(m_mutex);
        m_problem = why;
        m_playing = false;
        tell();
        return;
    }
    tell();
    if (m_sound.stream)
        m_ears = std::thread(&Film::hear, this);
    if (m_pictures.stream)
        m_eyes = std::thread(&Film::see, this);
    AVPacket *p = av_packet_alloc();
    for (;;) {
        int serial;
        double target = -1;
        const AVStream *heard = nullptr;
        {
            std::unique_lock l(m_mutex);
            m_condition.wait(l, [this] { return m_quit || m_wanted || (!m_eof && (m_sound.bytes + m_pictures.bytes < AHEAD || (starved() && m_sound.bytes + m_pictures.bytes < 8 * AHEAD))); });
            if (m_quit)
                break;
            serial = m_serial;
            if (std::exchange(m_wanted, false))
                target = m_target, heard = m_sound.stream;
        }
        for (const Voice &v : m_voices)
            if (heard)
                v.stream->discard = v.stream == heard ? AVDISCARD_DEFAULT : AVDISCARD_ALL;
        if (target >= 0)
            av_seek_frame(m_format, -1, int64_t((target + m_begin) * AV_TIME_BASE), AVSEEK_FLAG_BACKWARD);
        const int e = av_read_frame(m_format, p);
        if (e >= 0)
            for (Captions &c : m_captions)
                if (c.stream && c.stream->index == p->stream_index)
                    addCue(c, p, m_begin);
        std::unique_lock l(m_mutex);
        if (serial == m_serial) {
            if (e < 0) {
                m_eof = true;
            } else {
                for (Queue *q : {&m_sound, &m_pictures})
                    if (q->stream && p->stream_index == q->stream->index) {
                        AVPacket *mine = av_packet_alloc();
                        av_packet_move_ref(mine, p);
                        q->packets.push_back({mine, serial});
                        q->bytes += mine->size + 256;
                        break; // p is empty now, and an empty one is no stream's
                    }
            }
        }
        l.unlock();
        av_packet_unref(p);
        m_condition.notify_all();
    }
    av_packet_free(&p);
}

AVPacket *Film::take(Queue &q, int *serial, std::unique_lock<std::mutex> &l)
{
    m_condition.wait(l, [&] { return m_quit || *serial != m_serial || !q.packets.empty() || m_eof; });
    if (m_quit || *serial != m_serial || q.packets.empty())
        return nullptr;
    AVPacket *p = q.packets.front().data;
    q.packets.pop_front();
    q.bytes -= p->size + 256;
    m_condition.notify_all();
    return p;
}

void Film::finished(Queue &q)
{
    q.done = true;
    if (m_sound.done && m_pictures.done) {
        m_ended = true;
        m_playing = m_runs = false;
        tell();
    }
}

void Film::hear()
{
    AVFrame *frame = av_frame_alloc();
    SwrContext *swr = nullptr;
    snd_pcm_t *pcm = nullptr;
    int format = -1, rate = 0, channels = 0, serial = 0;
    bool drained = false;
    std::vector<qint16> samples;  // to be played, stereo
    size_t at = 0;                // of samples: the next one
    std::vector<qint16> recent;   // the last ones given to the device: after a pause, what was not heard comes again
    double end = 0, target = 0;   // when the last of samples is due
    const AVStream *stream = nullptr; // set with the first serial
    const auto shut = [&](bool keep) {
        if (!pcm)
            return;
        snd_pcm_sframes_t delay = 0;
        if (keep && snd_pcm_delay(pcm, &delay) >= 0 && delay > 0) {
            const size_t n = std::min(size_t(delay) * 2, recent.size());
            samples.erase(samples.begin(), samples.begin() + qsizetype(at));
            samples.insert(samples.begin(), recent.end() - qsizetype(n), recent.end());
            at = 0;
        }
        recent.clear();
        snd_pcm_drop(pcm);
        snd_pcm_close(pcm);
        pcm = nullptr;
    };
    std::unique_lock l(m_mutex);
    while (!m_quit) {
        if (serial != m_serial) {
            serial = m_serial;
            target = m_target;
            stream = m_sound.stream;
            if (m_other) {
                avcodec_free_context(&m_sound.codec);
                m_sound.codec = std::exchange(m_other, nullptr);
            }
            l.unlock();
            avcodec_flush_buffers(m_sound.codec);
            samples.clear();
            recent.clear();
            at = 0;
            drained = false;
            if (pcm)
                snd_pcm_drop(pcm), snd_pcm_prepare(pcm);
            l.lock();
            continue;
        }
        if (!m_playing && !m_sound.done) {
            l.unlock();
            shut(true); // other apps and alarms may want it
            l.lock();
            m_condition.wait(l, [&] { return m_quit || m_playing || serial != m_serial; });
            continue;
        }
        if (at >= samples.size()) { // the next piece
            samples.clear();
            at = 0;
            l.unlock();
            int e = avcodec_receive_frame(m_sound.codec, frame);
            l.lock();
            if (e == AVERROR(EAGAIN)) {
                AVPacket *p = take(m_sound, &serial, l);
                if (!p && (m_quit || serial != m_serial))
                    continue;
                if (!p && drained)
                    e = AVERROR_EOF;
                drained = drained || !p;
                l.unlock();
                if (p || e != AVERROR_EOF)
                    avcodec_send_packet(m_sound.codec, p);
                av_packet_free(&p);
                l.lock();
                if (e != AVERROR_EOF)
                    continue;
            }
            if (e < 0 && e != AVERROR_EOF)
                continue; // a damaged piece
            if (e < 0) { // the end: what is in the device is still heard
                if (!m_sound.done) {
                    l.unlock();
                    snd_pcm_sframes_t left = 0;
                    for (int i = 0; pcm && i < 10 && snd_pcm_state(pcm) == SND_PCM_STATE_RUNNING && snd_pcm_delay(pcm, &left) >= 0 && left > 0; i++)
                        std::this_thread::sleep_for(std::chrono::milliseconds(40));
                    shut(false);
                    l.lock();
                    if (serial == m_serial)
                        finished(m_sound);
                }
                m_condition.wait(l, [&] { return m_quit || serial != m_serial; });
                continue;
            }
            l.unlock();
            if (frame->format != format || frame->sample_rate != rate || frame->ch_layout.nb_channels != channels) {
                format = frame->format;
                rate = frame->sample_rate;
                channels = frame->ch_layout.nb_channels;
                swr_free(&swr);
                const AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
                if (swr_alloc_set_opts2(&swr, &stereo, AV_SAMPLE_FMT_S16, RATE, &frame->ch_layout, AVSampleFormat(format), rate, 0, nullptr) < 0 || swr_init(swr) < 0)
                    swr_free(&swr);
            }
            const double start = frame->best_effort_timestamp == AV_NOPTS_VALUE ? end : double(frame->best_effort_timestamp) * av_q2d(stream->time_base) - m_begin;
            if (swr && rate > 0) {
                const int room = swr_get_out_samples(swr, frame->nb_samples);
                samples.resize(size_t(std::max(room, 0)) * 2);
                auto *out = reinterpret_cast<uint8_t *>(samples.data());
                const int n = swr_convert(swr, &out, room, const_cast<const uint8_t **>(frame->extended_data), frame->nb_samples);
                samples.resize(size_t(std::max(n, 0)) * 2);
                end = start + double(n) / RATE;
            }
            av_frame_unref(frame);
            if (end < target)
                samples.clear(); // a seek lands before the place
            else if (start < target)
                at = std::min(samples.size(), size_t((target - start) * RATE) * 2);
            l.lock();
            continue;
        }
        if (m_mute) { // no device: the pictures keep the time
            samples.clear();
            m_condition.wait_for(l, std::chrono::milliseconds(20), [&] { return m_quit || serial != m_serial || end < now() + 0.5; });
            continue;
        }
        l.unlock();
        if (!pcm) {
            snd_config_update_free_global(); // the shell may have changed the default device (headphones)
            int e = snd_pcm_open(&pcm, "default", SND_PCM_STREAM_PLAYBACK, SND_PCM_NONBLOCK);
            if (e >= 0)
                e = snd_pcm_set_params(pcm, SND_PCM_FORMAT_S16, SND_PCM_ACCESS_RW_INTERLEAVED, 2, RATE, 1, 200000);
            if (e < 0) {
                if (pcm)
                    snd_pcm_close(pcm);
                pcm = nullptr;
                l.lock();
                m_mute = true;
                m_silence = e == -EBUSY ? tr("Another app is using the speakers.") : tr("There is no sound device.");
                m_condition.notify_all();
                tell();
                continue;
            }
        }
        const size_t n = std::min<size_t>((samples.size() - at) / 2, 1024);
        const snd_pcm_sframes_t w = snd_pcm_writei(pcm, samples.data() + at, n);
        if (w == -EAGAIN) {
            snd_pcm_wait(pcm, 60);
        } else if (w < 0) {
            if (snd_pcm_recover(pcm, int(w), 1) < 0) { // the headphones are gone: not suddenly aloud
                snd_pcm_close(pcm);
                pcm = nullptr;
                QMetaObject::invokeMethod(this, &Film::pause, Qt::QueuedConnection);
                l.lock();
                m_condition.wait_for(l, std::chrono::milliseconds(200));
                continue;
            }
        } else {
            recent.insert(recent.end(), samples.begin() + qsizetype(at), samples.begin() + qsizetype(at + size_t(w) * 2));
            if (recent.size() > RATE) // half a second
                recent.erase(recent.begin(), recent.end() - RATE);
            at += size_t(w) * 2;
        }
        snd_pcm_sframes_t delay = 0;
        const bool runs = snd_pcm_state(pcm) == SND_PCM_STATE_RUNNING && snd_pcm_delay(pcm, &delay) >= 0;
        l.lock();
        if (runs && m_playing && serial == m_serial) {
            m_time = std::max(0.0, end - double((samples.size() - at) / 2 + size_t(std::max<snd_pcm_sframes_t>(delay, 0))) / RATE);
            m_since = Clock::now();
            if (!m_runs) {
                m_runs = true;
                m_condition.notify_all();
            }
        }
    }
    l.unlock();
    shut(false);
    swr_free(&swr);
    av_frame_free(&frame);
}

void Film::see()
{
    AVFrame *frame = av_frame_alloc(), *last = av_frame_alloc(); // last: the one on the screen
    SwsContext *sws = nullptr;
    int serial = 0;
    bool drained = false, first = true; // first: after a seek one picture is shown, whatever the time
    double target = 0, before = -1;     // before: when the last one was due
    Clock::time_point drawn;
    const auto draw = [&](const AVFrame *f, QSize room) {
        const bool upright = m_turn % 180 == 0;
        if (!upright)
            room.transpose();
        double w = f->width, h = f->height;
        if (f->sample_aspect_ratio.num > 0 && f->sample_aspect_ratio.den > 0)
            w *= av_q2d(f->sample_aspect_ratio);
        if (room.isEmpty() || w < 1 || h < 1)
            return QImage();
        const double k = std::min(room.width() / w, room.height() / h);
        const QSize size(std::clamp(int(std::lround(w * k)), 2, room.width()), std::clamp(int(std::lround(h * k)), 2, room.height()));
        sws = sws_getCachedContext(sws, f->width, f->height, AVPixelFormat(f->format), size.width(), size.height(), AV_PIX_FMT_RGB32, SWS_FAST_BILINEAR, nullptr, nullptr, nullptr);
        if (!sws)
            return QImage();
        const int space = f->colorspace == AVCOL_SPC_UNSPECIFIED || f->colorspace == AVCOL_SPC_RGB ? (f->height >= 720 ? SWS_CS_ITU709 : SWS_CS_ITU601) : int(f->colorspace);
        sws_setColorspaceDetails(sws, sws_getCoefficients(space), f->color_range == AVCOL_RANGE_JPEG, sws_getCoefficients(SWS_CS_DEFAULT), 1, 0, 1 << 16, 1 << 16);
        QImage image(size, QImage::Format_RGB32);
        uint8_t *to[] = {image.bits(), nullptr, nullptr, nullptr};
        const int step[] = {int(image.bytesPerLine()), 0, 0, 0};
        sws_scale(sws, f->data, f->linesize, 0, f->height, to, step);
        return m_turn ? image.transformed(QTransform().rotate(m_turn)) : image;
    };
    std::unique_lock l(m_mutex);
    const auto show = [&](const AVFrame *f) {
        m_again = false;
        const QSize room = m_pixels;
        l.unlock();
        const QImage image = draw(f, room);
        l.lock();
        if (image.isNull())
            return;
        m_image = image;
        m_fresh = true;
        drawn = Clock::now();
        QMetaObject::invokeMethod(this, &QQuickItem::update, Qt::QueuedConnection);
    };
    while (!m_quit) {
        if (serial != m_serial) {
            serial = m_serial;
            target = m_target;
            l.unlock();
            avcodec_flush_buffers(m_pictures.codec);
            m_pictures.codec->skip_frame = AVDISCARD_DEFAULT;
            l.lock();
            drained = false;
            first = true;
            before = -1;
            continue;
        }
        l.unlock();
        int e = avcodec_receive_frame(m_pictures.codec, frame);
        l.lock();
        if (e == AVERROR(EAGAIN)) {
            AVPacket *p = take(m_pictures, &serial, l);
            if (!p && (m_quit || serial != m_serial))
                continue;
            if (!p && drained)
                e = AVERROR_EOF;
            drained = drained || !p;
            l.unlock();
            if (p || e != AVERROR_EOF)
                avcodec_send_packet(m_pictures.codec, p);
            av_packet_free(&p);
            l.lock();
            if (e != AVERROR_EOF)
                continue;
        }
        if (e < 0 && e != AVERROR_EOF)
            continue; // a damaged one
        if (e < 0) {
            if (first && last->width) // the place was behind the last picture
                show(last);
            first = false;
            if (!m_pictures.done) {
                // The last picture has its time too, and the sound may go on without pictures.
                m_condition.wait_for(l, std::chrono::milliseconds(40), [&] { return m_quit || serial != m_serial; });
                if (!m_quit && serial == m_serial)
                    finished(m_pictures);
            }
            m_condition.wait(l, [&] { return m_quit || serial != m_serial || (m_again && last->width); });
            if (m_again && !m_quit && serial == m_serial)
                show(last);
            continue;
        }
        const double rate = m_pictures.stream->avg_frame_rate.num ? av_q2d(m_pictures.stream->avg_frame_rate) : 25;
        const double length = 1 / std::clamp(rate, 1.0, 240.0);
        const double due = frame->best_effort_timestamp == AV_NOPTS_VALUE ? before + length : double(frame->best_effort_timestamp) * av_q2d(m_pictures.stream->time_base) - m_begin;
        before = due;
        if (first && due + length / 2 < target) {
            av_frame_unref(last);
            av_frame_move_ref(last, frame);
            continue; // a seek lands before the place
        }
        if (first) {
            av_frame_unref(last);
            av_frame_ref(last, frame);
            show(frame);
            m_shown++;
            first = false;
            if (!m_sound.stream || m_mute || m_sound.done) {
                m_time = due;
                m_since = Clock::now();
                m_runs = m_playing;
            }
            av_frame_unref(frame);
            continue;
        }
        // Until it is due.
        while (!m_quit && serial == m_serial) {
            if (m_again && last->width) {
                show(last);
                continue;
            }
            if (m_playing && !m_runs && (!m_sound.stream || m_mute || m_sound.done)) { // nobody else starts the clock
                m_runs = true;
                m_since = Clock::now();
            }
            const double wait = due - now();
            if (m_playing && m_runs && wait <= 0.002)
                break;
            if (m_playing && m_runs)
                m_condition.wait_for(l, std::chrono::duration<double>(std::min(wait, 0.1)));
            else
                m_condition.wait_for(l, std::chrono::milliseconds(m_playing ? 50 : 1000));
        }
        if (m_quit || serial != m_serial)
            continue;
        const double late = now() - due;
        const bool behind = late > std::max(0.05, length * 1.2) || m_fresh; // m_fresh: the one before is not even on the screen
        // Too slow for long: leave out what no other picture is made from.
        if (late > 0.4)
            m_pictures.codec->skip_frame = AVDISCARD_NONREF, m_pictures.codec->skip_loop_filter = AVDISCARD_ALL;
        else if (late < 0.05)
            m_pictures.codec->skip_frame = AVDISCARD_DEFAULT;
        av_frame_unref(last);
        av_frame_move_ref(last, frame);
        if (behind && Clock::now() - drawn < std::chrono::milliseconds(400)) {
            m_left++;
            continue;
        }
        show(last);
        m_shown++;
    }
    l.unlock();
    sws_freeContext(sws);
    av_frame_free(&frame);
    av_frame_free(&last);
}

// Copies the picture into the window with the software renderer's own painter.
class Picture : public QSGRenderNode
{
public:
    explicit Picture(QQuickWindow *window) : m_window(window) { }
    void set(const QImage &image, const QRectF &item, double k)
    {
        // On whole pixels, so that it is copied and not scaled again.
        const auto whole = [k](double v) { return std::floor(v * k) / k; };
        const QSizeF size = QSizeF(image.size()) / k;
        m_image = image;
        m_place = QRectF(QPointF(whole((item.width() - size.width()) / 2), whole((item.height() - size.height()) / 2)), size);
        markDirty(DirtyMaterial | DirtyGeometry);
    }
    void render(const RenderState *state) override
    {
        auto *painter = static_cast<QPainter *>(m_window->rendererInterface()->getResource(m_window, QSGRendererInterface::PainterResource));
        if (!painter)
            return;
        if (state->clipRegion() && !state->clipRegion()->isEmpty())
            painter->setClipRegion(*state->clipRegion(), Qt::ReplaceClip);
        painter->setTransform(matrix()->toTransform());
        painter->setCompositionMode(QPainter::CompositionMode_Source);
        painter->drawImage(m_place, m_image);
    }
    RenderingFlags flags() const override { return BoundedRectRendering | OpaqueRendering; }
    QRectF rect() const override { return m_place; }
private:
    QQuickWindow *m_window;
    QImage m_image;
    QRectF m_place;
};

QSGNode *Film::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    QImage image;
    {
        const std::lock_guard l(m_mutex);
        image = m_image;
        m_fresh = false;
    }
    if (image.isNull()) {
        delete old;
        return nullptr;
    }
    auto *node = old ? static_cast<Picture *>(old) : new Picture(window());
    node->set(image, boundingRect(), window()->effectiveDevicePixelRatio());
    return node;
}

void Film::resize()
{
    const double k = window() ? window()->effectiveDevicePixelRatio() : 1;
    {
        const std::lock_guard l(m_mutex);
        const QSize pixels = (size() * k).toSize();
        if (pixels == m_pixels)
            return;
        m_pixels = pixels;
        m_again = true;
    }
    m_condition.notify_all();
}

void Film::geometryChange(const QRectF &now, const QRectF &before)
{
    QQuickItem::geometryChange(now, before);
    resize();
}

void Film::itemChange(ItemChange change, const ItemChangeData &data)
{
    QQuickItem::itemChange(change, data);
    if (change == ItemDevicePixelRatioHasChanged || change == ItemSceneChange)
        resize();
}

QVariantList Shelf::films() const
{
    QList<QFileInfo> found;
    for (const char *folder : {"Videos", "Movies", "Downloads", "Pictures"}) {
        QDirIterator it(QDir::homePath() + '/' + folder, {"*.mp4", "*.m4v", "*.mkv", "*.webm", "*.mov", "*.avi", "*.mpg", "*.mpeg", "*.ts", "*.ogv", "*.3gp"}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext() && found.size() < 2000)
            found << it.nextFileInfo();
    }
    std::sort(found.begin(), found.end(), [](const QFileInfo &a, const QFileInfo &b) { return a.lastModified() > b.lastModified(); });
    QVariantList out;
    for (const QFileInfo &f : std::as_const(found))
        out << QVariantMap{{"path", f.filePath()}, {"name", f.completeBaseName()}, {"folder", QDir(QDir::homePath()).relativeFilePath(f.path())},
            {"size", f.size()}, {"date", f.lastModified()}};
    return out;
}

// By name and size: a file that Files hands over has another place in here.
static QString key(const QString &file)
{
    const QFileInfo f(file);
    return "at/" + QCryptographicHash::hash((f.fileName() + '/' + QString::number(f.size())).toUtf8(), QCryptographicHash::Sha1).toHex().left(16);
}

QString Shelf::captions() const { return QSettings().value("captions").toString(); }
void Shelf::setCaptions(const QString &name) const { QSettings().setValue("captions", name); }

QString Shelf::voice() const { return QSettings().value("voice").toString(); }
void Shelf::setVoice(const QString &name) const { QSettings().setValue("voice", name); }

double Shelf::stoppedAt(const QString &file) const { return QSettings().value(key(file)).toDouble(); }

void Shelf::stopped(const QString &file, double at, double duration) const
{
    QSettings s;
    // Not worth it in a short one, at the beginning or in the last words.
    if (duration > 180 && at > 20 && at < duration - std::max(20.0, duration * 0.04))
        s.setValue(key(file), at);
    else
        s.remove(key(file));
}
