// SPDX-License-Identifier: GPL-2.0-or-later
#include "feeds.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSaveFile>
#include <QUrl>
#include <algorithm>

QString Feed::folder() { return QDir::homePath() + "/.local/share/elios/calendars"; }

QString Feed::shown() const { return !name.isEmpty() ? name : !title.isEmpty() ? title : QUrl(address).host(); }

static QByteArray content(const QString &path)
{
    QFile f(path);
    return f.size() <= Feed::LARGEST && f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

static bool keep(const QString &path, const QByteArray &text)
{
    QDir().mkpath(Feed::folder());
    QFile::setPermissions(Feed::folder(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly) && f.setPermissions(QFile::ReadOwner | QFile::WriteOwner) && f.write(text) == text.size() && f.commit();
}

QList<Feed> Feed::all()
{
    QList<Feed> out;
    const QJsonObject state = QJsonDocument::fromJson(content(folder() + "/state.json")).object();
    for (const QJsonValue &v : QJsonDocument::fromJson(content(folder() + "/list.json")).array()) {
        Feed f;
        f.id = v["id"].toString();
        f.name = v["name"].toString();
        f.address = cleaned(v["address"].toString());
        f.colour = std::clamp(v["colour"].toInt(), 0, 5);
        f.remind = v["remind"].toInt(-1);
        f.on = v["on"].toBool(true);
        // The id becomes a file's name.
        if (f.id.isEmpty() || f.address.isEmpty() || std::any_of(f.id.begin(), f.id.end(), [](QChar c) { return !c.isLetterOrNumber() && c != '-'; }))
            continue;
        const QJsonValue s = state[f.id];
        f.title = s["title"].toString();
        f.problem = s["problem"].toString();
        f.got = qint64(s["got"].toDouble());
        f.tried = qint64(s["tried"].toDouble());
        out << f;
    }
    return out;
}

bool Feed::write(const QList<Feed> &feeds)
{
    QJsonArray list;
    for (const Feed &f : feeds)
        list << QJsonObject{{"id", f.id}, {"name", f.name}, {"address", f.address}, {"colour", f.colour}, {"remind", f.remind}, {"on", f.on}};
    return keep(folder() + "/list.json", QJsonDocument(list).toJson());
}

QString Feed::cleaned(const QString &typed)
{
    QString text = typed.trimmed();
    if (text.startsWith("webcal://", Qt::CaseInsensitive) || text.startsWith("webcals://", Qt::CaseInsensitive))
        text = "https" + text.mid(text.indexOf(':'));
    else if (!text.contains("://"))
        text = "https://" + text;
    const QUrl url(text, QUrl::StrictMode);
    const bool web = url.scheme() == "https" || url.scheme() == "http";
    return url.isValid() && web && (url.host().contains('.') || url.host() == "localhost") && !text.contains(' ') ? url.toString(QUrl::FullyEncoded) : QString();
}

bool Feed::stale(int minutes, qint64 now) const
{
    const auto older = [now](qint64 t, int m) { return t > now || now - t >= qint64(m) * 60000; }; // t > now: the clock was wrong
    return on && older(got, minutes) && older(tried, std::min(minutes, 15));
}

static QString trouble(QNetworkReply *reply)
{
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status >= 500)
        return QCoreApplication::translate("Calendar", "The site has trouble of its own (%1).").arg(status);
    if (status >= 400)
        return QCoreApplication::translate("Calendar", "The site doesn't give out this calendar (%1). Copy its address again.").arg(status);
    if (reply->error() == QNetworkReply::SslHandshakeFailedError)
        return QCoreApplication::translate("Calendar", "No safe connection. Is the date of the iPad right?");
    if (reply->error() == QNetworkReply::OperationCanceledError && reply->bytesAvailable() > 0)
        return QCoreApplication::translate("Calendar", "This calendar is too large.");
    return QCoreApplication::translate("Calendar", "%1 can't be reached.").arg(reply->url().host());
}

int Feed::fetch(int minutes)
{
    QDir().mkpath(folder());
    QLockFile lock(folder() + "/update.lock");
    if (!lock.tryLock(0))
        return 0; // another one is at it
    const QList<Feed> feeds = all();
    QStringList known;
    QJsonObject state;
    const QJsonObject old = QJsonDocument::fromJson(content(folder() + "/state.json")).object();
    for (const Feed &f : feeds) {
        known << f.id + ".ics";
        if (old.contains(f.id))
            state[f.id] = old[f.id];
    }
    for (const QString &name : QDir(folder()).entryList({"*.ics"}, QDir::Files))
        if (!known.contains(name))
            QFile::remove(folder() + '/' + name); // of a calendar that was removed

    QNetworkAccessManager net;
    QEventLoop loop;
    int open = 0;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (const Feed &f : feeds) {
        if (!f.stale(minutes, now))
            continue;
        QNetworkRequest request{QUrl(f.address)};
        request.setHeader(QNetworkRequest::UserAgentHeader, "EliOS-Calendar");
        request.setTransferTimeout(30000);
        request.setMaximumRedirectsAllowed(5); // and never from https to http: Qt's default
        const QJsonValue before = old[f.id];
        if (before["of"] == f.address && QFile::exists(file(f.id))) {
            if (const QString tag = before["tag"].toString(); !tag.isEmpty())
                request.setRawHeader("If-None-Match", tag.toUtf8());
            if (const QString date = before["modified"].toString(); !date.isEmpty())
                request.setRawHeader("If-Modified-Since", date.toUtf8());
        }
        QNetworkReply *reply = net.get(request);
        open++;
        QObject::connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 have, qint64 all) {
            if (have > LARGEST || all > LARGEST)
                reply->abort();
        });
        QObject::connect(reply, &QNetworkReply::finished, reply, [&, reply, f] {
            QJsonObject s = state[f.id].toObject();
            s["tried"] = double(now);
            s["problem"] = "";
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (reply->error() != QNetworkReply::NoError) {
                s["problem"] = trouble(reply);
            } else if (status == 304) {
                s["got"] = double(now);
            } else if (const QByteArray text = reply->readAll(); !text.left(1000).contains("BEGIN:VCALENDAR")) {
                s["problem"] = QCoreApplication::translate("Calendar", "There is no calendar at this address, but something else.");
            } else if (text != content(file(f.id)) && !keep(file(f.id), text)) {
                s["problem"] = QCoreApplication::translate("Calendar", "The calendar could not be saved.");
            } else {
                s["got"] = double(now);
                s["of"] = f.address;
                s["tag"] = QString::fromUtf8(reply->rawHeader("ETag"));
                s["modified"] = QString::fromUtf8(reply->rawHeader("Last-Modified"));
                const qsizetype at = text.indexOf("\nX-WR-CALNAME:");
                s["title"] = at < 0 ? QString() : QString::fromUtf8(text.mid(at + 14, 200)).section('\n', 0, 0).remove('\\').trimmed();
            }
            state[f.id] = s;
            if (!--open)
                loop.quit();
        });
    }
    if (open) {
        loop.exec();
        keep(folder() + "/state.json", QJsonDocument(state).toJson());
    }
    return 0;
}
