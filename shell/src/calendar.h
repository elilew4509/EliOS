// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "feeds.h"
#include <QDateTime>
#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>
#include <QVariantList>

// The user's appointments, in ~/Documents/Calendar.ics, a file that other calendars can read.
// Times are local: 9 o'clock stays 9 o'clock in another time zone.
// Beside them, read-only, what the calendars hold that the user follows (feeds.h).
class Calendar : public QObject {
    Q_OBJECT
    Q_PROPERTY(int serial READ serial NOTIFY changed) // read it in a binding to follow changes
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    Q_PROPERTY(QVariantList feeds READ feeds NOTIFY changed)
public:
    struct Event {
        QString uid, title, notes, repeat; // repeat: "", daily, weekly, monthly, yearly
        QDate date, until;
        QTime start, end;                  // no start: all day
        int days = 1, colour = 0, remind = -1; // remind: minutes before, -1 never
        QString raw;                       // as it was in the file; kept until the event is edited
        // The finer parts of a repetition, which this app shows and keeps but doesn't edit.
        QString rule;                      // the whole RRULE
        int interval = 1;
        QList<int> weekdays;               // 1 to 7; 22: the second Tuesday; -15: the last Friday
        QList<QDate> except;
        QString place, link, feed;         // feed: the id of the followed calendar it is from
        bool startsOn(QDate day) const;
        bool covers(QDate day) const;
    };
    explicit Calendar(QObject *parent = nullptr);
    static Calendar *shared(); // one for the whole program
    int serial() const { return m_serial; }
    QString problem() const { return m_problem; }
    Q_INVOKABLE QVariantList on(const QString &day) const; // 2026-12-24; all-day ones first, then by time
    Q_INVOKABLE QVariantList find(const QString &text, const QString &from) const; // the next day of each, at most 5; within a year
    Q_INVOKABLE QVariantList month(const QString &first) const; // 42 days: the colours of each day's events, at most 4
    Q_INVOKABLE QString save(const QVariantMap &event);  // error text or ""
    Q_INVOKABLE QString remove(const QString &uid);
    Q_INVOKABLE void refresh(); // read the file again if another program changed it
    // Calendars of others: id, name, shown, address, colour, remind, on, problem, got (ms), count.
    QVariantList feeds() const;
    Q_INVOKABLE QString follow(const QVariantMap &feed); // a new one without an id; error text or ""
    Q_INVOKABLE QString unfollow(const QString &id);
    Q_INVOKABLE void update(int minutes); // fetch those that are older
    Q_INVOKABLE int count(const QString &file) const;     // of the events in an .ics file; -1 if it is none
    Q_INVOKABLE QString take(const QString &file);        // add them to the user's own
    QList<Event> due(const QDateTime &after, const QDateTime &until) const; // whose reminders fall in this time

    static QList<Event> parse(const QByteArray &ics, QByteArray *rest = nullptr);
    static QByteArray write(const QList<Event> &events, const QByteArray &rest = {});

signals:
    void changed();

private:
    QString commit(const QList<Event> &events);
    void readFeeds();
    QString m_path, m_problem;
    QList<Event> m_events, m_others; // m_others: of the followed calendars
    QList<Feed> m_feeds;
    QHash<QString, int> m_counts;
    QString m_state;     // of the files of the followed calendars
    QFileSystemWatcher m_watcher;
    QTimer m_settle;
    QByteArray m_rest;   // lines of the file that are not events
    QDateTime m_read;
    qint64 m_size = -1;
    int m_serial = 0;
};
