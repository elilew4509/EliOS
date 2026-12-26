// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "calendar.h"
#include "chime.h"
#include <QDateTime>
#include <QTimer>
#include <QVariantMap>

// Alarms, the timer and the calendar's reminders. They are settings, so the Clock app only writes
// them; the shell, which is always there, watches the time and rings.
class Alarms : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool watching READ watching WRITE setWatching NOTIFY changed) // for the shell
    Q_PROPERTY(QVariantList list READ list NOTIFY changed)
    Q_PROPERTY(QDateTime next READ next NOTIFY changed) // the next alarm or end of the timer; invalid if none
public:
    explicit Alarms(QObject *parent = nullptr);
    bool watching() const { return m_watching; }
    void setWatching(bool on);
    QVariantList list() const; // by time of day
    QDateTime next() const;
    Q_INVOKABLE void save(const QVariantMap &alarm); // an id of 0 is a new one
    Q_INVOKABLE void remove(int id);
    Q_INVOKABLE void ring(bool again);
    Q_INVOKABLE void silence();
    Q_INVOKABLE void snooze(int minutes, const QString &label);

    // One alarm is a line: "id|07:30|12345|on|label"; days 1 is Monday, none means once.
    static QVariantMap parse(const QString &line);
    static QString write(const QVariantMap &alarm);
    static QDateTime nextRing(const QVariantMap &alarm, const QDateTime &after);
    void check(const QDateTime &now); // public for the tests

signals:
    void changed();
    void clockSet(); // by the network or by hand, not by the time that passes
    void ringing(const QString &kind, const QString &label, const QDateTime &time); // alarm or timer
    void missed(const QString &kind, const QString &label, const QDateTime &time);
    void reminder(const QString &title, const QDateTime &start, bool allDay);

private:
    void schedule();
    void watchClock();
    void clockChanged();
    int m_clock = -1;     // a timer of the kernel that never rings, but tells when the clock is set
    qint64 m_offset = 0;  // the clock, less the time since the start: changes only then
    bool m_watching = false;
    QDateTime m_last, m_snoozed;
    QString m_snoozedLabel;
    QTimer m_timer;
    Chime m_chime;
    Calendar *m_calendar = nullptr; // while watching
};
