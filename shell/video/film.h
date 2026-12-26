// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QImage>
#include <QQuickItem>
#include <QVariantList>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <thread>
#include <vector>

struct AVFormatContext;
struct AVCodecContext;
struct AVPacket;
struct AVStream;

// A film on the screen. One thread reads the file, one decodes and plays the sound, one decodes the pictures and scales them to
// just the pixels that are there. The sound sets the time; a picture that comes too late is left out, not shown later.
class Film : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QString file READ file WRITE setFile NOTIFY changed)
    Q_PROPERTY(bool playing READ playing NOTIFY changed)
    Q_PROPERTY(bool ended READ ended NOTIFY changed)
    Q_PROPERTY(double duration READ duration NOTIFY changed) // seconds; 0 if not known
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    Q_PROPERTY(QString silence READ silence NOTIFY changed)  // why there is no sound, if there should be
    Q_PROPERTY(QStringList captions READ captions NOTIFY changed) // the subtitles there are: in the film, or beside it as .srt, .vtt or .ass
    Q_PROPERTY(QStringList voices READ voices NOTIFY changed) // the tracks of sound: languages, or a commentary
    Q_PROPERTY(int voice READ voice NOTIFY changed)          // the one that is heard; -1: none
public:
    explicit Film(QQuickItem *parent = nullptr);
    ~Film() override;
    QString file() const { return m_file; }
    void setFile(const QString &file);
    bool playing() const;
    bool ended() const;
    double duration() const;
    QString problem() const;
    QString silence() const;
    QStringList captions() const;
    QStringList voices() const;
    int voice() const;
    Q_INVOKABLE void setVoice(int track);
    Q_INVOKABLE QString words(int track) const; // what is said now; no signal either
    Q_INVOKABLE double position() const; // no signal; ask while showing it
    Q_INVOKABLE void seek(double seconds);
    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE QString figures() const; // pictures shown and left out

signals:
    void changed();

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    void geometryChange(const QRectF &now, const QRectF &before) override;
    void itemChange(ItemChange change, const ItemChangeData &data) override;

private:
    using Clock = std::chrono::steady_clock;
    struct Packet { AVPacket *data; int serial; };
    struct Queue {
        std::deque<Packet> packets;
        qint64 bytes = 0;
        AVStream *stream = nullptr;
        AVCodecContext *codec = nullptr;
        bool done = true; // all of it is played
    };
    struct Cue { double from, to; QString text; };
    struct Captions { QString name; AVStream *stream; AVCodecContext *codec; std::multimap<double, Cue> cues; };
    struct Voice { QString name; AVStream *stream; };
    void close();
    void findVoices();
    static QString nameOf(const AVStream *s); // its title or language, or nothing
    void addCaptions(AVFormatContext *format, const QString &name);
    void addCue(Captions &c, AVPacket *p, double begin);
    void readBeside();
    void read();
    void hear();
    void see();
    void resize();
    void tell();
    void clear(Queue &q);
    AVPacket *take(Queue &q, int *serial, std::unique_lock<std::mutex> &lock); // null: at the end, or not of this serial, or quitting
    double now() const; // these with the lock held
    void finished(Queue &q);
    bool starved() const { return (m_sound.stream && m_sound.packets.empty()) || (m_pictures.stream && m_pictures.packets.empty()); } // a file with sound and pictures far apart
    bool open(QString *why);

    QString m_file;
    mutable std::mutex m_mutex;
    std::condition_variable m_condition;
    std::thread m_reader, m_ears, m_eyes;
    AVFormatContext *m_format = nullptr;
    Queue m_sound, m_pictures;
    std::vector<Captions> m_captions; // only the reader changes it, with the lock
    std::vector<Voice> m_voices;      // changed only before the film begins, and after its end
    AVCodecContext *m_other = nullptr; // the decoder of a voice just chosen, until the thread with the sound takes it
    bool m_quit = false, m_playing = false, m_ended = false, m_eof = false, m_wanted = false, m_mute = false, m_again = false, m_fresh = false, m_runs = false;
    int m_serial = 0;            // counts the seeks; what is older is thrown away
    double m_target = 0, m_time = 0, m_duration = 0, m_begin = 0;
    Clock::time_point m_since;   // when it was m_time
    QString m_problem, m_silence;
    QSize m_pixels;              // of the item
    QImage m_image;
    int m_shown = 0, m_left = 0, m_turn = 0;
};

// The films in the user's folders, and where each was stopped.
class Shelf : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    Q_INVOKABLE QVariantList films() const; // the latest first
    Q_INVOKABLE double stoppedAt(const QString &file) const; // seconds, or 0
    Q_INVOKABLE QString captions() const; // which subtitles were chosen last; empty: none
    Q_INVOKABLE void setCaptions(const QString &name) const;
    Q_INVOKABLE QString voice() const; // the same for the sound
    Q_INVOKABLE void setVoice(const QString &name) const;
    Q_INVOKABLE void stopped(const QString &file, double at, double duration) const;
};
