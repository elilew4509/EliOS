// SPDX-License-Identifier: GPL-2.0-or-later
#include "calendar.h"
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QSaveFile>
#include <QTimeZone>
#include <QUuid>
#include <algorithm>

static const QStringList REPEATS{"daily", "weekly", "monthly", "yearly"};

// Whether a day is one of those that a rule names, such as "each Monday" or "the last Friday of the month".
static bool named(const QList<int> &weekdays, QDate day)
{
    for (const int w : weekdays) {
        const int nth = w / 10;
        if (std::abs(w) % 10 == day.dayOfWeek() && (!nth || nth == (day.day() + 6) / 7 || nth == -((day.daysInMonth() - day.day()) / 7 + 1)))
            return true;
    }
    return false;
}

bool Calendar::Event::startsOn(QDate day) const
{
    if (day == date)
        return !except.contains(day);
    if (repeat.isEmpty() || day < date || (until.isValid() && day > until) || except.contains(day))
        return false;
    if (repeat == "daily")
        return date.daysTo(day) % interval == 0 && (weekdays.isEmpty() || named(weekdays, day));
    if (repeat == "weekly")
        return date.addDays(1 - date.dayOfWeek()).daysTo(day) / 7 % interval == 0 && (weekdays.isEmpty() ? day.dayOfWeek() == date.dayOfWeek() : named(weekdays, day));
    const int months = (day.year() - date.year()) * 12 + day.month() - date.month();
    if (months % (repeat == "yearly" ? 12 * interval : interval))
        return false;
    // The 31st, and 29 February, are skipped where there are none, as iCalendar has it.
    return weekdays.isEmpty() ? day.day() == date.day() : named(weekdays, day);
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
    int count = 0;
    bool cancelled = false;
    QHash<QString, QList<QDate>> replaced; // days of a repeated event that have an entry of their own
    QDate instead;
    for (const QString &l : text.split('\n', Qt::SkipEmptyParts)) {
        if (l == "BEGIN:VEVENT") {
            e = {};
            end = {};
            inside = true;
            alarm = endIsDate = cancelled = false;
            count = 0;
            instead = {};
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
        } else if (name == "LOCATION") {
            e.place = unescaped(value);
        } else if (name == "URL") {
            if (value.startsWith("https://") || value.startsWith("http://"))
                e.link = value;
        } else if (name == "STATUS") {
            cancelled = value == "CANCELLED";
        } else if (name == "RECURRENCE-ID") {
            instead = moment(head, value).date();
        } else if (name == "EXDATE") {
            for (const QString &one : value.split(','))
                if (const QDate day = moment(head, one).date(); day.isValid())
                    e.except << day;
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
            e.rule = value;
            for (const QString &part : value.split(';')) {
                if (part.startsWith("FREQ=") && REPEATS.contains(part.mid(5).toLower()))
                    e.repeat = part.mid(5).toLower();
                else if (part.startsWith("UNTIL="))
                    e.until = moment({}, part.mid(6)).date();
                else if (part.startsWith("INTERVAL="))
                    e.interval = std::clamp(part.mid(9).toInt(), 1, 1000);
                else if (part.startsWith("COUNT="))
                    count = part.mid(6).toInt();
                else if (part.startsWith("BYDAY="))
                    for (const QString &day : part.mid(6).split(','))
                        if (const qsizetype w = QStringLiteral("MOTUWETHFRSASU").indexOf(day.right(2)); w >= 0 && w % 2 == 0) {
                            const int nth = std::clamp(day.chopped(2).toInt(), -5, 5), n = int(w) / 2 + 1;
                            e.weekdays << nth * 10 + (nth < 0 ? -n : n);
                        }
            }
        } else if (l == "END:VEVENT") {
            inside = false;
            if (instead.isValid()) {
                replaced[e.uid] << instead;
                e.uid += '#' + instead.toString("yyyyMMdd");
                e.repeat.clear();
            }
            if (!e.date.isValid() || cancelled)
                continue;
            if (count > 0 && !e.repeat.isEmpty()) {
                // So many times: the day of the last one. Those left out count too.
                const QList<QDate> except = std::exchange(e.except, {});
                QDate day = e.date, last = day;
                for (int i = 0; count > 0 && i < 3660; i++, day = day.addDays(1))
                    if (e.startsOn(day)) {
                        last = day;
                        count--;
                    }
                if (!count)
                    e.until = last;
                e.except = except;
            }
            if (e.start.isValid())
                e.end = end.isValid() && end.date() == e.date && end.time() >= e.start ? end.time() : e.start;
            else if (endIsDate && end.date() > e.date)
                e.days = int(std::min<qint64>(e.date.daysTo(end.date()), 366)); // the end is the day after
            if (e.uid.isEmpty())
                e.uid = QUuid::createUuid().toString(QUuid::WithoutBraces);
            out << e;
        }
    }
    for (Event &e : out)
        if (!e.repeat.isEmpty() && replaced.contains(e.uid))
            e.except << replaced[e.uid];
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
            out += line("RRULE", !e.rule.isEmpty() ? e.rule : "FREQ=" + e.repeat.toUpper() + (e.until.isValid() ? ";UNTIL=" + e.until.toString("yyyyMMdd") : QString()), false);
        for (const QDate &day : e.except)
            out += e.start.isValid() ? line("EXDATE", QDateTime(day, e.start).toString("yyyyMMdd'T'HHmmss"), false) : line("EXDATE;VALUE=DATE", day.toString("yyyyMMdd"), false);
        out += line("X-ELIOS-COLOUR", QString::number(e.colour), false);
        if (e.remind >= 0)
            out += "BEGIN:VALARM\r\nACTION:DISPLAY\r\n" + line("DESCRIPTION", e.title) + line("TRIGGER", QString("-PT%1M").arg(e.remind), false) + "END:VALARM\r\n";
        out += "END:VEVENT\r\n";
    }
    return out + "END:VCALENDAR\r\n";
}

Calendar::Calendar(QObject *parent) : QObject(parent), m_path(QDir::homePath() + "/Documents/Calendar.ics")
{
    // The process that fetches the followed calendars writes there.
    m_settle.setSingleShot(true);
    m_settle.setInterval(300);
    connect(&m_settle, &QTimer::timeout, this, &Calendar::refresh);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_settle, qOverload<>(&QTimer::start));
    refresh();
}

Calendar *Calendar::shared()
{
    static Calendar *one = new Calendar;
    return one;
}

static QString stamp(const QString &path)
{
    const QFileInfo info(path);
    return info.exists() ? QString("%1:%2 ").arg(info.lastModified().toMSecsSinceEpoch()).arg(info.size()) : QString("- ");
}

void Calendar::readFeeds()
{
    static constexpr qsizetype MOST = 5000; // events of one calendar, and characters of one event's notes
    m_others.clear();
    m_counts.clear();
    for (const Feed &f : std::as_const(m_feeds)) {
        QFile file(Feed::file(f.id));
        if (!f.on || file.size() > Feed::LARGEST || !file.open(QIODevice::ReadOnly))
            continue;
        for (Event e : parse(file.readAll())) {
            if (m_counts[f.id]++ == MOST)
                break;
            e.feed = f.id;
            e.colour = f.colour;
            e.remind = f.remind;
            e.raw.clear(); // it is never written
            e.notes = (e.place.isEmpty() ? e.notes : e.place + '\n' + e.notes).left(MOST).trimmed();
            if (e.title.isEmpty())
                e.title = tr("Untitled");
            m_others << e;
        }
    }
}

void Calendar::refresh()
{
    bool news = false;
    if (m_watcher.directories().isEmpty() && QDir(Feed::folder()).exists())
        m_watcher.addPath(Feed::folder());
    QString state = stamp(Feed::folder() + "/list.json") + stamp(Feed::folder() + "/state.json");
    if (state != "- - ") {
        for (const QString &name : QDir(Feed::folder()).entryList({"*.ics"}, QDir::Files))
            state += name + stamp(Feed::folder() + '/' + name);
    }
    if (state != m_state) {
        m_state = state;
        m_feeds = Feed::all();
        readFeeds();
        news = true;
    }
    const QFileInfo info(m_path);
    const QDateTime time = info.lastModified();
    const qint64 size = info.exists() ? info.size() : 0;
    if (time != m_read || size != m_size) {
        m_read = time;
        m_size = size;
        m_events.clear();
        m_rest.clear();
        m_problem.clear();
        QFile f(m_path);
        if (info.exists()) {
            if (size > Feed::LARGEST || !f.open(QIODevice::ReadOnly))
                m_problem = tr("Calendar.ics in Documents can't be read. Nothing will be changed in it.");
            else
                m_events = parse(f.readAll(), &m_rest);
        }
        news = true;
    }
    if (news) {
        m_serial++;
        emit changed();
    }
}

QVariantList Calendar::feeds() const
{
    QVariantList out;
    for (const Feed &f : m_feeds)
        out << QVariantMap{{"id", f.id}, {"name", f.name}, {"shown", f.shown()}, {"address", f.address}, {"colour", f.colour}, {"remind", f.remind},
            {"on", f.on}, {"problem", f.problem}, {"got", double(f.got)}, {"count", m_counts.value(f.id)}};
    return out;
}

QString Calendar::follow(const QVariantMap &v)
{
    refresh();
    Feed f;
    f.id = v["id"].toString();
    f.name = v["name"].toString().simplified().left(80);
    f.address = Feed::cleaned(v["address"].toString());
    f.colour = std::clamp(v["colour"].toInt(), 0, 5);
    f.remind = v["remind"].toInt();
    f.on = v.value("on", true).toBool();
    if (f.address.isEmpty())
        return tr("That is not an address of a calendar. It begins with https:// or webcal://.");
    QList<Feed> feeds = m_feeds;
    const auto same = std::find_if(feeds.begin(), feeds.end(), [&](const Feed &x) { return x.id != f.id && x.address == f.address; });
    if (same != feeds.end())
        return tr("You follow this calendar already, as %1.").arg(same->shown());
    const auto old = std::find_if(feeds.begin(), feeds.end(), [&](const Feed &x) { return x.id == f.id; });
    if (old != feeds.end()) {
        *old = f;
    } else {
        f.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        feeds << f;
    }
    if (!Feed::write(feeds))
        return tr("The calendar could not be saved.");
    refresh();
    return {};
}

QString Calendar::unfollow(const QString &id)
{
    refresh();
    QList<Feed> feeds = m_feeds;
    feeds.removeIf([&](const Feed &f) { return f.id == id; });
    if (!Feed::write(feeds))
        return tr("The calendar could not be saved.");
    QFile::remove(Feed::file(QFileInfo(id).fileName()));
    refresh();
    return {};
}

void Calendar::update(int minutes)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (std::any_of(m_feeds.begin(), m_feeds.end(), [&](const Feed &f) { return f.stale(minutes, now); }))
        QProcess::startDetached("elios-calendar", {"--update", QString::number(minutes)});
}

static QByteArray foreign(const QString &path)
{
    QFile f(path);
    const QByteArray text = f.size() <= Feed::LARGEST && f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    return text.contains("BEGIN:VCALENDAR") ? text : QByteArray();
}

int Calendar::count(const QString &file) const
{
    const QByteArray text = foreign(file);
    return text.isEmpty() ? -1 : int(parse(text).size());
}

QString Calendar::take(const QString &file)
{
    refresh();
    QList<Event> events = m_events;
    for (const Event &e : parse(foreign(file))) {
        events.removeIf([&](const Event &x) { return x.uid == e.uid; }); // a newer one takes the place of the same
        events << e;
    }
    return commit(events);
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
        e.except = old->except;
        if (e.date == old->date && e.repeat == old->repeat) {
            e.rule = old->rule;
            e.weekdays = old->weekdays;
            e.interval = old->interval;
        }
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
    for (const QList<Event> *list : {&m_events, &m_others})
        for (const Event &e : *list)
            if (e.covers(day))
                found << e;
    std::stable_sort(found.begin(), found.end(), [](const Event &a, const Event &b) {
        return a.start.isValid() != b.start.isValid() ? !a.start.isValid() : a.start < b.start;
    });
    QVariantList out;
    QHash<QString, QString> names;
    for (const Feed &f : m_feeds)
        names[f.id] = f.shown();
    for (const Event &e : std::as_const(found))
        out << QVariantMap{{"uid", e.uid}, {"title", e.title}, {"notes", e.notes}, {"repeat", e.repeat}, {"date", e.date.toString(Qt::ISODate)},
            {"allDay", !e.start.isValid()}, {"start", e.start.toString("HH:mm")}, {"end", e.end.toString("HH:mm")},
            {"days", e.days}, {"colour", e.colour}, {"remind", e.remind}, {"feed", e.feed}, {"from", names.value(e.feed)}, {"link", e.link}};
    return out;
}

QVariantList Calendar::find(const QString &text, const QString &from) const
{
    const QStringList words = text.split(' ', Qt::SkipEmptyParts);
    const QDate first = QDate::fromString(from, Qt::ISODate);
    if (words.isEmpty() || !first.isValid())
        return {};
    QList<std::pair<QDateTime, const Event *>> found;
    for (const QList<Event> *list : {&m_events, &m_others})
        for (const Event &e : *list) {
            const QString all = e.title + '\n' + e.place + '\n' + e.notes;
            if (!std::all_of(words.begin(), words.end(), [&](const QString &w) { return all.contains(w, Qt::CaseInsensitive); }))
                continue;
            // One that isn't repeated is there on its own days only.
            const QDate begin = std::max(first, e.date), end = e.repeat.isEmpty() ? e.date.addDays(e.days) : first.addDays(366);
            for (QDate d = begin; d <= end && d <= first.addDays(366); d = d.addDays(1))
                if (e.covers(d)) {
                    found.append({QDateTime(d, e.start.isValid() ? e.start : QTime(0, 0)), &e});
                    break;
                }
        }
    std::stable_sort(found.begin(), found.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    QVariantList out;
    for (const auto &[when, e] : std::as_const(found).first(std::min<qsizetype>(5, found.size())))
        out << QVariantMap{{"title", e->title}, {"day", when.date().toString(Qt::ISODate)}, {"time", e->start.toString("HH:mm")}};
    return out;
}

QVariantList Calendar::month(const QString &iso) const
{
    const QDate first = QDate::fromString(iso, Qt::ISODate);
    QVariantList out;
    for (int i = 0; i < 42; i++) {
        QVariantList colours;
        for (const QList<Event> *list : {&m_events, &m_others})
            for (const Event &e : *list)
                if (colours.size() < 4 && e.covers(first.addDays(i)))
                    colours << e.colour;
        out << QVariant(colours);
    }
    return out;
}

QList<Calendar::Event> Calendar::due(const QDateTime &after, const QDateTime &until) const
{
    QList<Event> out;
    for (const Event &e : m_events + m_others) {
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
