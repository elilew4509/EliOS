// SPDX-License-Identifier: GPL-2.0-or-later
#include "calendar.h"
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QTimeZone>
#include <QUuid>
#include <algorithm>

static const QStringList REPEATS{"daily", "weekly", "monthly", "yearly"};

bool Calendar::Event::startsOn(QDate day) const
{
    if (day == date)
        return true;
    if (repeat.isEmpty() || day < date || (until.isValid() && day > until))
        return false;
    if (repeat == "daily")
        return true;
    if (repeat == "weekly")
        return date.daysTo(day) % 7 == 0;
    // The 31st, and 29 February, are skipped where there are none, as iCalendar has it.
    return day.day() == date.day() && (repeat == "monthly" || day.month() == date.month());
}

bool Calendar::Event::covers(QDate day) const
{
    for (int i = 0; i < days; i++)
        if (startsOn(day.addDays(-i)))
            return true;
    return false;
}

static QString unescaped(const QString &s)
{
    QString out;
    for (qsizetype i = 0; i < s.size(); i++) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            const QChar c = s[++i];
            out += c == 'n' || c == 'N' ? QChar('\n') : c;
        } else {
            out += s[i];
        }
    }
    return out;
}

static QByteArray line(const QString &name, QString value, bool text = true)
{
    if (text)
        value.replace('\\', "\\\\").replace(';', "\\;").replace(',', "\\,").replace("\r", "").replace('\n', "\\n");
    // Lines are folded at 75 bytes, never inside a character.
    const QByteArray all = (name + ':' + value).toUtf8();
    QByteArray out;
    qsizetype at = 0;
    while (at < all.size()) {
        qsizetype n = std::min<qsizetype>(at ? 74 : 75, all.size() - at);
        while (at + n < all.size() && n > 1 && (uchar(all[at + n]) & 0xc0) == 0x80)
            n--;
        out += (at ? " " : "") + all.mid(at, n) + "\r\n";
        at += n;
    }
    return out;
}

// A moment as local time. Written by others it may be in UTC or in a named zone.
static QDateTime moment(const QString &parameters, const QString &value)
{
    const QDate date = QDate::fromString(value.left(8), "yyyyMMdd");
    if (value.size() < 15)
        return date.startOfDay();
    const QTime time = QTime::fromString(value.mid(9, 6), "HHmmss");
    if (value.endsWith('Z'))
        return QDateTime(date, time, QTimeZone::UTC).toLocalTime();
    const qsizetype at = parameters.indexOf("TZID=");
    if (at >= 0) {
        const QTimeZone zone(parameters.mid(at + 5).section(';', 0, 0).remove('"').toUtf8());
        if (zone.isValid())
            return QDateTime(date, time, zone).toLocalTime();
    }
    return QDateTime(date, time);
}

QList<Calendar::Event> Calendar::parse(const QByteArray &ics, QByteArray *rest)
{
    QString text = QString::fromUtf8(ics);
    text.replace("\r\n", "\n").replace("\n ", "").replace("\n\t", "");
    QList<Event> out;
    Event e;
    bool inside = false, alarm = false, endIsDate = false;
    QDateTime end;
    for (const QString &l : text.split('\n', Qt::SkipEmptyParts)) {
        if (l == "BEGIN:VEVENT") {
            e = {};
            end = {};
            inside = true;
            alarm = endIsDate = false;
        }
        if (!inside) {
            if (rest && !l.startsWith("BEGIN:VCALENDAR") && !l.startsWith("END:VCALENDAR") && !l.startsWith("VERSION:") && !l.startsWith("PRODID:"))
                *rest += line(l.section(':', 0, 0), l.section(':', 1), false);
            continue;
        }
        const QString head = l.section(':', 0, 0), value = l.section(':', 1), name = head.section(';', 0, 0).toUpper();
        e.raw += QString::fromUtf8(line(head, value, false));
        if (l == "BEGIN:VALARM") {
            alarm = true;
        } else if (l == "END:VALARM") {
            alarm = false;
        } else if (alarm) {
            if (name == "TRIGGER" && e.remind < 0) {
                // -PT15M, -P1D, PT0S. Reminders after the start don't exist here.
                int minutes = 0, number = 0;
                for (const QChar c : value) {
                    if (c.isDigit()) {
                        number = std::min(number * 10 + c.digitValue(), 100000);
                        continue;
                    }
                    minutes += c == 'W' ? number * 10080 : c == 'D' ? number * 1440 : c == 'H' ? number * 60 : c == 'M' ? number : 0;
                    number = 0;
                }
                if (value.startsWith('-') || !minutes)
                    e.remind = std::min(minutes, 40320);
            }
        } else if (name == "UID") {
            e.uid = value;
        } else if (name == "SUMMARY") {
            e.title = unescaped(value);
        } else if (name == "DESCRIPTION") {
            e.notes = unescaped(value);
        } else if (name == "X-ELIOS-COLOUR") {
            e.colour = std::clamp(value.toInt(), 0, 5);
        } else if (name == "DTSTART") {
            const QDateTime t = moment(head, value);
            e.date = t.date();
            e.start = value.size() < 15 ? QTime() : t.time();
        } else if (name == "DTEND") {
            end = moment(head, value);
            endIsDate = value.size() < 15;
        } else if (name == "RRULE") {
            for (const QString &part : value.split(';')) {
                if (part.startsWith("FREQ=") && REPEATS.contains(part.mid(5).toLower()))
                    e.repeat = part.mid(5).toLower();
                else if (part.startsWith("UNTIL="))
                    e.until = moment({}, part.mid(6)).date();
            }
        } else if (l == "END:VEVENT") {
            inside = false;
            if (!e.date.isValid())
                continue;
            if (e.start.isValid())
                e.end = end.isValid() && end.date() == e.date && end.time() >= e.start ? end.time() : e.start;
            else if (endIsDate && end.date() > e.date)
                e.days = int(std::min<qint64>(e.date.daysTo(end.date()), 366)); // the end is the day after
            if (e.uid.isEmpty())
                e.uid = QUuid::createUuid().toString(QUuid::WithoutBraces);
            out << e;
        }
    }
    return out;
}

QByteArray Calendar::write(const QList<Event> &events, const QByteArray &rest)
{
    QByteArray out = "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nPRODID:-//EliOS//Calendar//EN\r\n" + rest;
    for (const Event &e : events) {
        if (!e.raw.isEmpty()) {
            out += e.raw.toUtf8();
            continue;
        }
        out += "BEGIN:VEVENT\r\n" + line("UID", e.uid, false) + line("DTSTAMP", QDateTime::currentDateTimeUtc().toString("yyyyMMdd'T'HHmmss'Z'"), false);
        if (e.start.isValid())
            out += line("DTSTART", QDateTime(e.date, e.start).toString("yyyyMMdd'T'HHmmss"), false) + line("DTEND", QDateTime(e.date, e.end).toString("yyyyMMdd'T'HHmmss"), false);
        else
            out += line("DTSTART;VALUE=DATE", e.date.toString("yyyyMMdd"), false) + line("DTEND;VALUE=DATE", e.date.addDays(e.days).toString("yyyyMMdd"), false);
        out += line("SUMMARY", e.title);
        if (!e.notes.isEmpty())
            out += line("DESCRIPTION", e.notes);
        if (!e.repeat.isEmpty())
            out += line("RRULE", "FREQ=" + e.repeat.toUpper() + (e.until.isValid() ? ";UNTIL=" + e.until.toString("yyyyMMdd") : QString()), false);
        out += line("X-ELIOS-COLOUR", QString::number(e.colour), false);
        if (e.remind >= 0)
            out += "BEGIN:VALARM\r\nACTION:DISPLAY\r\n" + line("DESCRIPTION", e.title) + line("TRIGGER", QString("-PT%1M").arg(e.remind), false) + "END:VALARM\r\n";
        out += "END:VEVENT\r\n";
    }
    return out + "END:VCALENDAR\r\n";
}

Calendar::Calendar(QObject *parent) : QObject(parent), m_path(QDir::homePath() + "/Documents/Calendar.ics") { refresh(); }

void Calendar::refresh()
{
    const QFileInfo info(m_path);
    const QDateTime time = info.lastModified();
    const qint64 size = info.exists() ? info.size() : 0;
    if (time == m_read && size == m_size)
        return;
    m_read = time;
    m_size = size;
    m_events.clear();
    m_rest.clear();
    m_problem.clear();
    QFile f(m_path);
    if (info.exists()) {
        if (size > 8 * 1024 * 1024 || !f.open(QIODevice::ReadOnly))
            m_problem = tr("Calendar.ics in Documents can't be read. Nothing will be changed in it.");
        else
            m_events = parse(f.readAll(), &m_rest);
    }
    m_serial++;
    emit changed();
}

QString Calendar::commit(const QList<Event> &events)
{
    if (!m_problem.isEmpty())
        return m_problem;
    QDir().mkpath(QFileInfo(m_path).path());
    QSaveFile f(m_path); // the old calendar survives a crash or a full disk
    const QByteArray text = write(events, m_rest);
    if (!f.open(QIODevice::WriteOnly) || f.write(text) != text.size() || !f.commit())
        return tr("The calendar could not be saved.");
    m_size = -1;
    refresh();
    return {};
}

QString Calendar::save(const QVariantMap &v)
{
    refresh();
    Event e;
    e.uid = v["uid"].toString();
    e.title = v["title"].toString().trimmed();
    e.notes = v["notes"].toString().trimmed();
    e.repeat = REPEATS.contains(v["repeat"].toString()) ? v["repeat"].toString() : QString();
    e.date = QDate::fromString(v["date"].toString(), Qt::ISODate);
    e.colour = std::clamp(v["colour"].toInt(), 0, 5);
    e.remind = v["remind"].toInt();
    if (!v["allDay"].toBool()) {
        e.start = QTime::fromString(v["start"].toString(), "HH:mm");
        e.end = QTime::fromString(v["end"].toString(), "HH:mm");
        if (!e.start.isValid() || !e.end.isValid() || e.end < e.start)
            return tr("It ends before it starts.");
    } else {
        e.days = std::clamp(v["days"].toInt(), 1, 366);
    }
    if (!e.date.isValid())
        return tr("That is not a date.");
    if (e.title.isEmpty())
        e.title = tr("Untitled");
    QList<Event> events = m_events;
    const auto old = std::find_if(events.begin(), events.end(), [&](const Event &x) { return x.uid == e.uid; });
    if (old != events.end()) {
        e.until = old->until;
        *old = e;
    } else {
        e.uid = QUuid::createUuid().toString(QUuid::WithoutBraces);
        events << e;
    }
    return commit(events);
}

QString Calendar::remove(const QString &uid)
{
    refresh();
    QList<Event> events = m_events;
    events.removeIf([&](const Event &e) { return e.uid == uid; });
    return commit(events);
}

QVariantList Calendar::on(const QString &iso) const
{
    const QDate day = QDate::fromString(iso, Qt::ISODate);
    QList<Event> found;
    for (const Event &e : m_events)
        if (e.covers(day))
            found << e;
    std::stable_sort(found.begin(), found.end(), [](const Event &a, const Event &b) {
        return a.start.isValid() != b.start.isValid() ? !a.start.isValid() : a.start < b.start;
    });
    QVariantList out;
    for (const Event &e : std::as_const(found))
        out << QVariantMap{{"uid", e.uid}, {"title", e.title}, {"notes", e.notes}, {"repeat", e.repeat}, {"date", e.date.toString(Qt::ISODate)},
            {"allDay", !e.start.isValid()}, {"start", e.start.toString("HH:mm")}, {"end", e.end.toString("HH:mm")},
            {"days", e.days}, {"colour", e.colour}, {"remind", e.remind}};
    return out;
}

QVariantList Calendar::month(const QString &iso) const
{
    const QDate first = QDate::fromString(iso, Qt::ISODate);
    QVariantList out;
    for (int i = 0; i < 42; i++) {
        QVariantList colours;
        for (const Event &e : m_events)
            if (colours.size() < 4 && e.covers(first.addDays(i)))
                colours << e.colour;
        out << QVariant(colours);
    }
    return out;
}

QList<Calendar::Event> Calendar::due(const QDateTime &after, const QDateTime &until) const
{
    QList<Event> out;
    for (const Event &e : m_events) {
        if (e.remind < 0)
            continue;
        // An all-day event has no hour to remind before; it counts from 9 in the morning.
        const QTime at = e.start.isValid() ? e.start : QTime(9, 0);
        for (QDate day = after.date(); day <= until.addSecs(qint64(e.remind) * 60).date(); day = day.addDays(1)) {
            const QDateTime t = QDateTime(day, at).addSecs(-qint64(e.remind) * 60);
            if (e.startsOn(day) && t > after && t <= until) {
                out << e;
                out.last().date = day;
                break;
            }
        }
    }
    return out;
}
