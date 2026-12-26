// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QList>
#include <QString>
#include <QVariantMap>

// Calendars of others that this one follows by their address (iCalendar, "webcal"): a school's Canvas, a team's plan.
// They are only read. Such an address is often all it takes to see the calendar, so it is kept as a secret:
// in a folder for the user alone, not in the settings, and never in a report.
// A short process fetches them (elios-calendar --update), so that neither the shell nor the app has to load a network library.
struct Feed {
    QString id, name, address;
    int colour = 1, remind = -1; // remind: minutes before, for all of its events
    bool on = true;
    // From the last time it was fetched.
    QString title, problem;      // title: what the calendar calls itself
    qint64 got = 0, tried = 0;   // ms since 1970
    QString shown() const;       // the name to show

    static QString folder();
    static QString file(const QString &id) { return folder() + '/' + id + ".ics"; }
    static QList<Feed> all();
    static bool write(const QList<Feed> &feeds);
    static QString cleaned(const QString &address); // https://... from what was typed; "" if it can't be one
    // Whether it is time to fetch it: older than this many minutes. After a failure not at once again.
    bool stale(int minutes, qint64 now) const;
    static int fetch(int minutes); // the short process; its exit status
    static constexpr qint64 LARGEST = 8 * 1024 * 1024;
};
