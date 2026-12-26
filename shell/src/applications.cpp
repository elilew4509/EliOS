// SPDX-License-Identifier: GPL-2.0-or-later
#include "applications.h"
#include "catalogue.h"
#include "config.h"
#include "look.h"
#include <QCollator>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QLocale>
#include <QMimeDatabase>
#include <QProcess>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <cstddef>
#include <vector>

namespace {
// The [Desktop Entry] group, with the best Name for the language.
QHash<QString, QString> readEntry(const QString &path)
{
    QHash<QString, QString> e;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() > 512 * 1024)
        return e;
    const QString locale = QLocale::system().name(), language = locale.section('_', 0, 0);
    bool inside = false;
    int nameRank = 0;
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine()).trimmed();
        if (line.startsWith('[')) {
            if (inside)
                break;
            inside = line == "[Desktop Entry]";
            continue;
        }
        const qsizetype eq = line.indexOf('=');
        if (!inside || eq < 1 || line.startsWith('#'))
            continue;
        const QString key = line.first(eq).trimmed(), value = line.sliced(eq + 1).trimmed();
        if (key == "Name" || key.startsWith("Name[")) {
            const int rank = key == "Name" ? 1 : key == "Name[" + language + "]" ? 2
                : key == "Name[" + locale + "]" ? 3 : 0;
            if (rank > nameRank) {
                nameRank = rank;
                e["Name"] = value;
            }
        } else if (!key.contains('[')) {
            e[key] = value;
        }
    }
    return e;
}
}

static bool isAddress(const QString &file) { return file.startsWith("https://") || file.startsWith("http://"); }

QStringList Applications::parseExec(const QString &exec, const QString &file)
{
    QStringList args;
    QString arg;
    bool quoted = false, any = false;
    for (qsizetype i = 0; i < exec.size(); i++) {
        const QChar c = exec[i];
        if (quoted) {
            if (c == '\\' && i + 1 < exec.size())
                arg += exec[++i];
            else if (c == '"')
                quoted = false;
            else
                arg += c;
        } else if (c == '"') {
            quoted = any = true;
        } else if (c == ' ') {
            if (any)
                args << arg;
            arg.clear();
            any = false;
        } else if (c == '%') {
            if (++i < exec.size() && exec[i] == '%') {
                arg += '%';
                any = true;
            } else if (i < exec.size() && !file.isEmpty() && QStringLiteral("fFuU").contains(exec[i])) {
                arg += exec[i].toLower() == 'u' && !isAddress(file) ? QUrl::fromLocalFile(file).toString(QUrl::FullyEncoded) : file;
                any = true;
            } // else a field code that stands for nothing
        } else {
            arg += c;
            any = true;
        }
    }
    if (quoted)
        return {};
    if (any)
        args << arg;
    return args;
}

Applications::Applications(QObject *parent) : QObject(parent)
{
    m_timer.setSingleShot(true);
    m_timer.setInterval(500); // a package install touches many files
    connect(&m_timer, &QTimer::timeout, this, &Applications::scan);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_timer, qOverload<>(&QTimer::start));
    connect(&m_groups, &QFileSystemWatcher::fileChanged, this, &Applications::groupChanged);
    scan();
}

void Applications::scan()
{
    QVariantList list;
    QSet<QString> seen;
    QHash<QString, QStringList> hiddenTypes; // by program or app
    const QString mine = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
    QDir().mkpath(mine); // what isn't there can't be watched, and the first website would not appear on the home screen
    for (const QString &dir : QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation)) {
        if (QDir(dir).exists() && !m_watcher.directories().contains(dir))
            m_watcher.addPath(dir);
        QDirIterator it(dir, {"*.desktop"}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            const QString id = QDir(dir).relativeFilePath(path).chopped(8).replace('/', '-');
            if (seen.contains(id))
                continue; // the user's file wins over the system's
            seen << id;
            const auto e = readEntry(path);
            if (e["Type"] != "Application" || e["Hidden"] == "true" ||
                e["Name"].isEmpty() || parseExec(e["Exec"]).isEmpty())
                continue;
            if ((e.contains("OnlyShowIn") && !e["OnlyShowIn"].split(';').contains("EliOS")) ||
                e["NotShowIn"].split(';').contains("EliOS"))
                continue;
            if (e.contains("TryExec") && QStandardPaths::findExecutable(e["TryExec"]).isEmpty())
                continue;
            const QStringList types = e["MimeType"].split(';', Qt::SkipEmptyParts);
            if (e["NoDisplay"] == "true") {
                hiddenTypes[parseExec(e["Exec"]).first()] << types;
                continue;
            }
            list << QVariantMap{{"id", id}, {"name", e["Name"]}, {"icon", e["Icon"]}, {"exec", e["Exec"]},
                {"terminal", e["Terminal"] == "true"}, {"wmClass", e["StartupWMClass"]},
                {"path", e["Path"]}, {"types", types}, {"keywords", e["Keywords"]}, {"site", dir == mine && e["X-EliOS-Site"] == "true"}, {"trusted", dir != mine && (id.startsWith("elios-") || id.startsWith("foot"))}};
        }
    }
    // Plugins (Zathura's PDF support) add file types in entries of their own that aren't shown.
    for (const QVariant &c : Catalogue::entries())
        hiddenTypes[c.toMap()["id"].toString()] << c.toMap()["types"].toStringList();
    for (QVariant &v : list) {
        QVariantMap app = v.toMap();
        if (app["trusted"].toBool())
            continue;
        if (const QStringList more = hiddenTypes.value(parseExec(app["exec"].toString()).first()) + hiddenTypes.value(app["id"].toString()); !more.isEmpty()) {
            app["types"] = app["types"].toStringList() + more;
            v = app;
        }
    }
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(list.begin(), list.end(), [&](const QVariant &a, const QVariant &b) {
        return collator.compare(a.toMap()["name"].toString(), b.toMap()["name"].toString()) < 0;
    });
    if (list != m_list) {
        m_list = list;
        emit changed();
    }
}

QVariantMap Applications::find(const QString &id) const
{
    if (id.isEmpty())
        return {};
    for (const QVariant &v : m_list) {
        const QVariantMap app = v.toMap();
        if (app["id"].toString().compare(id, Qt::CaseInsensitive) == 0 ||
            app["wmClass"].toString().compare(id, Qt::CaseInsensitive) == 0)
            return app;
    }
    return {};
}

QVariantList Applications::search(const QString &text) const
{
    const QString t = text.trimmed();
    QVariantList first, later;
    if (t.isEmpty())
        return {};
    for (const QVariant &v : m_list) {
        const QVariantMap app = v.toMap();
        const QString name = app["name"].toString();
        if (name.startsWith(t, Qt::CaseInsensitive))
            first << v;
        else if (name.contains(t, Qt::CaseInsensitive) || app["keywords"].toString().contains(t, Qt::CaseInsensitive))
            later << v;
    }
    return first + later;
}

QVariantList Applications::openers(const QString &file) const
{
    const QMimeType type = QMimeDatabase().mimeTypeForFile(file);
    QVariantList found[4]; // the very type before a more general one, and EliOS's own apps before others
    for (const QVariant &v : m_list) {
        const QVariantMap app = v.toMap();
        const QStringList types = app["types"].toStringList();
        const bool exact = types.contains(type.name()) ||
            std::any_of(types.begin(), types.end(), [&](const QString &t) { return type.aliases().contains(t); });
        if (exact || std::any_of(types.begin(), types.end(), [&](const QString &t) { return type.inherits(t); }))
            found[(exact ? 0 : 2) + (app["trusted"].toBool() ? 0 : 1)] << v;
    }
    QVariantList all = found[0] + found[1] + found[2] + found[3];
    const QStringList preferred = Config::shared()->value("openWith").toStringList();
    std::stable_partition(all.begin(), all.end(), [&](const QVariant &v) {
        return preferred.contains(type.name() + '=' + v.toMap()["id"].toString());
    });
    return all;
}

void Applications::prefer(const QString &id, const QString &file)
{
    const QString type = QMimeDatabase().mimeTypeForFile(file).name() + '=';
    QStringList list = Config::shared()->value("openWith").toStringList();
    list.removeIf([&](const QString &s) { return s.startsWith(type); });
    Config::shared()->set("openWith", list << type + id);
}

QString Applications::inside(const QString &file)
{
    return "/run/opened/" + QFileInfo(file).fileName();
}

QStringList Applications::sandbox(const QString &id, const QStringList &command, Limits limits, const QString &home,
                                  const QString &runtime, const QString &display)
{
    QStringList a{"bwrap", "--unshare-user", "--unshare-pid", "--unshare-ipc", "--unshare-uts", "--unshare-cgroup-try", "--new-session"};
    if (!limits.network)
        a << "--unshare-net";
    a << "--ro-bind" << "/usr" << "/usr";
    for (const char *link : {"bin", "sbin", "lib"})
        a << "--symlink" << QString("usr/") + link << QString("/") + link;
    a << "--ro-bind" << "/etc" << "/etc" << "--proc" << "/proc" << "--dev" << "/dev"      << "--tmpfs" << "/tmp" << "--tmpfs" << "/run" << "--perms" << "0700" << "--dir" << runtime
      << "--ro-bind-try" << "/run/resolvconf" << "/run/resolvconf"
      << "--bind" << home + "/.local/share/elios/apps/" + id << home;
    // Sound to play, not to record. ALSA opens the control device as well; soundFilter() makes it read-only.
    for (const QString &node : QDir("/dev/snd").entryList({"pcmC*p", "controlC*", "timer"}, QDir::System))
        a << "--dev-bind-try" << "/dev/snd/" + node << "/dev/snd/" + node;
    if (limits.files)
        for (const char *folder : {"Documents", "Music", "Pictures", "Downloads"})
            a << "--bind-try" << home + '/' + folder << home + '/' + folder;
    else if (limits.downloads)
        a << "--bind-try" << home + "/Downloads" << home + "/Downloads";
    else if (limits.films)
        for (const char *folder : {"Videos", "Movies", "Downloads", "Pictures"})
            a << "--ro-bind-try" << home + '/' + folder << home + '/' + folder;
    if (!limits.look.isEmpty())
        a << "--setenv" << "ELIOS_LOOK" << limits.look;
    if (!limits.file.isEmpty())
        a << "--ro-bind" << limits.file << inside(limits.file);
    // The folders with the headphones' sound server and the switch to it. Empty while none are in use; an app
    // that is already running finds what appears in them.
    const QString route = home + "/.config/alsa";
    a << "--ro-bind-try" << runtime + "/elios-sound" << runtime + "/elios-sound" << "--ro-bind-try" << route << route;
    a << "--bind" << display << runtime + "/wayland-0" << "--setenv" << "WAYLAND_DISPLAY" << "wayland-0";
    for (const char *name : {"ELIOS_SOCKET", "ELIOS_GUEST_DISPLAY", "DBUS_SESSION_BUS_ADDRESS", "DISPLAY"})
        a << "--unsetenv" << name;
    // GTK apps look like EliOS: its colours and font, and no buttons for windows that can't be minimized.
    const QString look = limits.light ? "light" : "dark";
    a << "--setenv" << "XDG_CONFIG_DIRS" << "/usr/share/elios/look/" + look + ":/etc/xdg"
      << "--setenv" << "ADW_DEBUG_COLOR_SCHEME" << "prefer-" + look;
    if (!limits.css.isEmpty())
        for (const char *version : {"3", "4"})
            a << "--ro-bind" << limits.css << home + "/.config/gtk-" + version + ".0/gtk.css";
    a << "--setenv" << "GSETTINGS_BACKEND" << "keyfile" << "--setenv" << "SDL_VIDEODRIVER" << "wayland"
      << "--setenv" << "QT_QPA_PLATFORM" << "wayland" << "--chdir" << home << "--";
    return a + command;
}

QStringList Applications::confine(const QString &id, const QStringList &command, bool large)
{
    const QString root = qEnvironmentVariable("ELIOS_SYSROOT"), apps = root + "/sys/fs/cgroup/elios/apps", group = apps + '/' + id;
    if (!QDir(apps).exists() || !(QDir(group).exists() || QDir().mkdir(group)))
        return command;
    QFile info(root + "/proc/meminfo");
    const QByteArray first = info.open(QIODevice::ReadOnly) ? info.readLine().simplified() : QByteArray(); // MemTotal: N kB
    const qint64 total = first.split(' ').value(1).toLongLong() * 1024;
    const auto set = [&](const char *name, qint64 value) {
        QFile f(group + '/' + name);
        if (value > 0 && f.open(QIODevice::WriteOnly))
            f.write(QByteArray::number(value));
    };
    // At the limit the kernel ends this app, all of its processes, and nothing else. Swap is memory too: it is zram.
    set("memory.max", large ? total / 100 * 62 : total / 2);
    set("memory.swap.max", large ? total / 100 * 45 : total / 4);
    set("memory.oom.group", 1);
    set("pids.max", 256);
    return QStringList{"sh", "-c", "echo $$ > \"$0\"; exec \"$@\"", group + "/cgroup.procs"} + command;
}

int Applications::kills(const QString &group)
{
    QFile f(group + "/memory.events");
    if (f.open(QIODevice::ReadOnly))
        for (const QByteArray &line : f.readAll().split('\n'))
            if (line.startsWith("oom_kill "))
                return line.mid(9).toInt();
    return 0;
}

void Applications::groupChanged(const QString &events)
{
    QFile f(events);
    if (!f.open(QIODevice::ReadOnly) || !f.readAll().contains("populated 0"))
        return;
    m_groups.removePath(events);
    const QString group = QFileInfo(events).path();
    emit ended(QFileInfo(group).fileName(), kills(group) > m_kills.take(group));
}

QByteArray Applications::soundFilter()
{
    // For seccomp: refuse the calls that change a sound card's controls. The limit that keeps the speakers from
    // harm is one of them (usr/libexec/elios/sound), and an app must not be able to lift it.
#if defined(__aarch64__)
    constexpr quint32 ARCH = AUDIT_ARCH_AARCH64;
#else
    constexpr quint32 ARCH = AUDIT_ARCH_X86_64;
#endif
    // Command numbers from sound/asound.h, without the size: ELEM_WRITE, LOCK, UNLOCK, ADD, REPLACE, REMOVE, TLV_WRITE, TLV_COMMAND.
    const quint32 refused[] = {0x5513, 0x5514, 0x5515, 0x5517, 0x5518, 0x5519, 0x551b, 0x551c};
    std::vector<sock_filter> f{
        BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(seccomp_data, arch)),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, ARCH, 1, 0),
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_KILL_PROCESS), // 32-bit programs have other numbers; EliOS has none
        BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(seccomp_data, nr)),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_ioctl, 1, 0),
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
        BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(seccomp_data, args) + 8), // the command; both machines are little-endian
        BPF_STMT(BPF_ALU | BPF_AND | BPF_K, 0xffff),
    };
    for (const quint32 command : refused) {
        f.push_back(BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, command, 0, 1));
        f.push_back(BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | EPERM));
    }
    f.push_back(BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW));
    return QByteArray(reinterpret_cast<const char *>(f.data()), qsizetype(f.size() * sizeof(sock_filter)));
}

// The terminal in the shell's colours and dots, unless the user has a configuration of their own.
static QStringList terminalLook(const Look &look, bool dark)
{
    if (QFile::exists(QDir::homePath() + "/.config/foot/foot.ini"))
        return {};
    const auto hex = [](const QColor &c) { return c.name().mid(1); };
    QStringList a{"-o", "font=EliOS Phosphor 16:pixelsize=16", "-o", "pad=10x8", "-o", "cursor.style=block", "-o", "selection-target=both",
                  "-o", "colors-dark.background=" + hex(look.ground), "-o", "colors-dark.foreground=" + hex(look.at(0.9)),
                  "-o", "colors-dark.cursor=" + hex(look.ground) + ' ' + hex(look.ink)};
    // Sixteen colours on a tube that has one: steps of brightness. Red stays red, as it does in the shell.
    const double steps[] = {0.11, 0, 0.75, 0.82, 0.55, 0.62, 0.7, 0.9, 0.4, 0, 0.9, 1, 0.7, 0.78, 0.85, 1};
    for (int i = 0; i < 16; i++)
        a << "-o" << QString("colors-dark.%1%2=").arg(i < 8 ? "regular" : "bright").arg(i % 8) +
             (steps[i] > 0 ? hex(look.at(steps[i])) : dark ? "ff7059" : "a3200f");
    return a;
}

// Colours for GTK 3 and 4 and libadwaita, as a style sheet that the sandbox puts where they look for one.
static QString styleSheet(const Look &look)
{
    const QString path = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/elios/gtk.css";
    QByteArray css;
    const auto define = [&](std::initializer_list<const char *> names, const QColor &c) {
        for (const char *name : names)
            css += QByteArray("@define-color ") + name + ' ' + c.name().toUtf8() + ";\n";
    };
    define({"window_bg_color", "view_bg_color", "theme_bg_color", "theme_base_color", "headerbar_bg_color", "headerbar_backdrop_color", "sidebar_bg_color", "secondary_sidebar_bg_color"}, look.ground);
    define({"card_bg_color", "popover_bg_color", "dialog_bg_color"}, look.at(0.05));
    define({"window_fg_color", "view_fg_color", "headerbar_fg_color", "sidebar_fg_color", "card_fg_color", "popover_fg_color", "dialog_fg_color", "theme_fg_color", "theme_text_color"}, look.at(0.9));
    define({"accent_color", "accent_bg_color", "theme_selected_bg_color"}, look.ink);
    define({"accent_fg_color", "theme_selected_fg_color"}, look.ground);
    define({"borders", "headerbar_border_color"}, look.at(0.4));
    css += "* { border-radius: 0; box-shadow: none; text-shadow: none; }\n"
           "window, dialog, headerbar, .titlebar, popover > contents { background-image: none; background-color: @window_bg_color; color: @window_fg_color; }\n"
           "headerbar, .titlebar { border-bottom: 1px solid @borders; }\n";
    QDir().mkpath(QFileInfo(path).path());
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(css) == css.size() && f.commit() ? path : QString();
}

QString Applications::siteEntry(const QString &id, const QString &name, const QUrl &address)
{
    QString exec; // quoted, as the desktop entry specification asks for
    for (const QChar c : address.toString(QUrl::FullyEncoded)) {
        if (QStringLiteral("\\\"`$").contains(c))
            exec += '\\';
        exec += c; // "%" stands for itself inside quotes (parseExec)
    }
    QString line = name.simplified();
    line.replace('\\', '/');
    return QString("[Desktop Entry]\nType=Application\nName=%1\nExec=elios-web --id %2 --app \"%3\"\nIcon=web-site\nX-EliOS-Site=true\n").arg(line, id, exec);
}

static QString siteFile(const QString &id)
{
    return QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation) + '/' + id + ".desktop";
}

QList<std::pair<QString, QString>> Applications::sites()
{
    QList<std::pair<QString, QString>> out;
    const QDir mine(QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation));
    for (const QString &name : mine.entryList({"web-*.desktop"}, QDir::Files))
        if (const auto e = readEntry(mine.filePath(name)); e["X-EliOS-Site"] == "true")
            out << std::pair(e["Name"], parseExec(e["Exec"]).value(4));
    return out;
}

QString Applications::addSite(const QString &name, const QString &text)
{
    const QString id = keepSite(name, text);
    if (!id.isEmpty())
        scan();
    return id;
}

QString Applications::keepSite(const QString &name, const QString &text)
{
    const QString typed = text.trimmed();
    const QUrl address(typed.contains("://") ? typed : "https://" + typed, QUrl::StrictMode);
    if (!address.isValid() || address.scheme() != "https" || !address.host().contains('.') || !address.userInfo().isEmpty() || name.simplified().isEmpty())
        return {};
    QString base = "web-";
    for (const QChar c : address.host(QUrl::FullyEncoded))
        base += c.isLetterOrNumber() ? c.toLower() : QChar('-');
    QString id = base;
    for (int n = 2; QFile::exists(siteFile(id)); n++) // the system's have no dot in their name, so no second "-"
        id = base + '-' + QString::number(n);
    QDir().mkpath(QFileInfo(siteFile(id)).path());
    QSaveFile f(siteFile(id));
    if (!f.open(QIODevice::WriteOnly) || f.write(siteEntry(id, name, address).toUtf8()) < 0 || !f.commit())
        return {};
    return id;
}

bool Applications::removeSite(const QString &id)
{
    if (!id.startsWith("web-") || id.contains('/') || readEntry(siteFile(id))["X-EliOS-Site"] != "true" || !QFile::remove(siteFile(id)))
        return false;
    scan();
    return true;
}

bool Applications::visit(const QString &address, const QString &id)
{
    if (!isAddress(address) || !launch(id, address))
        return false;
    // The compositor begins by telling which apps are open.
    QLocalSocket compositor;
    compositor.connectToServer(qEnvironmentVariable("ELIOS_SOCKET"));
    if (!compositor.waitForConnected(300))
        return true;
    for (int i = 0; i < 5 && (compositor.canReadLine() || compositor.waitForReadyRead(300)); i++)
        while (compositor.canReadLine()) {
            const QJsonObject o = QJsonDocument::fromJson(compositor.readLine()).object();
            if (o["event"] != "apps")
                continue;
            for (const QJsonValue &w : o["apps"].toArray())
                if (find(w["app_id"].toString())["id"] == id) {
                    compositor.write("show " + QByteArray::number(w["id"].toInt()) + '\n');
                    compositor.waitForBytesWritten(300);
                }
            return true;
        }
    return true;
}

bool Applications::launch(const QString &id, const QString &file)
{
    const QVariantMap app = find(id);
    const bool trusted = app["trusted"].toBool();
    Limits limits;
    const bool dark = Config::shared()->value("darkTheme").toBool();
    const Look look(Config::shared()->value("phosphor").toString(), dark);
    if (!trusted) {
        const QString name = app["id"].toString();
        limits.network = !Config::shared()->value("offlineApps").toStringList().contains(name);
        limits.light = !dark;
        limits.css = styleSheet(look);
        const QString program = parseExec(app["exec"].toString()).value(0);
        limits.downloads = program == "elios-web";
        limits.films = program == "elios-video";
        if (limits.films)
            limits.network = false; // it has no use for it
        if (limits.downloads || limits.films) {
            limits.look = Config::shared()->value("phosphor").toString() + (dark ? " dark " : " light ") + (Config::shared()->value("clock24h").toBool() ? "24" : "12");
            QDir().mkpath(QDir::homePath() + "/Downloads");
        }
        limits.files = !limits.films && Config::shared()->value("fileApps").toStringList().contains(name);
        // What it can see anyway keeps its real place, and can be changed there.
        const auto shared = [&](const char *folder) { return file.startsWith(QDir::homePath() + '/' + folder + '/'); };
        if (limits.films && (shared("Videos") || shared("Movies") || shared("Downloads") || shared("Pictures")))
            ; // and its subtitles beside it
        else if (!isAddress(file) && (!limits.files || !(shared("Documents") || shared("Pictures") || shared("Downloads"))))
            limits.file = file;
    }
    QStringList args = parseExec(app["exec"].toString(), limits.file.isEmpty() ? file : inside(file));
    if (args.isEmpty())
        return false;
    if (app["terminal"].toBool())
        args = QStringList{"foot", "--app-id", app["id"].toString(), "--title", app["name"].toString()} + args;
    if (args.first() == "foot")
        args = args.first(1) + terminalLook(look, dark) + args.mid(1);
    if (!trusted) {
        const QString name = app["id"].toString(), display = qEnvironmentVariable("ELIOS_GUEST_DISPLAY");
        // The name becomes a folder. Without the sandbox's parts the app isn't started at all.
        if (display.isEmpty() || name.contains('/') || name.startsWith('.') || QStandardPaths::findExecutable("bwrap").isEmpty() ||
            !QDir().mkpath(QDir::homePath() + "/.local/share/elios/apps/" + name))
            return false;
        args = sandbox(name, args, limits, QDir::homePath(), qEnvironmentVariable("XDG_RUNTIME_DIR"), display);
    }
    int filter = -1;
    if (!trusted) {
        const QByteArray code = soundFilter();
        filter = memfd_create("filter", 0); // bwrap inherits it
        const bool ready = filter >= 0 && write(filter, code.constData(), code.size()) == code.size() && lseek(filter, 0, SEEK_SET) == 0;
        if (!ready) {
            if (filter >= 0)
                close(filter);
            return false;
        }
        args.insert(1, "--seccomp");
        args.insert(2, QString::number(filter));
        args = confine(app["id"].toString(), args, limits.downloads);
        if (args.first() == "sh") {
            const QString group = QFileInfo(args[3]).path();
            m_kills[group] = kills(group);
            m_groups.addPath(group + "/cgroup.events"); // before the start, so that no end is missed
        }
    }
    QProcess p;
    p.setProgram(args.takeFirst());
    p.setArguments(args);
    if (trusted && QDir(app["path"].toString()).exists())
        p.setWorkingDirectory(app["path"].toString().isEmpty() ? QDir::homePath() : app["path"].toString());
    // The shell's own drawing choices are not the apps'.
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    for (const char *name : {"QSG_RENDER_LOOP", "QT_WAYLAND_SHELL_INTEGRATION"})
        env.remove(name);
    p.setProcessEnvironment(env);
    p.setStandardOutputFile(QProcess::nullDevice());
    p.setStandardErrorFile(QProcess::nullDevice());
    const bool started = p.startDetached();
    if (filter >= 0)
        close(filter);
    return started;
}
