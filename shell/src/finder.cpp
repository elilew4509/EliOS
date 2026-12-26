// SPDX-License-Identifier: GPL-2.0-or-later
#include "finder.h"
#include "notes.h"
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QGuiApplication>
#include <QPointer>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThreadPool>
#include <algorithm>

Finder::Finder(QObject *parent) : QObject(parent)
{
    m_wait.setSingleShot(true);
    m_wait.setInterval(150);
    connect(&m_wait, &QTimer::timeout, this, &Finder::begin);
}

Finder::~Finder() { end(); }

bool Finder::ask(const QString &app, const QString &what) const { return Asked::leave(app, what); }

void Finder::end()
{
    if (m_stop)
        *m_stop = true;
    m_stop.reset();
}

void Finder::setBusy(bool on)
{
    if (on != m_busy) {
        m_busy = on;
        emit busyChanged();
    }
}

void Finder::setText(const QString &text)
{
    const QString t = text.simplified();
    if (t == m_text)
        return;
    m_text = t;
    emit textChanged();
    end();
    // What was found stays until there is something new, so that the list doesn't flicker; without a text there is nothing.
    if (t.size() >= 2) {
        m_wait.start();
        setBusy(true);
        return;
    }
    m_wait.stop();
    if (!m_found.isEmpty()) {
        m_found.clear();
        emit foundChanged();
    }
    setBusy(false);
}

void Finder::begin()
{
    const auto stop = m_stop = std::make_shared<std::atomic_bool>(false);
    QThreadPool::globalInstance()->start([self = QPointer<Finder>(this), stop, text = m_text, home = QDir::homePath()] {
        const QVariantList found = search(home, text, *stop);
        QMetaObject::invokeMethod(qApp, [=] {
            if (!self || *stop) // only the main thread sets it, and only there the finder ends
                return;
            self->m_stop.reset();
            if (self->m_found != found) {
                self->m_found = found;
                emit self->foundChanged();
            }
            self->setBusy(false); // after it
        });
    });
}

QVariantList Finder::search(const QString &home, const QString &text, const std::atomic_bool &stop)
{
    const QStringList words = text.split(' ', Qt::SkipEmptyParts);
    if (words.isEmpty())
        return {};
    const auto all = [&](const QString &in) {
        return std::all_of(words.begin(), words.end(), [&](const QString &w) { return in.contains(w, Qt::CaseInsensitive); });
    };
    QVariantList out;
    const QString notes = home + "/Documents/Notes";
    for (const QFileInfo &i : QDir(notes).entryInfoList({"*.txt", "*.md"}, QDir::Files | QDir::Readable | QDir::NoSymLinks, QDir::Time)) {
        if (stop || out.size() >= 5)
            break;
        QFile f(i.filePath());
        if (i.size() > 2 * 1024 * 1024 || !f.open(QIODevice::ReadOnly))
            continue;
        const QString body = QString::fromUtf8(f.readAll()).trimmed();
        if (!all(body))
            continue;
        const qsizetype first = body.indexOf('\n');
        // The line in which it stands, unless that is the title.
        qsizetype at = body.indexOf(words.first(), 0, Qt::CaseInsensitive);
        const qsizetype from = at <= 0 ? 0 : body.lastIndexOf('\n', at - 1) + 1, to = body.indexOf('\n', at);
        QString line = first < 0 || at < first ? QString() : body.mid(from, to < 0 ? -1 : to - from);
        if (at - from > 60) // a long paragraph
            line = QString(u'…') + body.mid(at - 40, to < 0 ? 200 : std::min<qsizetype>(200, to - at + 40));
        out << QVariantMap{{"kind", "note"}, {"title", body.left(first < 0 ? 120 : std::min<qsizetype>(first, 120)).trimmed()},
            {"detail", line.simplified().left(160)}, {"path", i.filePath()}};
    }
    struct Hit { QString path; bool begins; QDateTime changed; };
    QList<Hit> hits;
    int seen = 0;
    // Hidden folders hold settings and caches: nobody looks for those here.
    QDirIterator it(home, QDir::Files | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (it.hasNext() && !stop && ++seen < 30000 && hits.size() < 400) {
        const QFileInfo i = it.nextFileInfo();
        if (i.path() != notes && all(i.fileName()))
            hits << Hit{i.filePath(), i.fileName().startsWith(words.first(), Qt::CaseInsensitive), i.lastModified()};
    }
    std::stable_sort(hits.begin(), hits.end(), [](const Hit &a, const Hit &b) { return a.begins != b.begins ? a.begins : a.changed > b.changed; });
    for (const Hit &h : std::as_const(hits).first(std::min<qsizetype>(8, hits.size()))) {
        const QFileInfo i(h.path);
        const QString folder = i.path().mid(home.size() + 1);
        out << QVariantMap{{"kind", "file"}, {"title", i.fileName()}, {"detail", folder}, {"path", h.path}};
    }
    return out;
}

static QString askedFile(const QString &app)
{
    const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    return runtime.isEmpty() || app.isEmpty() || app.contains('/') ? QString() : runtime + "/elios-asked-" + app;
}

bool Asked::leave(const QString &app, const QString &what)
{
    const QString path = askedFile(app);
    QSaveFile f(path);
    return !path.isEmpty() && f.open(QIODevice::WriteOnly) && f.write(what.toUtf8()) >= 0 && f.commit();
}

QString Asked::take(const QString &app)
{
    QFile f(askedFile(app));
    if (f.fileName().isEmpty() || !f.open(QIODevice::ReadOnly))
        return {};
    // An app that never came to the front must not remember it the next day.
    const bool fresh = std::abs(QFileInfo(f).lastModified().secsTo(QDateTime::currentDateTime())) < 60;
    const QString what = QString::fromUtf8(f.read(4096));
    f.remove();
    return fresh ? what : QString();
}

Asked::Asked(QObject *parent) : QObject(parent)
{
    connect(qGuiApp, &QGuiApplication::focusWindowChanged, this, [this](QWindow *window) {
        if (const QString what = window ? take(QCoreApplication::applicationName()) : QString(); !what.isEmpty())
            emit came(what);
    });
}
