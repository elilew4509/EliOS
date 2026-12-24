// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QObject>
#include <QQuickImageProvider>
#include <QStringList>
#include <QVariantList>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

// Plays a queue of files. A thread of its own decodes and writes to ALSA's default device, which
// is the speakers, or Bluetooth headphones while they are connected. Paused, it lets go of the
// device, so that other apps and alarms can use it. Also a player for D-Bus (MPRIS), through
// which the shell shows and steers it.
class Player : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString file READ file NOTIFY changed) // "" while there is nothing
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString artist READ artist NOTIFY changed)
    Q_PROPERTY(QString album READ album NOTIFY changed)
    Q_PROPERTY(bool playing READ playing NOTIFY changed)
    Q_PROPERTY(double duration READ duration NOTIFY changed) // seconds
    Q_PROPERTY(QStringList upNext READ upNext NOTIFY changed)
    Q_PROPERTY(bool shuffle READ shuffle WRITE setShuffle NOTIFY changed)
    Q_PROPERTY(QString repeat READ repeat WRITE setRepeat NOTIFY changed) // "", all, one
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
public:
    explicit Player(QObject *parent = nullptr);
    ~Player() override;
    QString file() const { return m_file; }
    QString title() const { return m_title; }
    QString artist() const { return m_artist; }
    QString album() const { return m_album; }
    bool playing() const;
    double duration() const { return m_duration; }
    QStringList upNext() const; // at most 50
    bool shuffle() const;
    void setShuffle(bool on);
    QString repeat() const;
    void setRepeat(const QString &how);
    QString problem() const;
    Q_INVOKABLE double position() const { return m_position; } // no signal; ask while showing it
    Q_INVOKABLE void play(const QStringList &files, int first, bool shuffled = false);
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void resume();
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous(); // the start of this one, or the one before
    Q_INVOKABLE void skip(int count); // forward in upNext
    Q_INVOKABLE void seek(double seconds);
    Q_INVOKABLE void inBackground(); // not the first to go there when memory is short, if it plays

signals:
    void changed();
    void sought();

private:
    void run();
    void arrange(int first);       // these four with the lock held
    bool step(int by, bool byItself);
    QString current() const { return m_at >= 0 && m_at < m_order.size() ? m_queue[m_order[m_at]] : QString(); }
    void wake() { m_condition.notify_one(); }
    void tell();
    void show(const QString &file, double duration);
    void announce();
    mutable std::mutex m_mutex;
    std::condition_variable m_condition;
    QStringList m_queue;
    QList<int> m_order;
    int m_at = -1;
    bool m_playing = false, m_load = false, m_quit = false, m_shuffle = false;
    double m_seek = -1;
    QString m_repeat, m_problem;
    std::atomic<double> m_position{0};
    double m_duration = 0;
    QString m_file, m_title, m_artist, m_album;
    std::thread m_thread;
};

// The songs in ~/Music and ~/Downloads. What their tags say is kept, so that only new files are read.
class Songs : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList songs READ songs NOTIFY changed) // by title
    Q_PROPERTY(QVariantList albums READ albums NOTIFY changed) // by name; each with its songs in order
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
public:
    explicit Songs(QObject *parent = nullptr);
    ~Songs() override;
    QVariantList songs() const { return m_songs; }
    QVariantList albums() const { return m_albums; }
    bool busy() const { return m_busy; }
    Q_INVOKABLE void refresh();
    Q_INVOKABLE QVariantList search(const QString &text) const;
    Q_INVOKABLE QStringList beside(const QString &file) const; // the sound files of its folder, in order
    Q_INVOKABLE QVariantMap describe(const QString &file) const;
    static QVariantList albumsOf(const QVariantList &songs);

signals:
    void changed();

private:
    QVariantList m_songs, m_albums;
    QHash<QString, QVariantMap> m_known;
    bool m_busy = false;
    std::atomic<bool> m_stop{false};
    std::thread m_thread;
};

class CoverProvider : public QQuickImageProvider {
public:
    CoverProvider() : QQuickImageProvider(Image, ForceAsynchronousImageLoading) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &requested) override;
};
