// SPDX-License-Identifier: GPL-2.0-or-later
#include "alarms.h"
#include "config.h"
#include <QSocketNotifier>
#include <algorithm>
#include <ctime>
#include <sys/timerfd.h>
#include <unistd.h>
#include <utility>

static constexpr int LATE = 300; // seconds after which an alarm is reported instead of rung

QVariantMap Alarms::parse(const QString &line)
{
    const QTime time = QTime::fromString(line.section('|', 1, 1), "HH:mm");
    const int id = line.section('|', 0, 0).toInt();
    if (id <= 0 || !time.isValid())
        return {};
    QString days;
    for (int d = 1; d <= 7; d++)
        if (line.section('|', 2, 2).contains(QChar('0' + d)))
            days += QChar('0' + d);
    return {{"id", id}, {"time", time.toString("HH:mm")}, {"days", days}, {"on", line.section('|', 3, 3) == "on"}, {"label", line.section('|', 4)}};
}

QString Alarms::write(const QVariantMap &a)
{
    return QStringList{a["id"].toString(), a["time"].toString(), a["days"].toString(), a["on"].toBool() ? "on" : "off",
        a["label"].toString().simplified().left(80)}.join('|');
}

QDateTime Alarms::nextRing(const QVariantMap &alarm, const QDateTime &after)
{
    const QString days = alarm["days"].toString();
    const QTime time = QTime::fromString(alarm["time"].toString(), "HH:mm");
    for (int i = 0; i <= 8 && time.isValid(); i++) {
        const QDate day = after.date().addDays(i);
        if (!days.isEmpty() && !days.contains(QChar('0' + day.dayOfWeek())))
            continue;
        // In the hour that is left out in spring, Qt moves it to the hour after.
        if (const QDateTime t(day, time); t > after)
            return t;
    }
    return {};
}

Alarms::Alarms(QObject *parent) : QObject(parent)
{
    m_timer.setSingleShot(true);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, [this] { check(QDateTime::currentDateTime()); });
    connect(Config::shared(), &Config::updated, this, [this](const QString &key) {
        if (key == "timeZone")
            m_last = {}; // what the new clock has passed did not happen
        if (key == "alarms" || key == "timerEnd" || key == "timeZone") {
            schedule();
            emit changed();
        }
    });
}

void Alarms::setWatching(bool on)
{
    if (m_watching == on)
        return;
    m_watching = on;
    m_calendar = on ? Calendar::shared() : nullptr;
    m_last = QDateTime::currentDateTime();
    schedule();
    watchClock();
    emit changed();
}

static qint64 sinceStart()
{
    timespec real, start;
    clock_gettime(CLOCK_REALTIME, &real);
    clock_gettime(CLOCK_BOOTTIME, &start); // counts sleep, too
    return (real.tv_sec - start.tv_sec) * 1000 + (real.tv_nsec - start.tv_nsec) / 1000000;
}

void Alarms::watchClock()
{
    if (!m_watching || m_clock >= 0 || (m_clock = timerfd_create(CLOCK_REALTIME, TFD_NONBLOCK | TFD_CLOEXEC)) < 0)
        return;
    connect(new QSocketNotifier(m_clock, QSocketNotifier::Read, this), &QSocketNotifier::activated, this, &Alarms::clockChanged);
    clockChanged();
}

void Alarms::clockChanged()
{
    uint64_t times;
    [[maybe_unused]] const ssize_t n = read(m_clock, &times, sizeof(times)); // ECANCELED, once for each change
    const itimerspec never{{}, {4102444800, 0}}; // 2100
    timerfd_settime(m_clock, TFD_TIMER_ABSTIME | TFD_TIMER_CANCEL_ON_SET, &never, nullptr);
    const qint64 offset = sinceStart(), by = offset - std::exchange(m_offset, offset);
    if (by == offset || std::abs(by) < 1500) // the first time, or after a sleep
        return;
    // The timer and the stopwatch go by the time that passes, not by the clock.
    for (const char *name : {"timerEnd", "stopwatchStart"})
        if (const double at = Config::shared()->value(name).toDouble(); at > 0)
            Config::shared()->set(name, at + double(by));
    emit clockSet();
    check(QDateTime::currentDateTime());
}

QVariantList Alarms::list() const
{
    QVariantList out;
    for (const QString &line : Config::shared()->value("alarms").toStringList())
        if (const QVariantMap a = parse(line); !a.isEmpty())
            out << a;
    std::stable_sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) { return a.toMap()["time"].toString() < b.toMap()["time"].toString(); });
    return out;
}

QDateTime Alarms::next() const
{
    const QDateTime now = QDateTime::currentDateTime();
    QDateTime first = m_snoozed;
    const auto consider = [&](const QDateTime &t) {
        if (t.isValid() && (!first.isValid() || t < first))
            first = t;
    };
    for (const QVariant &a : list())
        if (a.toMap()["on"].toBool())
            consider(nextRing(a.toMap(), now));
    if (const qint64 end = qint64(Config::shared()->value("timerEnd").toDouble()); end > 0)
        consider(QDateTime::fromMSecsSinceEpoch(end));
    return first;
}

void Alarms::save(const QVariantMap &alarm)
{
    QStringList lines = Config::shared()->value("alarms").toStringList();
    QVariantMap a = alarm;
    int highest = 0;
    qsizetype at = -1;
    for (qsizetype i = 0; i < lines.size(); i++) {
        const int id = parse(lines[i])["id"].toInt();
        highest = std::max(highest, id);
        if (id > 0 && id == a["id"].toInt())
            at = i;
    }
    if (at < 0)
        a["id"] = highest + 1;
    if (at < 0)
        lines << write(a);
    else
        lines[at] = write(a);
    Config::shared()->set("alarms", lines);
}

void Alarms::remove(int id)
{
    QStringList lines = Config::shared()->value("alarms").toStringList();
    lines.removeIf([id](const QString &l) { return parse(l)["id"].toInt() == id; });
    Config::shared()->set("alarms", lines);
}

void Alarms::schedule()
{
    if (!m_watching)
        return;
    // Once a minute, on the minute, together with the clock in the status bar: a clock that is set
    // meanwhile, and a file that another program wrote, are noticed then.
    const QDateTime now = QDateTime::currentDateTime();
    qint64 wait = 60000 - now.toMSecsSinceEpoch() % 60000 + 15;
    if (const qint64 end = qint64(Config::shared()->value("timerEnd").toDouble()); end > 0)
        wait = std::min(wait, end - now.toMSecsSinceEpoch() + 5);
    m_timer.start(int(std::clamp<qint64>(wait, 0, 60100)));
}

void Alarms::check(const QDateTime &now)
{
    const QDateTime last = m_last;
    m_last = now;
    const auto report = [&](const QString &kind, const QString &label, const QDateTime &t) {
        if (t.secsTo(now) > LATE)
            emit missed(kind, label, t);
        else
            emit ringing(kind, label, t);
    };
    if (const qint64 end = qint64(Config::shared()->value("timerEnd").toDouble()); end > 0 && end <= now.toMSecsSinceEpoch()) {
        Config::shared()->set("timerEnd", 0.0);
        report("timer", {}, QDateTime::fromMSecsSinceEpoch(end));
    }
    // A clock that jumped by more than a day was set, for instance by the network after a start.
    if (last.isValid() && last < now && last.secsTo(now) < 86400) {
        QStringList lines = Config::shared()->value("alarms").toStringList();
        bool off = false;
        for (QString &line : lines) {
            QVariantMap a = parse(line);
            const QDateTime t = a["on"].toBool() ? nextRing(a, last) : QDateTime();
            if (!t.isValid() || t > now)
                continue;
            if (a["days"].toString().isEmpty()) {
                a["on"] = false;
                line = write(a);
                off = true;
            }
            report("alarm", a["label"].toString(), t);
        }
        if (off)
            Config::shared()->set("alarms", lines);
        if (m_calendar) {
            m_calendar->refresh();
            for (const Calendar::Event &e : m_calendar->due(last, now))
                emit reminder(e.title, QDateTime(e.date, e.start.isValid() ? e.start : QTime(0, 0)), !e.start.isValid());
        }
    }
    if (m_snoozed.isValid() && m_snoozed <= now) {
        const QDateTime t = std::exchange(m_snoozed, {});
        report("alarm", m_snoozedLabel, t);
    }
    schedule();
    emit changed();
}

void Alarms::ring(bool again) { m_chime.start(again); }
void Alarms::silence() { m_chime.stop(); }

void Alarms::snooze(int minutes, const QString &label)
{
    const QDateTime t = QDateTime::currentDateTime().addSecs(minutes * 60);
    m_snoozed = QDateTime(t.date(), QTime(t.time().hour(), t.time().minute()));
    m_snoozedLabel = label;
    emit changed();
}
