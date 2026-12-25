// SPDX-License-Identifier: GPL-2.0-or-later
#include "player.h"
#include "images.h"
#include "../media/media.h"
#include <QBuffer>
#include <QCollator>
#include <QCryptographicHash>
#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDir>
#include <QDirIterator>
#include <QGuiApplication>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLibrary>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <alsa/asoundlib.h>
#include <numeric>

static const QStringList SOUND_FILES{"*.mp3", "*.m4a", "*.m4b", "*.flac", "*.ogg", "*.oga", "*.opus", "*.wav", "*.aiff", "*.aif"};
static const QString SERVICE = "org.mpris.MediaPlayer2.elios", OBJECT = "/org/mpris/MediaPlayer2";

const Media *Media::load()
{
    static const Media *media = [] {
        const auto get = reinterpret_cast<const Media *(*)()>(QLibrary::resolve(qEnvironmentVariable("ELIOS_MEDIA", ELIOS_MEDIA_MODULE), "elios_media"));
        if (!get)
            qWarning("elios: the decoders (media.so) are missing");
        return get ? get() : nullptr;
    }();
    return media;
}

// ---- D-Bus. The interfaces' names and types are those of the MPRIS specification, version 2.2.

class MprisRoot : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(QString Identity READ identity CONSTANT)
    Q_PROPERTY(QString DesktopEntry READ desktopEntry CONSTANT)
    Q_PROPERTY(bool CanQuit READ yes CONSTANT)
    Q_PROPERTY(bool CanRaise READ no CONSTANT)
    Q_PROPERTY(bool HasTrackList READ no CONSTANT)
    Q_PROPERTY(QStringList SupportedUriSchemes READ none CONSTANT)
    Q_PROPERTY(QStringList SupportedMimeTypes READ none CONSTANT)
public:
    explicit MprisRoot(QObject *player) : QDBusAbstractAdaptor(player) {}
    QString identity() const { return "Music"; }
    QString desktopEntry() const { return "elios-music"; }
    bool yes() const { return true; }
    bool no() const { return false; }
    QStringList none() const { return {}; }
public slots:
    void Raise() {}
    void Quit() { QMetaObject::invokeMethod(qApp, &QCoreApplication::quit, Qt::QueuedConnection); }
};

class MprisPlayer : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ status)
    Q_PROPERTY(QVariantMap Metadata READ metadata)
    Q_PROPERTY(double Volume READ one CONSTANT)
    Q_PROPERTY(double Rate READ one CONSTANT)
    Q_PROPERTY(double MinimumRate READ one CONSTANT)
    Q_PROPERTY(double MaximumRate READ one CONSTANT)
    Q_PROPERTY(qlonglong Position READ position)
    Q_PROPERTY(bool CanGoNext READ can)
    Q_PROPERTY(bool CanGoPrevious READ can)
    Q_PROPERTY(bool CanPlay READ can)
    Q_PROPERTY(bool CanPause READ can)
    Q_PROPERTY(bool CanSeek READ can)
    Q_PROPERTY(bool CanControl READ yes CONSTANT)
public:
    explicit MprisPlayer(Player *player) : QDBusAbstractAdaptor(player), p(player) {}
    QString status() const { return p->file().isEmpty() ? "Stopped" : p->playing() ? "Playing" : "Paused"; }
    QVariantMap metadata() const
    {
        if (p->file().isEmpty())
            return {};
        return {{"mpris:trackid", QVariant::fromValue(QDBusObjectPath("/org/elios/track"))}, {"mpris:length", qlonglong(p->duration() * 1e6)},
            {"xesam:title", p->title()}, {"xesam:artist", QStringList{p->artist()}}, {"xesam:album", p->album()}};
    }
    double one() const { return 1; }
    qlonglong position() const { return qlonglong(p->position() * 1e6); }
    bool can() const { return !p->file().isEmpty(); }
    bool yes() const { return true; }
    QVariantMap all() const { return {{"PlaybackStatus", status()}, {"Metadata", metadata()}, {"CanGoNext", can()}, {"CanGoPrevious", can()}, {"CanPlay", can()}, {"CanPause", can()}, {"CanSeek", can()}}; }
public slots:
    void Next() { p->next(); }
    void Previous() { p->previous(); }
    void Pause() { p->pause(); }
    void PlayPause() { p->toggle(); }
    void Stop() { p->pause(); }
    void Play() { p->resume(); }
    void Seek(qlonglong by) { p->seek(p->position() + double(by) / 1e6); }
    void SetPosition(const QDBusObjectPath &, qlonglong to) { p->seek(double(to) / 1e6); }
    void OpenUri(const QString &) {}
signals:
    void Seeked(qlonglong position);
private:
    Player *p;
};

// ---- the player

Player::Player(QObject *parent) : QObject(parent)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    // Opened from Files while another Music is running: that one makes room.
    if (bus.interface() && bus.interface()->isServiceRegistered(SERVICE))
        bus.call(QDBusMessage::createMethodCall(SERVICE, OBJECT, "org.mpris.MediaPlayer2", "Quit"), QDBus::Block, 1000);
    new MprisRoot(this);
    auto *remote = new MprisPlayer(this);
    connect(this, &Player::sought, remote, [this, remote] { emit remote->Seeked(qlonglong(position() * 1e6)); });
    bus.registerObject(OBJECT, this, QDBusConnection::ExportAdaptors);
    if (bus.interface())
        bus.interface()->registerService(SERVICE, QDBusConnectionInterface::QueueService);
    connect(this, &Player::changed, this, &Player::announce);
    m_thread = std::thread(&Player::run, this);
}

Player::~Player()
{
    {
        const std::lock_guard lock(m_mutex);
        m_quit = true;
    }
    wake();
    m_thread.join();
}

void Player::announce()
{
    QDBusMessage m = QDBusMessage::createSignal(OBJECT, "org.freedesktop.DBus.Properties", "PropertiesChanged");
    m << QString("org.mpris.MediaPlayer2.Player") << findChild<MprisPlayer *>()->all() << QStringList();
    QDBusConnection::sessionBus().send(m);
}

bool Player::playing() const { const std::lock_guard lock(m_mutex); return m_playing; }
bool Player::shuffle() const { const std::lock_guard lock(m_mutex); return m_shuffle; }
QString Player::repeat() const { const std::lock_guard lock(m_mutex); return m_repeat; }
QString Player::problem() const { const std::lock_guard lock(m_mutex); return m_problem; }

QStringList Player::upNext() const
{
    const std::lock_guard lock(m_mutex);
    QStringList out;
    for (qsizetype i = m_at + 1; i < m_order.size() && out.size() < 50; i++)
        out << m_queue[m_order[i]];
    return out;
}

void Player::arrange(int first)
{
    m_order.resize(m_queue.size());
    std::iota(m_order.begin(), m_order.end(), 0);
    m_at = first;
    if (m_shuffle && !m_order.isEmpty()) {
        std::swap(m_order[0], m_order[first]); // this one now, the others in any order
        std::shuffle(m_order.begin() + 1, m_order.end(), *QRandomGenerator::global());
        m_at = 0;
    }
}

bool Player::step(int by, bool byItself)
{
    if (m_order.isEmpty())
        return false;
    if (byItself && m_repeat == "one")
        return true;
    const qsizetype to = m_at + by;
    if (to >= m_order.size() && byItself && m_repeat.isEmpty())
        return false; // the end
    m_at = int((to % m_order.size() + m_order.size()) % m_order.size());
    return true;
}

void Player::play(const QStringList &files, int first, bool shuffled)
{
    {
        const std::lock_guard lock(m_mutex);
        if (files.isEmpty())
            return;
        m_queue = files;
        if (shuffled) {
            m_shuffle = true;
            first = int(QRandomGenerator::global()->bounded(files.size()));
        }
        arrange(std::clamp<int>(first, 0, int(files.size()) - 1));
        m_load = m_playing = true;
        m_seek = -1;
        m_problem.clear();
    }
    wake();
}

void Player::toggle() { playing() ? pause() : resume(); }

void Player::pause()
{
    {
        const std::lock_guard lock(m_mutex);
        m_playing = false;
    }
    wake();
    emit changed();
}

void Player::resume()
{
    {
        const std::lock_guard lock(m_mutex);
        if (m_order.isEmpty())
            return;
        m_playing = true;
        m_problem.clear();
    }
    wake();
    emit changed();
}

void Player::next() { skip(1); }

void Player::skip(int count)
{
    {
        const std::lock_guard lock(m_mutex);
        if (!step(count, false))
            return;
        m_load = true;
        m_problem.clear();
    }
    wake();
}

void Player::previous()
{
    if (position() > 3)
        seek(0);
    else
        skip(-1);
}

void Player::seek(double seconds)
{
    {
        const std::lock_guard lock(m_mutex);
        if (!std::isfinite(seconds))
            return;
        m_seek = std::max(0.0, seconds);
        m_position = m_seek;
    }
    wake();
    emit sought();
}

void Player::setShuffle(bool on)
{
    {
        const std::lock_guard lock(m_mutex);
        if (m_shuffle == on)
            return;
        m_shuffle = on;
        if (m_at >= 0)
            arrange(m_order[m_at]);
    }
    emit changed();
}

void Player::setRepeat(const QString &how)
{
    {
        const std::lock_guard lock(m_mutex);
        m_repeat = how;
    }
    emit changed();
}

void Player::inBackground()
{
    // The compositor gives every app there 800, and the one in front 200 (compositor/apps.c).
    QFile f("/proc/self/oom_score_adj");
    if (f.open(QIODevice::WriteOnly))
        f.write(playing() ? "300" : "800");
}

void Player::tell() { QMetaObject::invokeMethod(this, &Player::changed, Qt::QueuedConnection); }

void Player::show(const QString &file, double duration)
{
    m_file = file;
    m_duration = duration;
    Tags t;
    if (Media::load() && !file.isEmpty())
        Media::load()->tags(file, &t);
    m_title = t.title.isEmpty() ? QFileInfo(file).completeBaseName() : t.title;
    m_artist = t.artist;
    m_album = t.album;
    emit changed();
}

void Player::run()
{
    constexpr int CHUNK = 4096;
    const Media *media = Media::load();
    std::vector<qint16> buffer(CHUNK * 2);
    std::unique_ptr<Decoder> sound;
    snd_pcm_t *pcm = nullptr;
    int rate = 0, failed = 0;
    qint64 done = 0; // frames of this file given to the device
    const auto heard = [&] {
        snd_pcm_sframes_t delay = 0;
        if (!pcm || snd_pcm_delay(pcm, &delay) < 0)
            delay = 0;
        return std::max<qint64>(0, done - std::max<qint64>(0, delay));
    };
    const auto release = [&](bool finish) { // the device; what wasn't heard comes again
        if (!pcm)
            return;
        if (!finish) {
            done = heard();
            if (sound)
                sound->seek(done);
        }
        snd_pcm_sframes_t left = 0;
        for (int i = 0; finish && i < 20 && snd_pcm_state(pcm) == SND_PCM_STATE_RUNNING && snd_pcm_delay(pcm, &left) >= 0 && left > 0; i++)
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        snd_pcm_drop(pcm);
        snd_pcm_close(pcm);
        pcm = nullptr;
    };
    const auto stop = [&](const QString &why) {
        const std::lock_guard lock(m_mutex);
        m_playing = false;
        m_problem = why;
        tell();
    };
    // The shell writes this file while Bluetooth headphones are the default device (headphones.cpp).
    const QString route = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/alsa/asoundrc";
    bool seamless = false, headphones = false;
    for (;;) {
        bool load, playing;
        double seek;
        QString file;
        {
            std::unique_lock lock(m_mutex);
            if (!m_playing && !m_load && m_seek < 0 && !m_quit && !pcm)
                m_condition.wait(lock, [this] { return m_playing || m_load || m_seek >= 0 || m_quit; });
            if (m_quit)
                break;
            load = std::exchange(m_load, false);
            seek = std::exchange(m_seek, -1);
            playing = m_playing;
            file = current();
        }
        if (load || (playing && !sound)) {
            if (pcm && !seamless)
                snd_pcm_drop(pcm), snd_pcm_prepare(pcm);
            seamless = false;
            QString error = tr("The decoders are missing from this system.");
            sound = media ? media->open(file, &error) : nullptr;
            done = 0;
            m_position = 0;
            const double duration = sound ? double(sound->length()) / sound->rate() : 0;
            QMetaObject::invokeMethod(this, [this, file, duration] { show(file, duration); }, Qt::QueuedConnection);
            if (!sound) {
                std::unique_lock lock(m_mutex);
                // On to the next; if none of them works, it ends.
                if (++failed >= m_queue.size() || !step(1, true) || m_repeat == "one") {
                    failed = 0;
                    lock.unlock();
                    stop(error);
                } else {
                    m_load = true;
                }
                continue;
            }
        }
        if (seek >= 0 && sound) {
            if (pcm)
                snd_pcm_drop(pcm), snd_pcm_prepare(pcm);
            done = qint64(std::min(seek, 1e6) * sound->rate());
            if (sound->length())
                done = std::min(done, sound->length());
            sound->seek(done);
            m_position = double(done) / sound->rate();
        }
        if (!playing) {
            release(false);
            continue;
        }
        if (pcm && QFile::exists(route) != headphones) {
            release(false);
            if (headphones) { // taken off: not suddenly aloud
                stop({});
                continue;
            }
        }
        if (pcm && rate != sound->rate())
            release(true);
        if (!pcm) {
            rate = sound->rate();
            headphones = QFile::exists(route);
            snd_config_update_free_global(); // or it goes by the old files
            int e = snd_pcm_open(&pcm, "default", SND_PCM_STREAM_PLAYBACK, SND_PCM_NONBLOCK);
            if (e >= 0)
                e = snd_pcm_set_params(pcm, SND_PCM_FORMAT_S16, SND_PCM_ACCESS_RW_INTERLEAVED, 2, unsigned(rate), 1, 500000);
            if (e < 0) {
                if (pcm)
                    snd_pcm_close(pcm);
                pcm = nullptr;
                stop(e == -EBUSY ? tr("Another app is using the speakers.") : tr("There is no sound device."));
                continue;
            }
        }
        const int n = sound->read(buffer.data(), CHUNK);
        if (n > 0) {
            failed = 0;
            for (int at = 0, stuck = 0; at < n;) {
                const snd_pcm_sframes_t w = snd_pcm_writei(pcm, buffer.data() + 2 * at, size_t(n - at));
                if (w == -EAGAIN && ++stuck < 20) {
                    snd_pcm_wait(pcm, 100);
                    continue;
                }
                if (w < 0 && snd_pcm_recover(pcm, int(w), 1) < 0) { // the headphones are gone
                    snd_pcm_close(pcm);
                    pcm = nullptr;
                    sound->seek(done);
                    stop({});
                    break;
                }
                stuck = 0;
                at += w > 0 ? int(w) : 0;
                done += w > 0 ? w : 0;
            }
            m_position = double(heard()) / rate;
            continue;
        }
        std::unique_lock lock(m_mutex);
        if (m_load)
            continue;
        // Nothing in it, though it could be opened. On repeat that would go round and round.
        if (done == 0 && (++failed >= m_queue.size() || m_repeat == "one")) {
            failed = 0;
            lock.unlock();
            sound.reset();
            stop(tr("There is no sound in this file."));
            continue;
        }
        if (step(1, true)) {
            m_load = seamless = true; // what is still in the device plays on into the next
        } else {
            m_at = 0;
            m_load = false;
            m_playing = false;
            lock.unlock();
            release(true);
            sound->seek(0);
            done = 0;
            m_position = 0;
            sound.reset();
            const QString first = [this] { const std::lock_guard l(m_mutex); return current(); }();
            QMetaObject::invokeMethod(this, [this, first] { show(first, 0); }, Qt::QueuedConnection);
        }
    }
    if (pcm) {
        snd_pcm_drop(pcm);
        snd_pcm_close(pcm);
    }
}

// ---- the songs

static QVariantMap describeFile(const QFileInfo &i)
{
    Tags t;
    if (Media::load())
        Media::load()->tags(i.filePath(), &t);
    return {{"path", i.filePath()}, {"title", t.title.isEmpty() ? i.completeBaseName() : t.title}, {"artist", t.artist}, {"album", t.album},
        {"albumArtist", t.albumArtist}, {"track", t.track}, {"disc", t.disc}, {"year", t.year}, {"seconds", t.seconds},
        {"stamp", QString::number(i.lastModified().toMSecsSinceEpoch()) + '/' + QString::number(i.size())}};
}

// Without accents, so that "Études" stands at E and is found by "etudes".
static QString plain(const QString &s)
{
    QString out = s.normalized(QString::NormalizationForm_KD);
    out.removeIf([](QChar c) { return c.category() == QChar::Mark_NonSpacing; });
    return out;
}

static QCollator collator()
{
    QCollator c;
    c.setCaseSensitivity(Qt::CaseInsensitive);
    c.setNumericMode(true); // "Track 9" before "Track 10"
    return c;
}

Songs::Songs(QObject *parent) : QObject(parent) { refresh(); }

Songs::~Songs()
{
    m_stop = true;
    if (m_thread.joinable())
        m_thread.join();
}

QVariantList Songs::albumsOf(const QVariantList &songs)
{
    const QCollator c = collator();
    QMap<QString, QVariantList> groups;
    for (const QVariant &v : songs) {
        const QVariantMap s = v.toMap();
        // Two albums called "Greatest Hits" are two if their artists, or folders, are.
        if (const QString album = s["album"].toString(); !album.isEmpty())
            groups[album.toLower() + '\n' + (s["albumArtist"].toString().isEmpty() ? QFileInfo(s["path"].toString()).path() : s["albumArtist"].toString().toLower())] << v;
    }
    QVariantList out;
    for (QVariantList &group : groups) {
        std::stable_sort(group.begin(), group.end(), [&](const QVariant &a, const QVariant &b) {
            const QVariantMap x = a.toMap(), y = b.toMap();
            const auto place = [](const QVariantMap &s) { return std::max(1, s["disc"].toInt()) * 10000 + s["track"].toInt(); };
            return place(x) != place(y) ? place(x) < place(y) : c.compare(x["path"].toString(), y["path"].toString()) < 0;
        });
        const QVariantMap first = group.first().toMap();
        QString artist = first["albumArtist"].toString();
        if (artist.isEmpty())
            artist = std::all_of(group.begin(), group.end(), [&](const QVariant &s) { return s.toMap()["artist"] == first["artist"]; }) ? first["artist"].toString() : tr("Various artists");
        out << QVariantMap{{"name", first["album"]}, {"artist", artist}, {"year", first["year"]}, {"path", first["path"]}, {"songs", group}};
    }
    std::stable_sort(out.begin(), out.end(), [&](const QVariant &a, const QVariant &b) { return c.compare(plain(a.toMap()["name"].toString()), plain(b.toMap()["name"].toString())) < 0; });
    return out;
}

void Songs::refresh()
{
    if (m_busy)
        return;
    if (m_thread.joinable())
        m_thread.join();
    m_busy = true;
    emit changed();
    m_thread = std::thread([this, known = m_known]() mutable {
        const QString cache = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/elios/music.json";
        if (QFile f(cache); known.isEmpty() && f.open(QIODevice::ReadOnly)) {
            const QJsonObject saved = QJsonDocument::fromJson(f.readAll()).object();
            for (auto it = saved.begin(); it != saved.end(); ++it)
                known[it.key()] = it->toObject().toVariantMap();
        }
        QHash<QString, QVariantMap> now;
        bool fresh = false;
        for (const char *folder : {"/Music", "/Downloads"}) {
            QDirIterator it(QDir::homePath() + folder, SOUND_FILES, QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
            while (it.hasNext() && !m_stop && now.size() < 20000) {
                const QFileInfo i = it.nextFileInfo();
                const QString stamp = QString::number(i.lastModified().toMSecsSinceEpoch()) + '/' + QString::number(i.size());
                const auto old = known.constFind(i.filePath());
                const bool same = old != known.cend() && old->value("stamp") == stamp;
                fresh |= !same;
                now[i.filePath()] = same ? *old : describeFile(i);
            }
        }
        if (m_stop)
            return;
        if (fresh || now.size() != known.size()) {
            QJsonObject save;
            for (auto it = now.cbegin(); it != now.cend(); ++it)
                save[it.key()] = QJsonObject::fromVariantMap(*it);
            QDir().mkpath(QFileInfo(cache).path());
            if (QSaveFile f(cache); f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(save).toJson(QJsonDocument::Compact)) > 0)
                f.commit();
        }
        QVariantList songs;
        for (const QVariantMap &s : std::as_const(now))
            songs << s;
        const QCollator c = collator();
        std::sort(songs.begin(), songs.end(), [&](const QVariant &a, const QVariant &b) {
            const QVariantMap x = a.toMap(), y = b.toMap();
            const int d = c.compare(plain(x["title"].toString()), plain(y["title"].toString()));
            return d ? d < 0 : x["path"].toString() < y["path"].toString();
        });
        const QVariantList albums = albumsOf(songs);
        QMetaObject::invokeMethod(this, [this, songs, albums, now] {
            m_busy = false;
            m_songs = songs;
            m_albums = albums;
            m_known = now;
            emit changed();
        }, Qt::QueuedConnection);
    });
}

QVariantList Songs::search(const QString &text) const
{
    const QStringList words = plain(text.simplified()).split(' ', Qt::SkipEmptyParts);
    if (words.isEmpty())
        return m_songs;
    QVariantList out;
    for (const QVariant &v : m_songs) {
        const QVariantMap s = v.toMap();
        const QString all = plain(s["title"].toString() + ' ' + s["artist"].toString() + ' ' + s["album"].toString());
        if (std::all_of(words.begin(), words.end(), [&](const QString &w) { return all.contains(w, Qt::CaseInsensitive); }))
            out << v;
    }
    return out;
}

QStringList Songs::beside(const QString &file) const
{
    const QDir folder = QFileInfo(file).dir();
    QStringList names = folder.entryList(SOUND_FILES, QDir::Files | QDir::Readable);
    std::sort(names.begin(), names.end(), collator());
    QStringList out;
    for (const QString &n : std::as_const(names))
        out << folder.filePath(n);
    return out.contains(file) ? out : QStringList{file};
}

QVariantMap Songs::describe(const QString &file) const
{
    const auto it = m_known.constFind(file);
    return it != m_known.cend() ? *it : describeFile(QFileInfo(file));
}

QImage CoverProvider::requestImage(const QString &id, QSize *size, const QSize &requested)
{
    const QString file = QUrl::fromPercentEncoding(id.section('/', 1).toUtf8()); // RRGGBB/PATH
    const auto read = [&](QIODevice *from) {
        QImageReader reader(from);
        reader.setDecideFormatFromContent(true);
        const QSize real = reader.size();
        if (!real.isValid() || real.width() > 8192 || real.height() > 8192)
            return QImage();
        if (requested.width() > 0)
            reader.setScaledSize(real.scaled(requested.width(), requested.width(), Qt::KeepAspectRatioByExpanding));
        return reader.read();
    };
    QImage out;
    if (Media::load()) {
        QByteArray data = Media::load()->cover(file);
        if (QBuffer b(&data); !data.isEmpty() && b.open(QIODevice::ReadOnly))
            out = read(&b);
    }
    if (out.isNull()) {
        const QDir folder = QFileInfo(file).dir();
        for (const QString &n : folder.entryList({"cover.*", "folder.*", "front.*"}, QDir::Files | QDir::Readable))
            if (QFile f(folder.filePath(n)); out.isNull() && f.open(QIODevice::ReadOnly))
                out = read(&f);
    }
    if (out.isNull()) { // no picture is not an error: a dot, which Cover.qml knows
        out = QImage(1, 1, QImage::Format_ARGB32_Premultiplied);
        out.fill(Qt::transparent);
    } else {
        out = inDots(out, QColor('#' + id.section('/', 0, 0)));
    }
    if (size)
        *size = out.size();
    return out;
}

#include "player.moc"
