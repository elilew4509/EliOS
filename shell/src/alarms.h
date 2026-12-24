// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "calendar.h"
#include "chime.h"
#include <QDateTime>
#include <QTimer>
#include <QVariantMap>
#include <memory>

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
    void ringing(const QString &kind, const QString &label, const QDateTime &time); // alarm or timer
    void missed(const QString &kind, const QString &label, const QDateTime &time);
    void reminder(const QString &title, const QDateTime &start, bool allDay);

private:
    void schedule();
    bool m_watching = false;
    QDateTime m_last, m_snoozed;
    QString m_snoozedLabel;
    QTimer m_timer;
    Chime m_chime;
    std::unique_ptr<Calendar> m_calendar;
};
