// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QDateTime>
#include <QObject>
#include <QVariantList>

// The user's appointments, in ~/Documents/Calendar.ics, a file that other calendars can read.
// Times are local: 9 o'clock stays 9 o'clock in another time zone.
class Calendar : public QObject {
    Q_OBJECT
    Q_PROPERTY(int serial READ serial NOTIFY changed) // read it in a binding to follow changes
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
public:
    struct Event {
        QString uid, title, notes, repeat; // repeat: "", daily, weekly, monthly, yearly
        QDate date, until;
        QTime start, end;                  // no start: all day
        int days = 1, colour = 0, remind = -1; // remind: minutes before, -1 never
        QString raw;                       // as it was in the file; kept until the event is edited
        bool startsOn(QDate day) const;
        bool covers(QDate day) const;
    };
    explicit Calendar(QObject *parent = nullptr);
    int serial() const { return m_serial; }
    QString problem() const { return m_problem; }
    Q_INVOKABLE QVariantList on(const QString &day) const; // 2026-12-24; all-day ones first, then by time
    Q_INVOKABLE QVariantList month(const QString &first) const; // 42 days: the colours of each day's events, at most 4
    Q_INVOKABLE QString save(const QVariantMap &event);  // error text or ""
    Q_INVOKABLE QString remove(const QString &uid);
    Q_INVOKABLE void refresh(); // read the file again if another program changed it
    QList<Event> due(const QDateTime &after, const QDateTime &until) const; // whose reminders fall in this time

    static QList<Event> parse(const QByteArray &ics, QByteArray *rest = nullptr);
    static QByteArray write(const QList<Event> &events, const QByteArray &rest = {});

signals:
    void changed();

private:
    QString commit(const QList<Event> &events);
    QString m_path, m_problem;
    QList<Event> m_events;
    QByteArray m_rest;   // lines of the file that are not events
    QDateTime m_read;
    qint64 m_size = -1;
    int m_serial = 0;
};
