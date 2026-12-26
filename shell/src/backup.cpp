// SPDX-License-Identifier: GPL-2.0-or-later
#include "backup.h"
#include "applications.h"
#include "config.h"
#include "feeds.h"
#include "filework.h"
#include <QCoreApplication>
#include <QDate>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>
#include <algorithm>

const QStringList Backup::FOLDERS{"Documents", "Pictures"};
// Clocks that run, and what the user must allow again: apps that see all files, and the tools for developers.
static const QStringList STAYS{"timerEnd", "timerLeft", "stopwatchStart", "stopwatchBefore", "stopwatchLaps", "fileApps", "developer"};
static constexpr qint64 LARGEST = 16 << 20; // of EliOS's own files; no user's place in books takes that much

static QString own(const QString &name) { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/elios/" + name; }

static QByteArray read(const QString &path)
{
    QFile f(path);
    return !QFileInfo(path).isSymLink() && f.size() <= LARGEST && f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

static bool write(const QString &path, const QByteArray &text)
{
    QDir().mkpath(QFileInfo(path).path());
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly) && f.setPermissions(QFile::ReadOwner | QFile::WriteOwner) && f.write(text) == text.size() && f.commit();
}

QString Backup::name() { return QString("EliOS backup %1.zip").arg(QDate::currentDate().toString(Qt::ISODate)); }

bool Backup::collect(const QString &folder)
{
    const QString to = folder + "/EliOS/";
    QJsonObject settings;
    const QVariantMap &d = Config::defaults();
    for (auto it = d.begin(); it != d.end(); ++it)
        if (const QVariant v = Config::shared()->value(it.key()); !STAYS.contains(it.key()) && v != it.value())
            settings[it.key()] = QJsonValue::fromVariant(v);
    QJsonArray calendars, websites;
    for (const Feed &f : Feed::all())
        calendars << QJsonObject{{"name", f.name}, {"address", f.address}, {"colour", f.colour}, {"remind", f.remind}, {"on", f.on}};
    for (const auto &[name, address] : Applications::sites())
        websites << QJsonObject{{"name", name}, {"address", address}};
    bool good = write(to + "settings.json", QJsonDocument(settings).toJson()) && write(to + "calendars.json", QJsonDocument(calendars).toJson())
        && write(to + "websites.json", QJsonDocument(websites).toJson());
    for (const char *name : {"reader.json", "words", "spelling"})
        if (QFile::exists(own(name)))
            good = write(to + name, read(own(name))) && good;
    for (const QFileInfo &i : QDir(own("marks")).entryInfoList({"*.json"}, QDir::Files))
        good = write(to + "marks/" + i.fileName(), read(i.filePath())) && good;
    return good;
}

static bool same(const QString &a, const QString &b)
{
    const QFileInfo x(a), y(b);
    if (x.isSymLink() || y.isSymLink() || !x.isFile() || !y.isFile() || x.size() != y.size())
        return false;
    // Reading hundreds of photos twice would take minutes; for what is large, the date is enough. (Zip counts in steps of two seconds.)
    if (x.size() > (4 << 20) && std::abs(x.lastModified().secsTo(y.lastModified())) <= 2)
        return true;
    QFile f(a), g(b);
    if (!f.open(QIODevice::ReadOnly) || !g.open(QIODevice::ReadOnly))
        return false;
    while (!f.atEnd())
        if (f.read(1 << 20) != g.read(1 << 20))
            return false;
    return true;
}

static void takeSettings(const QJsonObject &settings)
{
    const QVariantMap &d = Config::defaults();
    for (auto it = d.begin(); it != d.end(); ++it) {
        if (STAYS.contains(it.key()) || !settings.contains(it.key()) || Config::shared()->value(it.key()) != it.value())
            continue;
        QVariant v = settings[it.key()].toVariant();
        if (it.value().typeId() == QMetaType::QStringList ? v.typeId() != QMetaType::QVariantList : v.typeId() == QMetaType::QVariantList || v.typeId() == QMetaType::QVariantMap)
            continue;
        if (v.convert(it.value().metaType()) && v != it.value())
            Config::shared()->set(it.key(), v);
    }
}

static void takeWords(const QByteArray &theirs)
{
    if (theirs.isEmpty())
        return;
    QByteArray mine = read(own("words"));
    QSet<QByteArray> known;
    for (const QByteArray &line : mine.split('\n'))
        known << line.split(' ')[0];
    for (const QByteArray &line : theirs.split('\n')) {
        const QList<QByteArray> parts = line.split(' ');
        bool number = false;
        if (parts.size() == 2 && line.size() < 200 && !parts[0].isEmpty() && !known.contains(parts[0]) && parts[1].toInt(&number) > 0 && number)
            mine += line + '\n';
    }
    write(own("words"), mine);
}

QVariantMap Backup::takeIn(const QString &folder, const QString &home)
{
    const QString from = folder + "/EliOS/";
    if (!QFileInfo(from + "settings.json").isFile())
        return {{"error", QCoreApplication::translate("Backup", "This is no backup of EliOS.")}};
    int files = 0, failed = 0;
    QStringList beside;
    for (const QString &root : FOLDERS) {
        QStringList all;
        QDirIterator it(folder + '/' + root, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
        while (it.hasNext())
            if (const QFileInfo i = it.nextFileInfo(); !i.isSymLink())
                all << i.filePath();
        for (const QString &path : std::as_const(all)) {
            const QFileInfo to(home + '/' + path.sliced(folder.size() + 1));
            if (same(path, to.filePath()))
                continue;
            const QString placed = QDir().mkpath(to.path()) ? FileWork::place(path, to.path(), to.fileName()) : QString();
            if (placed.isEmpty())
                failed++;
            else if (files++; placed != to.filePath())
                beside << QFileInfo(placed).fileName();
        }
    }

    takeSettings(QJsonDocument::fromJson(read(from + "settings.json")).object());
    takeWords(read(from + "words"));
    if (const QByteArray theirs = read(from + "spelling"); !theirs.isEmpty()) { // what the user called right, there and here
        QByteArray mine = read(own("spelling"));
        const QList<QByteArray> known = mine.split('\n');
        for (const QByteArray &word : theirs.split('\n'))
            if (!word.isEmpty() && word.size() < 200 && !known.contains(word))
                mine += word + '\n';
        write(own("spelling"), mine);
    }

    QJsonObject places = QJsonDocument::fromJson(read(own("reader.json"))).object();
    const QJsonObject theirs = QJsonDocument::fromJson(read(from + "reader.json")).object();
    for (auto it = theirs.begin(); it != theirs.end(); ++it)
        if (it->isObject() && !places.contains(it.key()))
            places[it.key()] = *it;
    if (!theirs.isEmpty())
        write(own("reader.json"), QJsonDocument(places).toJson(QJsonDocument::Compact));

    static const QRegularExpression mark("^[0-9a-f]{40}\\.json$");
    for (const QFileInfo &i : QDir(from + "marks").entryInfoList({"*.json"}, QDir::Files))
        if (mark.match(i.fileName()).hasMatch() && !QFile::exists(own("marks/" + i.fileName())))
            if (const QJsonDocument d = QJsonDocument::fromJson(read(i.filePath())); d.isObject())
                write(own("marks/" + i.fileName()), d.toJson(QJsonDocument::Compact));

    QList<Feed> feeds = Feed::all();
    const qsizetype before = feeds.size();
    for (const QJsonValue &v : QJsonDocument::fromJson(read(from + "calendars.json")).array()) {
        Feed f;
        f.address = Feed::cleaned(v["address"].toString());
        if (f.address.isEmpty() || feeds.size() >= 50 || std::any_of(feeds.cbegin(), feeds.cend(), [&](const Feed &g) { return g.address == f.address; }))
            continue;
        f.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        f.name = v["name"].toString().left(200);
        f.colour = std::clamp(v["colour"].toInt(), 0, 5);
        f.remind = v["remind"].toInt(-1);
        f.on = v["on"].toBool(true);
        feeds << f;
    }
    if (feeds.size() > before)
        Feed::write(feeds);

    QStringList known;
    for (const auto &[name, address] : Applications::sites())
        known << address;
    for (const QJsonValue &v : QJsonDocument::fromJson(read(from + "websites.json")).array())
        if (const QString address = v["address"].toString(); known.size() < 100 && !known.contains(address) && !Applications::keepSite(v["name"].toString().left(100), address).isEmpty())
            known << address;

    return {{"error", failed ? QCoreApplication::translate("Backup", "%n file(s) could not be put back.", nullptr, failed) : QString()}, {"files", files}, {"beside", beside}};
}
