// SPDX-License-Identifier: GPL-2.0-or-later
#include "../shell/src/alarms.h"
#include "../shell/src/applications.h"
#include "../shell/src/audio.h"
#include "../shell/src/backup.h"
#include "../shell/src/catalogue.h"
#include "../shell/src/headphones.h"
#include "../shell/src/keyboard.h"
#include <xkbcommon/xkbcommon.h>
#include "../shell/src/config.h"
#include "../shell/src/device.h"
#include "../shell/src/feeds.h"
#include "../shell/src/filework.h"
#include "../shell/src/finder.h"
#include "../shell/src/meters.h"
#include "../shell/src/sketchpad.h"
#include "../shell/src/storage.h"
#include <unistd.h>
#include "../shell/src/websound.h"
#include "../shell/src/wifi.h"
#include "../shell/src/meanings.h"
#include "../shell/src/notes.h"
#include "../shell/src/spelling.h"
#include "../shell/src/words.h"
#include <QElapsedTimer>
#include <QStandardPaths>
#include <QLocalServer>
#include <QGuiApplication>
#include <QPainter>
#include <QTemporaryDir>
#include <QFile>
#include <QTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QDir>
#include <QJSEngine>
static int failed, checks;
#define CHECK(c) do { checks++; if (!(c)) { failed++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main(int argc, char **argv)
{
    // Nothing here may touch the files of whoever runs it.
    QTemporaryDir home;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + "/.config").toUtf8());
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("TZ", "Europe/Berlin");
    QGuiApplication app(argc, argv);
    // Names for copies.
    {
        QTemporaryDir d;
        const auto next = [&](const char *name, bool folder = false) {
            const QString path = d.filePath(name);
            if (folder) QDir().mkpath(path); else { QFile f(path); (void)f.open(QIODevice::WriteOnly); }
            return QFileInfo(FileWork::freeName(d.path(), name, folder)).fileName();
        };
        CHECK(QFileInfo(FileWork::freeName(d.path(), "a.txt")).fileName() == "a.txt" && next("a.txt") == "a (2).txt" && (next("a (2).txt"), next("a.txt")) == "a (3).txt");
        CHECK(next("b.tar.gz") == "b (2).tar.gz" && next(".hidden") == ".hidden (2)" && next("plain") == "plain (2)" && next("v1.2", true) == "v1.2 (2)" && next("Dr. Who") == "Dr. Who (2)");
        CHECK(FileWork::isArchive("a.ZIP") && FileWork::isArchive("/x/b.tar.gz") && FileWork::isArchive("c.tgz") && !FileWork::isArchive("d.gz") && !FileWork::isArchive("zip") && !FileWork::isArchive("e.epub"));
    }
    // The speakers: nothing the slider does may pass the cap.
    for (double v : {-1.0, 0.0, 0.01, 0.5, 1.0, 7.0, double(NAN), double(INFINITY)})
        CHECK(Audio::levelFor(v, -10200, -600) <= -600 && Audio::levelFor(v, -10200, -600) >= -10200);
    CHECK(Audio::levelFor(1, -10200, -600) == -600 && Audio::levelFor(0, -10200, -600) == -10200);
    CHECK(qAbs(Audio::volumeFor(Audio::levelFor(0.4, -10200, -600), -10200, -600) - 0.4) < 0.001);
    CHECK(Audio::levelFor(1, -4000, -600) == -600 && Audio::volumeFor(0, 0, 0) == 0);
    // Orientation.
    CHECK(Device::transformFor(0, -9.8, "") == "normal" && Device::transformFor(9.8, 0, "") == "90");
    CHECK(Device::transformFor(0, 9.8, "") == "180" && Device::transformFor(-9.8, 0, "") == "270");
    CHECK(Device::transformFor(0.5, 0.5, "90").isEmpty()); // flat
    CHECK(Device::transformFor(6.9, -6.9, "90") == "90" && Device::transformFor(6.9, -6.9, "normal") == "normal"); // no flicker
    CHECK(Device::transformFor(6.9, -6.9, "180").isEmpty());

    // Words. The lists of the project, in every language it has.
    {
        const QString data = QFileInfo(QString::fromLocal8Bit(argv[1])).path() + "/../words"; // beside shell/apps/calc.mjs
        QDir().mkpath(home.path() + "/share/elios");
        CHECK(QFile::link(data, home.path() + "/share/elios/words"));
        qputenv("XDG_DATA_DIRS", (home.path() + "/share").toUtf8());
        const QString own = home.path() + "/.local/share/elios/words";
        CHECK(Words::key("Don't") == "dont" && Words::key("Café") == "cafe" && Words::key("Straße") == "strasse" && Words::key("Ærø") == "aero");
        CHECK(Words::start("I like bea") == "bea" && Words::start("I like ") == "" && Words::start("") == "" && Words::start("(don't") == "don't");
        CHECK(Words::start("me@exam") == "" && Words::start("www.exam") == "" && Words::start("a/b") == "" && Words::start("x2ab") == "" && Words::start("End. Nex") == "Nex");
        CHECK(Words::startsSentence("") && Words::startsSentence("Yes. ") && Words::startsSentence("\"Yes!\" ") && Words::startsSentence("a\n"));
        CHECK(!Words::startsSentence("Yes.") && !Words::startsSentence("yes, ") && !Words::startsSentence("yes"));
        Words w;
        CHECK(w.suggest("bec").isEmpty()); // no language yet
        w.setLanguage("en");
        const auto has = [&](const char *typed, const char *want) {
            const QStringList out = w.suggest(typed);
            if (out.size() > 3 || !out.contains(QString::fromUtf8(want))) {
                printf("%s: %s, not %s\n", typed, out.join(", ").toUtf8().constData(), want);
                return false;
            }
            return true;
        };
        for (const auto &[typed, want] : std::initializer_list<std::pair<const char *, const char *>>{{"becau", "because"}, {"tomor", "tomorrow"}, {"teh", "the"}, {"recieve", "receive"},
                 {"dont", "don't"}, {"Becau", "Because"}, {"BECAU", "BECAUSE"}, {"i", "I"}, {"wierd", "weird"}, {"definately", "definitely"}, {"cafe", "café"}, {"hwllo", "hello"},
                 {"tommorow", "tomorrow"}, {"im", "I'm"}, {"londo", "London"}, {"adress", "address"}, {"wnat", "want"}, {"thnaks", "thanks"}})
            CHECK(has(typed, want));
        for (const char *right : {"the", "house", "London", "don't"})
            CHECK(!w.suggest(right).contains(right));
        CHECK(w.suggest("zzzzqx").isEmpty() && w.suggest("").isEmpty());
        QElapsedTimer clock; // the slowest kind: every line is looked at
        clock.start();
        for (int i = 0; i < 20; i++)
            w.suggest("definxtely");
        printf("words: %.1f ms for a word that isn't known\n", clock.nsecsElapsed() / 2e7);
        // It learns a word when it is used twice, and not from half a word or an address.
        const auto write = [&](const QString &text) { w.left(); QString so; for (const QChar c : text) w.typed(so += c); };
        write("Quibblor ");
        CHECK(w.learned() == 0 && !w.suggest("quibb").contains("quibblor"));
        write("my quibblor, ");
        CHECK(w.learned() == 1 && w.suggest("quibb").contains("quibblor") && w.suggest("Quib").contains("Quibblor"));
        write("xanthro@xanthro.org xanthro@xanthro.org house house zzorp");
        write("zzorp");
        CHECK(w.learned() == 1);
        w.setProperty("learns", false);
        write("frobni frobni frobni ");
        CHECK(w.learned() == 1);
        w.setProperty("learns", true);
        { Words other; other.setLanguage("en"); QString so; for (const QChar c : QString("blorptag blorptag ")) other.typed(so += c); } // saves when it ends
        QFile saved(own);
        CHECK(saved.open(QIODevice::ReadOnly) && saved.readAll() == "blorptag 2\n" && !(saved.permissions() & (QFile::ReadGroup | QFile::ReadOther)));
        { Words other; CHECK(other.learned() == 1); other.setLanguage("en"); CHECK(other.suggest("blorp").contains("blorptag")); Words settings; settings.forget(); other.left(); CHECK(other.learned() == 0); }
        CHECK(!QFile::exists(own));
        { // What words mean: the whole file is sorted as meanings.cpp looks for it.
            const Meanings m;
            const auto word = [&](const char *t) { return m.look(QString::fromUtf8(t)).value("word").toString(); };
            const auto text = [&](const char *t) { return m.look(QString::fromUtf8(t)).value("meanings").toList().value(0).toMap(); };
            CHECK(word("osmosis") == "osmosis" && text("osmosis")["kind"] == "noun" && text("osmosis")["text"].toString().contains("semipermeable"));
            CHECK(word("  Carbon  Dioxide ") == "carbon dioxide" && text("carbon dioxide")["same"].toStringList().contains("CO2") && word("paris") == "Paris" && word("dna") == "DNA");
            CHECK(word("mice") == "mouse" && word("ran") == "run" && word("studied") == "studied" && word("worries") == "worry" && word("boxes") == "box" && word("beans") == "bean" && word("hoped") == "hope" && word("women") == "woman");
            CHECK(word("") == "" && word("blorptag") == "" && word("s") != "" && word("\n") == "" && word("a\tb") == "" && word(QByteArray(5000, 'a')) == "" && word("zzzzzz") == "" && word("!") == "");
            const QStringList b = m.begin("photosyn");
            CHECK(b.contains("photosynthesis") && b.size() < 30 && m.begin("a").size() == 30 && m.begin("").isEmpty() && m.begin("blorpt").isEmpty() && !m.begin("MICE").contains("mouse") && m.begin("MICE").contains("micelle"));
            CHECK(Meanings::asked("define osmosis") == "osmosis" && Meanings::asked("What does carbon dioxide mean?") == "carbon dioxide" && Meanings::asked("meaning of life") == "life" && Meanings::asked("defined") == "" && Meanings::asked("osmosis") == "");
            QFile all(data + "/en.meanings");
            CHECK(all.open(QIODevice::ReadOnly));
            QByteArray last;
            int lines = 0, wrong = 0, lost = 0;
            while (!all.atEnd()) {
                const QByteArray l = all.readLine().chopped(1);
                const QList<QByteArray> p = l.split('\t');
                const bool form = p.value(1) == ">";
                wrong += p.size() < 3 || p[0] <= last || (!form && Meanings::key(QString::fromUtf8(p[1])) != p[0]);
                lost += lines++ % 97 == 0 && Meanings::key(m.look(QString::fromUtf8(p[0])).value("word").toString()) != Meanings::key(QString::fromUtf8(p[form ? 2 : 1]));
                last = p[0];
            }
            CHECK(lines > 150000 && wrong == 0 && lost == 0);
            if (wrong || lost) printf("     meanings: %d lines, %d wrong, %d lost\n", lines, wrong, lost);
            QElapsedTimer t; t.start();
            for (int i = 0; i < 1000; i++) m.look("photosynthesis");
            printf("meanings: %.3f ms for a word\n", t.nsecsElapsed() / 1e9);
            CHECK(m.keep("mitosis", "division of a cell").isEmpty() && m.keep("mitosis", "division of a cell").isEmpty() && m.keep("ATP", "what\ncells spend").isEmpty());
            QFile note(Notes::folder() + "/Words.txt");
            CHECK(note.open(QIODevice::ReadOnly) && note.readAll() == QString("Words\nmitosis – division of a cell\nATP – what cells spend\n").toUtf8());
            note.remove();
        }
        { // Spelling.
            Spelling p;
            const auto marks = [&](const char *line) { const QString l = QString::fromUtf8(line); QStringList out; for (const auto &[from, n] : p.check(l)) out << l.mid(from, n); return out.join(' '); };
            const auto is = [&](const char *line, const char *want) { const QString got = marks(line); if (got != QString::fromUtf8(want)) printf("     \"%s\" marks \"%s\"\n", line, qPrintable(got)); return got == QString::fromUtf8(want); };
            CHECK(is("I recieve teh letter from my friend, definately.", "recieve teh definately") && is("The childs runned home to their mother", "childs runned") && is("It is alot of work, I beleive.", "alot beleive"));
            CHECK(is("Photosynthesis happens in chloroplasts; mitochondria don't do it. It's the plant's work.", "") && is("The teacher’s mice weren’t there, \"and\" (so) they’re gone.", ""));
            CHECK(is("We met Mr. Zorbliq and Annabeth Quux in Paris.", "") && is("DNA and iPads, x2ab, a@exmple.org, www.exmple.org, file_nme.txt, #hashtg", ""));
            CHECK(is("Das ist ein ganz normaler deutscher Satz", "") && is("", "") && is("'", "") && is("''''s", "") && is("a b c", "") && is("naïve café", ""));
            CHECK(is("Wierd things. Definately so", "Wierd Definately") && is("the enzyme was catabolized", "") && is("☐ bring glasses", ""));
            CHECK(p.instead("recieve").contains("receive") && p.instead("definately").contains("definitely") && p.instead("Wierd").contains("Weird") && p.instead("teh").contains("the") && p.instead("Alot") == QStringList{"A lot"});
            printf("     instead: %s | %s | %s | %s\n", qPrintable(p.instead("alot").join(' ')), qPrintable(p.instead("seperate").join(' ')), qPrintable(p.instead("tommorow").join(' ')), qPrintable(p.instead("beleive").join(' ')));
            CHECK(p.wrong("zorbliq")); p.allow("zorbliq"); CHECK(!p.wrong("zorbliq") && !p.wrong("Zorbliq"));
            { Spelling again; CHECK(!again.wrong("zorbliq") && again.wrong("recieve")); }
            QFile::remove(home.path() + "/.local/share/elios/spelling");
            const QString text = QString("The quick brown fox jumps over the lazy dog and recieves mitochondria. ").repeated(100);
            QElapsedTimer t; t.start(); { Spelling fresh; fresh.check(text); } const double first = t.nsecsElapsed() / 1e6; t.restart(); p.check(text);
            printf("spelling: %.2f ms for the first 1100 words, %.2f ms again\n", first, t.nsecsElapsed() / 1e6);
        }
        for (const QFileInfo &f : QDir(data).entryInfoList({"*.words"})) { // sorted as words.cpp looks for them, and with its keys
            QFile list(f.filePath());
            CHECK(list.open(QIODevice::ReadOnly));
            QByteArray last;
            int lines = 0, wrong = 0;
            while (!list.atEnd()) {
                const QList<QByteArray> line = list.readLine().trimmed().split(' ');
                const QByteArray word = line[line.size() - 2];
                wrong += line[0] < last || Words::key(QString::fromUtf8(word)) != line[0] || line.last().toInt() < 15;
                last = line[0];
                lines++;
            }
            if (wrong || lines < 30000)
                printf("%s: %d lines, %d wrong\n", qPrintable(f.fileName()), lines, wrong);
            CHECK(!wrong && lines > 30000);
        }
    }

    // The meters, on a pretend iPad: two cores, a GPU without a driver, then one with.
    {
        QTemporaryDir root;
        const auto put = [&](const QString &path, const QByteArray &text) {
            QDir().mkpath(QFileInfo(root.path() + path).path());
            QFile f(root.path() + path);
            CHECK(f.open(QIODevice::WriteOnly) && f.write(text) == text.size());
        };
        const auto stat = [&](int busy0, int idle0, int busy1, int idle1) {
            put("/proc/stat", QString("cpu  %1 0 0 %2 0 0 0 0 0 0\ncpu0 %3 0 0 %4 0 0 0 0 0 0\ncpu1 0 0 %5 0 %6 0 0 0 0 0\nintr 5\n")
                .arg(busy0 + busy1).arg(idle0 + idle1).arg(busy0).arg(idle0).arg(busy1).arg(idle1).toUtf8());
        };
        const auto next = [](Meters &m) { QEventLoop wait; QObject::connect(&m, &Meters::changed, &wait, &QEventLoop::quit); QTimer::singleShot(3000, &wait, &QEventLoop::quit); wait.exec(); };
        qputenv("ELIOS_SYSROOT", root.path().toUtf8());
        qputenv("ELIOS_POLL_MS", "40");
        stat(1000, 1000, 1000, 1000);
        put("/proc/meminfo", "MemTotal: 1000 kB\nMemFree: 100 kB\nMemAvailable: 600 kB\n");
        put("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq", "600000\n");
        put("/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq", "1392000\n");
        Meters m;
        CHECK(!m.running() && m.history().isEmpty());
        m.setRunning(true);
        CHECK(m.history().isEmpty()); // since the start of the system is not now
        CHECK(m.gpu() == "off" && m.gpuAwake() < 0 && m.gpuMhz() == 0);
        stat(1090, 1010, 1010, 1090); // 90% and 10%; waiting for the disk is not work
        next(m);
        CHECK(qAbs(m.cpu() - 0.5) < 0.001 && m.cores().size() == 2 && qAbs(m.cores()[0].toDouble() - 0.9) < 0.001 && qAbs(m.cores()[1].toDouble() - 0.1) < 0.001);
        CHECK(m.cpuMhz() == 600 && m.cpuMaxMhz() == 1392 && qAbs(m.memory() - 0.4) < 0.001 && m.history().size() == 1);
        const QString gpu = "/sys/class/drm/renderD128/device/";
        put(gpu + "power/runtime_status", "active\n");
        put(gpu + "power/runtime_active_time", "5000\n");
        put(gpu + "power/runtime_suspended_time", "9000\n");
        put(gpu + "devfreq/201000000.gpu/cur_freq", "200000000\n");
        next(m);
        CHECK(m.gpu() == "awake" && m.gpuMhz() == 200 && m.gpuAwake() < 0);
        put(gpu + "power/runtime_active_time", "5025\n");
        put(gpu + "power/runtime_suspended_time", "9075\n");
        put(gpu + "power/runtime_status", "suspended\n");
        m.setRunning(false);
        const auto before = m.history().size();
        m.setRunning(true); // starts to compare again
        CHECK(m.gpu() == "asleep" && m.gpuAwake() < 0 && m.history().size() == before);
        put(gpu + "power/runtime_active_time", "5050\n");
        put(gpu + "power/runtime_suspended_time", "9150\n");
        next(m);
        CHECK(qAbs(m.gpuAwake() - 0.25) < 0.001);
        CHECK(m.cpu() == 0); // nothing moved
        qunsetenv("ELIOS_SYSROOT");
        qunsetenv("ELIOS_POLL_MS");
    }
    // Desktop entry command lines.
    using A = Applications;
    CHECK((A::parseExec("foot") == QStringList{"foot"}));
    CHECK((A::parseExec("app --x %U \"a b\" 100%%") == QStringList{"app", "--x", "a b", "100%"}));
    CHECK((A::parseExec("sh -c \"echo \\\"$HOME\\\"; x\"") == QStringList{"sh", "-c", "echo \"$HOME\"; x"}));
    CHECK((A::parseExec("a \"\" b") == QStringList{"a", "", "b"}));
    CHECK(A::parseExec("app \"open").isEmpty() && A::parseExec("").isEmpty() && A::parseExec("%f").isEmpty());
    // The sandbox: what is let in, and that nothing of the command can become an option.
    const QStringList box = A::sandbox("org.x.App", {"app", "--bind", "/", "/"}, {}, "/home/tablet", "/run/user/1000", "/run/user/1000/d.guests");
    const QString all = box.join(' ');
    CHECK(box.first() == "bwrap" && box.mid(box.indexOf("--") + 1) == (QStringList{"app", "--bind", "/", "/"}));
    CHECK(all.contains("--bind /home/tablet/.local/share/elios/apps/org.x.App /home/tablet ") && !all.contains("Documents") && !all.contains("--unshare-net"));
    CHECK(all.contains("--unsetenv ELIOS_SOCKET") && all.contains("--unsetenv DBUS_SESSION_BUS_ADDRESS") && !all.contains("--share"));
    for (const QString &word : box.first(box.indexOf("--")))
        CHECK(word != "/" && word != "/home" && word != "/run" + QString("/user") && word != "/var" && word != "/sys");
    const QString more = A::sandbox("a", {"a"}, {false, true}, "/h", "/r", "/d").join(' ');
    CHECK(more.contains("--unshare-net") && more.contains("--bind-try /h/Documents /h/Documents") && !more.contains("/h/.config ") && !more.contains("/h/.config/elios"));
    A::Limits films;
    films.network = false;
    films.films = true;
    const QString cinema = A::sandbox("video", {"elios-video"}, films, "/h", "/r", "/d").join(' ');
    CHECK(cinema.contains("--unshare-net") && cinema.contains("--ro-bind-try /h/Downloads /h/Downloads") && !cinema.contains("--bind-try /h/Downloads") && !cinema.contains("/h/Documents"));
    const QStringList opened = A::sandbox("a", {"a"}, {true, false, "/h/Documents/my --file.pdf"}, "/h", "/r", "/d");
    const qsizetype at = opened.indexOf("/h/Documents/my --file.pdf");
    CHECK(at > 0 && opened[at - 1] == "--ro-bind" && opened[at + 1] == "/run/opened/my --file.pdf" && opened.count("--ro-bind") == 3);
    CHECK(A::parseExec("app -- %U", "/a b/c.pdf") == (QStringList{"app", "--", "file:///a%20b/c.pdf"}));
    CHECK(A::parseExec("app --open=%f %i", "/a b/c.pdf") == (QStringList{"app", "--open=/a b/c.pdf"}) && A::parseExec("app %f") == QStringList{"app"});
    CHECK(Headphones::parseVolume("Volume: 0.40\n") == 0.4 && Headphones::parseVolume("Volume: 1.30 [MUTED]") == 1 && Headphones::parseVolume("no") < 0);
    // The on-screen keyboard: libxkbcommon takes its keymap, and every character is what its key gives.
    const QByteArray text = Keyboard::keymap();
    xkb_context *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    xkb_keymap *map = xkb_keymap_new_from_string(context, text.constData(), XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);
    CHECK(map != nullptr);
    if (map) {
        xkb_state *state = xkb_state_new(map);
        const QString samples = "aZz09 !?'\"\\~|@#$%^&*()_+-={}[]<>,./:;`àÉßŁžÿ€£¥…–“”«¿·×";
        for (const QChar c : samples) {
            const quint32 code = Keyboard::codeFor(c);
            CHECK(code > 0 && code < 248 && char32_t(xkb_state_key_get_utf32(state, code + 8)) == c.unicode());
        }
        CHECK(xkb_state_key_get_one_sym(state, Keyboard::codeFor("BackSpace") + 8) == XKB_KEY_BackSpace && Keyboard::codeFor("あ") == 0);
        CHECK(xkb_keymap_mod_get_index(map, XKB_MOD_NAME_CTRL) == 2 && xkb_keymap_mod_get_index(map, "Mod1") == 3); // Control = 4, Alt = 8
        CHECK(Keyboard::codeFor("a") == 30 && Keyboard::codeFor("m") == 50 && Keyboard::codeFor("/") == 53);
        xkb_state_unref(state);
        xkb_keymap_unref(map);
    }
    xkb_context_unref(context);
    // The catalogue.
    const QVariantList apps = Catalogue::parse("# x|y|z|a|b\none|pkg extra|org.One|One|First|a/b;c/d\nbroken|line\ntwo|p2|t|Two|Second|\n", {"foot", "pkg"});
    CHECK(apps.size() == 2 && apps[0].toMap()["installed"].toBool() && !apps[1].toMap()["installed"].toBool() && apps[0].toMap()["id"] == "org.One" && apps[0].toMap()["types"].toStringList().size() == 2);
    CHECK(Catalogue::progressIn("(3/12) Installing x (1-r0)") == 0.25 && Catalogue::progressIn("OK: 5 MiB") < 0 && Catalogue::progressIn("(1/0) x") < 0);
    CHECK(Wifi::barsFor(-49) == 3 && Wifi::barsFor(-70) == 2 && Wifi::barsFor(-80) == 1 && Wifi::barsFor(-95) == 0);
    // Calculator.
    QJSEngine js;
    const QJSValue calc = js.importModule(QString::fromLocal8Bit(argv[1]));
    const auto eval = [&](const char *t) { const QJSValue v = calc.property("evaluate").call({QString::fromUtf8(t)}); return v.isNull() ? double(NAN) : v.toNumber(); };
    const auto show = [&](double v) { return calc.property("format").call({v}).toString(); };
    CHECK(eval("2+3×4") == 14 && eval("(2+3)×4") == 20 && eval("8÷4÷2") == 1 && eval("2−−3") == 5);
    CHECK(eval("−5+2") == -3 && eval("50%×80") == 40 && eval("2(3)") == 6 && eval(".5+.5") == 1);
    CHECK(qIsNaN(eval("1÷0")) && qIsNaN(eval("2+")) && qIsNaN(eval("")) && qIsNaN(eval("1.2.3")) && qIsNaN(eval("alert(1)")));
    for (const char *deep : {"(", "√", "2^", "sin(", "−"})
        CHECK(qIsNaN(eval(QByteArray(deep).repeated(200000).constData())));
    for (const auto &[text, expected] : std::initializer_list<std::pair<const char *, const char *>>{ // "": doesn't work out
             {"2+3×4", "14"}, {"−3²", "−9"}, {"(−3)²", "9"}, {"2^3^2", "512"}, {"2^−1", "0.5"}, {"200+10%", "220"}, {"200−10%", "180"}, {"50%", "0.5"}, {"200×10%",
             "20"}, {"5+10%×2", "5.2"}, {"sin(30)", "0.5"}, {"sin(180)", "0"}, {"cos(90)", "0"}, {"cos(60)", "0.5"}, {"tan(90)", ""}, {"sin⁻¹(1)", "90"},
             {"cos⁻¹(0.5)", "60"}, {"√9", "3"}, {"√(9+16", "5"}, {"2√9", "6"}, {"2π", "6.28318530718"}, {"3!", "6"}, {"170!+1", "7.25741561531×10^306"}, {"171!",
             ""}, {"2.5!", ""}, {"ln(e)", "1"}, {"log(1000)", "3"}, {"1÷0", ""}, {"0.1+0.2", "0.3"}, {"2(3+4)", "14"}, {"(2)(3)", "6"}, {"1.5×10^21÷3", "5×10^20"},
             {"", ""}, {"2+", ""}, {"()", ""}, {")", ""}, {"2)", ""}, {"5−−3", "8"}, {"√−4", ""}, {"2e", "5.43656365692"}, {"1÷3×3", "1"}, {"100+5%+5%", "110.25"},
             {"5%%", "0.0005"}, {"−2^2", "−4"}, {"1..2", ""}, {"3 4", "34"}, {"π2", "6.28318530718"}, {"sin", ""}, {"sin(", ""}, {"1÷10^9", "1×10^−9"}, {"9^0.5",
             "3"}, {"8^(1÷3)", "2"}, {"(−8)^(1÷3)", ""}, {"tan(45)", "1"}}) {
        const double v = eval(text);
        const bool right = (qIsNaN(v) ? QString() : show(v)) == expected;
        CHECK(right);
        if (!right)
            printf("%s: %s, expected %s\n", text, qPrintable(show(v)), expected);
    }
    const auto radians = [&](const char *t) { return calc.property("evaluate").call({QString::fromUtf8(t), false}).toNumber(); };
    CHECK(radians("sin(π)") == 0 && radians("sin(π÷2)") == 1 && radians("tan⁻¹(1)×4") == M_PI);
    const auto add = [&](const char *t, const char *key) { return calc.property("append").call({QString::fromUtf8(t), QString::fromUtf8(key), true}).toString(); };
    CHECK(add("−3", "²") == "(−3)²" && add("5", "²") == "5²" && add("5", "π") == "π" && add("5", "×") == "5×"); // after a result
    const auto shorter = [&](const char *t) { return calc.property("shorten").call({QString::fromUtf8(t)}).toString(); };
    CHECK(shorter("2+sin⁻¹(") == "2+" && shorter("2+ln(") == "2+" && shorter("12") == "1" && shorter("") == "");
    CHECK(show(0.1 + 0.2) == "0.3" && show(-4) == "−4" && show(-0.0) == "0");
    CHECK(eval(show(1e21).toUtf8().constData()) == 1e21); // a result can be used again
    // Alarms. 24 December 2026 is a Thursday.
    const auto moment = [](const char *t) { return QDateTime::fromString(t, "yyyy-MM-dd HH:mm:ss"); };
    const auto next = [&](const char *line, const char *after) { return Alarms::nextRing(Alarms::parse(line), moment(after)); };
    CHECK(next("1|07:30||on|", "2026-12-24 07:29:59") == moment("2026-12-24 07:30:00") && next("1|07:30||on|", "2026-12-24 07:30:00") == moment("2026-12-25 07:30:00"));
    CHECK(next("1|07:30|12345|on|", "2026-12-25 08:00:00") == moment("2026-12-28 07:30:00") && next("1|07:30|4|on|", "2026-12-24 08:00:00") == moment("2026-12-31 07:30:00"));
    CHECK(next("1|00:00|67|on|", "2026-12-24 08:00:00") == moment("2026-12-26 00:00:00"));
    CHECK(next("1|02:30||on|", "2026-03-29 01:00:00").time().hour() == 3); // an hour that doesn't exist: later, not never
    CHECK(Alarms::parse("").isEmpty() && Alarms::parse("x|07:30||on|").isEmpty() && Alarms::parse("1|25:00||on|").isEmpty() && Alarms::parse("0|07:30||on|").isEmpty());
    CHECK(Alarms::write(Alarms::parse("3|07:30|951|on|Tea | milk")) == "3|07:30|15|on|Tea | milk");
    {
        Config::shared()->set("alarms", QStringList{"1|07:30||on|once", "2|07:30|4|on|weekly", "3|07:30|4|off|off"});
        Alarms alarms;
        alarms.setWatching(true);
        QStringList log;
        QObject::connect(&alarms, &Alarms::ringing, [&](const QString &k, const QString &l) { log << "ring " + k + " " + l; });
        QObject::connect(&alarms, &Alarms::missed, [&](const QString &k, const QString &l) { log << "missed " + k + " " + l; });
        QObject::connect(&alarms, &Alarms::reminder, [&](const QString &t, const QDateTime &d) { log << "remind " + t + " " + d.toString("dd HH:mm"); });
        const auto run = [&](const char *t) { log.clear(); alarms.check(moment(t)); return log.join(", "); };
        run("2000-01-01 00:00:00");
        CHECK(run("2026-12-24 07:29:00") == ""); // the clock was set: nothing is made up for
        CHECK(run("2026-12-24 07:30:00") == "ring alarm once, ring alarm weekly" && run("2026-12-24 07:30:01") == "");
        CHECK(!Alarms::parse(Config::shared()->value("alarms").toStringList()[0])["on"].toBool() && Alarms::parse(Config::shared()->value("alarms").toStringList()[1])["on"].toBool());
        run("2026-12-31 07:20:00");
        CHECK(run("2026-12-31 09:00:00") == "missed alarm weekly"); // it slept
        Config::shared()->set("timerEnd", double(moment("2026-12-31 09:10:00").toMSecsSinceEpoch()));
        CHECK(run("2026-12-31 09:09:59") == "" && run("2026-12-31 09:10:00") == "ring timer " && run("2026-12-31 09:10:01") == "");
        // The calendar's reminders, on an event written meanwhile.
        Calendar calendar;
        QVariantMap e{{"title", "Choir, high; low\nsecond"}, {"date", "2026-12-31"}, {"start", "19:00"}, {"end", "20:30"}, {"repeat", "weekly"}, {"remind", 60}, {"notes", QString(200, u'ß')}, {"colour", 4}};
        CHECK(calendar.save(e) == "" && calendar.on("2027-01-07").size() == 1 && calendar.on("2027-01-08").isEmpty() && calendar.on("2026-12-24").isEmpty());
        run("2026-12-31 17:59:00");
        CHECK(run("2026-12-31 18:00:00") == "remind Choir, high; low\nsecond 31 19:00" && run("2026-12-31 18:01:00") == "");
        run("2027-01-07 17:59:59");
        CHECK(run("2027-01-07 18:00:00").startsWith("remind Choir"));
        const QVariantMap back = Calendar().on("2026-12-31").value(0).toMap(); // read by another program
        { // The search: the next day of a repeated one, all words, any case, nothing older.
            const auto found = [&](const char *text, const char *from) { const QVariantMap f = calendar.find(text, from).value(0).toMap(); return f["day"].toString() + ' ' + f["time"].toString(); };
            CHECK(found("choir", "2026-12-31") == "2026-12-31 19:00" && found("LOW cho", "2027-01-01") == "2027-01-07 19:00" && found("cello", "2027-01-01") == " " && found(" ", "2027-01-01") == " " && found("choir", "x") == " ");
        }
        CHECK(back["title"] == e["title"] && back["notes"] == e["notes"] && back["start"] == "19:00" && back["end"] == "20:30" && back["remind"] == 60 && back["colour"] == 4 && back["repeat"] == "weekly");
        QFile file(home.path() + "/Documents/Calendar.ics");
        CHECK(file.open(QIODevice::ReadOnly));
        for (const QByteArray &l : file.readAll().split('\n'))
            CHECK(l.size() <= 76 && (l.isEmpty() || l.endsWith('\r')));
        e["end"] = "18:00";
        CHECK(calendar.save(e) != "" && calendar.on("2026-12-31").size() == 1);
        CHECK(calendar.remove(back["uid"].toString()) == "" && calendar.on("2026-12-31").isEmpty());
    }
    // A calendar from elsewhere: other zones, several days, and what EliOS doesn't know stays in the file.
    const QByteArray foreign = "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nX-WR-CALNAME:Home\r\nBEGIN:VEVENT\r\nUID:1\r\nDTSTART:20261224T230000Z\r\nSUMMARY:Lat\r\n e\r\nATTENDEE:mailto:a@b\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nUID:2\r\nDTSTART;TZID=America/New_York:20261224T080000\r\nDTEND;TZID=America/New_York:20261224T090000\r\nSUMMARY:Call\r\nBEGIN:VALARM\r\nTRIGGER:-P1DT1H\r\nEND:VALARM\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nUID:3\r\nDTSTART;VALUE=DATE:20270130\r\nDTEND;VALUE=DATE:20270202\r\nRRULE:FREQ=MONTHLY;UNTIL=20270501\r\nEND:VEVENT\r\nBEGIN:VEVENT\r\nSUMMARY:no date\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n";
    QByteArray rest;
    const QList<Calendar::Event> read = Calendar::parse(foreign, &rest);
    CHECK(read.size() == 3 && rest == "X-WR-CALNAME:Home\r\n");
    if (read.size() == 3) {
        CHECK(read[0].title == "Late" && read[0].date == QDate(2026, 12, 25) && read[0].start == QTime(0, 0));
        CHECK(read[1].start == QTime(14, 0) && read[1].end == QTime(15, 0) && read[1].remind == 1500);
        const auto covers = [&](int y, int m, int d) { return read[2].covers(QDate(y, m, d)); };
        CHECK(read[2].days == 3 && covers(2027, 1, 30) && covers(2027, 2, 1) && !covers(2027, 2, 2) && covers(2027, 3, 30) && covers(2027, 4, 1) && !covers(2027, 5, 30) && !covers(2027, 1, 29));
        const QByteArray again = Calendar::write(read, rest);
        CHECK(again.contains("ATTENDEE:mailto:a@b") && again.contains("X-WR-CALNAME:Home") && Calendar::parse(again).size() == 3);
    }
    {
        // The finer rules of other calendars.
        const auto days = [](const QByteArray &body, int most = 6) {
            const QList<Calendar::Event> all = Calendar::parse("BEGIN:VCALENDAR\r\n" + body + "END:VCALENDAR\r\n");
            QStringList out;
            for (QDate day(2027, 1, 1); day < QDate(2030, 1, 1) && out.size() < most; day = day.addDays(1))
                for (const Calendar::Event &e : all)
                    if (e.startsOn(day))
                        out << day.toString("yyMMdd");
            return out.join(' ');
        };
        const auto rule = [](const char *start, const char *r, const char *more = "") {
            return QByteArray("BEGIN:VEVENT\r\nUID:a\r\nDTSTART:") + start + "T090000\r\nRRULE:" + r + "\r\n" + more + "END:VEVENT\r\n"; };
        CHECK(days(rule("20270104", "FREQ=WEEKLY;BYDAY=MO,WE")) == "270104 270106 270111 270113 270118 270120");
        CHECK(days(rule("20270106", "FREQ=WEEKLY;INTERVAL=2;BYDAY=MO,WE"), 4) == "270106 270118 270120 270201");
        CHECK(days(rule("20270104", "FREQ=WEEKLY;COUNT=3;BYDAY=MO,WE")) == "270104 270106 270111");
        CHECK(days(rule("20270104", "FREQ=DAILY;INTERVAL=3;COUNT=2")) == "270104 270107");
        CHECK(days(rule("20270112", "FREQ=MONTHLY;BYDAY=2TU"), 3) == "270112 270209 270309");
        CHECK(days(rule("20270129", "FREQ=MONTHLY;BYDAY=-1FR"), 3) == "270129 270226 270326");
        CHECK(days(rule("20271125", "FREQ=YEARLY;BYMONTH=11;BYDAY=4TH")) == "271125 281123 291122");
        CHECK(days(rule("20270104", "FREQ=WEEKLY;UNTIL=20270125T235959Z", "EXDATE:20270111T090000,20270118T090000\r\n")) == "270104 270125");
        const QByteArray moved = "BEGIN:VEVENT\r\nUID:a\r\nRECURRENCE-ID:20270111T090000\r\nDTSTART:20270112T100000\r\nSUMMARY:moved\r\nEND:VEVENT\r\n";
        CHECK(days(moved + rule("20270104", "FREQ=WEEKLY;COUNT=3")) == "270104 270112 270118");
        CHECK(days(rule("20270104", "FREQ=WEEKLY;COUNT=3") + "BEGIN:VEVENT\r\nUID:a\r\nRECURRENCE-ID:20270111T090000\r\nDTSTART:20270111T090000\r\nSTATUS:CANCELLED\r\nEND:VEVENT\r\n") == "270104 270118");
        CHECK(days(rule("20270104", "FREQ=WEEKLY;INTERVAL=0;COUNT=-1;BYDAY=XX,,99MO"), 2) != "never");
        // What the app doesn't edit stays when the title is changed.
        Calendar calendar;
        QFile file(home.path() + "/Documents/Calendar.ics");
        CHECK(file.open(QIODevice::WriteOnly) && file.write("BEGIN:VCALENDAR\r\n" + rule("20270104", "FREQ=WEEKLY;BYDAY=MO,WE", "EXDATE:20270106T090000\r\n") + "END:VCALENDAR\r\n") > 0);
        file.close();
        calendar.refresh();
        QVariantMap e = calendar.on("2027-01-04").value(0).toMap();
        e["title"] = "Choir";
        CHECK(calendar.save(e) == "" && calendar.on("2027-01-13").size() == 1 && calendar.on("2027-01-06").isEmpty() && calendar.on("2027-01-04").value(0).toMap()["title"] == "Choir");
        CHECK(calendar.take(home.path() + "/none.ics") == "" && calendar.count(home.path() + "/none.ics") == -1 && calendar.count(file.fileName()) == 1);
        CHECK(calendar.take(file.fileName()) == "" && calendar.on("2027-01-13").size() == 1); // the same again is no second one
        file.remove();
        // Calendars that are followed.
        CHECK(Feed::cleaned(" webcal://a.example/x.ics ") == "https://a.example/x.ics" && Feed::cleaned("a.example/x?k=1") == "https://a.example/x?k=1");
        CHECK(Feed::cleaned("").isEmpty() && Feed::cleaned("file:///etc/passwd").isEmpty() && Feed::cleaned("hello").isEmpty() && Feed::cleaned("two words.example").isEmpty());
        CHECK(calendar.follow({{"address", "nonsense"}}) != "" && calendar.feeds().isEmpty());
        CHECK(calendar.follow({{"address", "webcal://school.example/feeds/calendars/user_1.ics"}, {"colour", 3}, {"remind", 60}}) == "" && calendar.feeds().size() == 1);
        CHECK(calendar.follow({{"address", "https://school.example/feeds/calendars/user_1.ics"}}) != "" && calendar.feeds().size() == 1);
        QVariantMap feed = calendar.feeds().value(0).toMap();
        CHECK(feed["shown"] == "school.example" && QFileInfo(Feed::folder()).permissions().testAnyFlags(QFile::ReadOther | QFile::ReadGroup) == false);
        CHECK(!QFileInfo(Feed::folder() + "/list.json").permissions().testAnyFlags(QFile::ReadOther | QFile::ReadGroup));
        QFile fetched(Feed::file(feed["id"].toString())); // as Canvas writes it, with its doubled parameter
        CHECK(fetched.open(QIODevice::WriteOnly) && fetched.write("BEGIN:VCALENDAR\r\nBEGIN:VEVENT\r\nUID:event-assignment-7\r\nDTSTART;VALUE=DATE;VALUE=DATE:20270301\r\nSUMMARY:Essay [HIST]\r\n"
            "URL:https://school.example/calendar?include_contexts=course_5&month=03&year=2027#assignment_7\r\nLOCATION:Room 3\r\nEND:VEVENT\r\n"
            "BEGIN:VEVENT\r\nUID:event-assignment-8\r\nDTSTART:20270302T120000\r\nDTEND:20270302T120000\r\nSUMMARY:Quiz\r\nURL:javascript:alert(1)\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n") > 0);
        fetched.close();
        calendar.refresh();
        const QVariantMap essay = calendar.on("2027-03-01").value(0).toMap(), quiz = calendar.on("2027-03-02").value(0).toMap();
        CHECK(essay["title"] == "Essay [HIST]" && essay["allDay"].toBool() && essay["colour"] == 3 && essay["from"] == "school.example" && essay["notes"] == "Room 3" && essay["link"].toString().endsWith("#assignment_7"));
        CHECK(quiz["start"] == "12:00" && quiz["link"] == "");
        CHECK(calendar.due(moment("2027-03-02 10:59:00"), moment("2027-03-02 11:00:00")).size() == 1);
        feed["on"] = false;
        CHECK(calendar.follow(feed) == "" && calendar.on("2027-03-02").isEmpty());
        CHECK(!QFile::exists(home.path() + "/Documents/Calendar.ics")); // nothing of it gets into the user's own
        CHECK(calendar.unfollow(feed["id"].toString()) == "" && calendar.feeds().isEmpty() && !fetched.exists());
        Feed f;
        const qint64 now = 1800000000000;
        f.got = f.tried = now - 10 * 60000;
        CHECK(!f.stale(15, now) && f.stale(10, now) && f.stale(0, now));
        f.got = now - 200 * 60000;
        CHECK(!f.stale(180, now)); // failed ten minutes ago
        f.tried = now - 16 * 60000;
        CHECK(f.stale(180, now));
    }
    for (const char *broken : {"", "BEGIN:VEVENT", "BEGIN:VEVENT\nDTSTART:\nEND:VEVENT", "BEGIN:VEVENT\nDTSTART:99999999T999999Z\nEND:VEVENT", "\n\n:::\nEND:VEVENT\n"})
        CHECK(Calendar::parse(broken).isEmpty());
    // The bells: loud, never clipped, and silent at the end.
    for (const bool alarm : {true, false}) {
        const QByteArray sound = Chime::samples(alarm);
        const auto *v = reinterpret_cast<const qint16 *>(sound.constData());
        int peak = 0;
        for (qsizetype i = 0; i < sound.size() / 2; i++)
            peak = std::max(peak, std::abs(int(v[i])));
        CHECK(peak > 20000 && peak <= 26000 && std::abs(int(v[sound.size() / 2 - 1])) < 50);
    }
    // Drawing, and taking it back.
    SketchPad pad;
    pad.setSize(QSizeF(400, 300));
    pad.load("");
    const auto stroke = [&](double y) { pad.begin({50, y}); for (int x = 60; x <= 350; x += 10) pad.extend({double(x), y}); pad.end(); };
    const auto dark = [&](int x, int y) { return qGray(pad.page().pixel(x, y)) < 60; };
    stroke(100);
    const QImage one = pad.page().copy();
    CHECK(dark(200, 100) && !dark(200, 130) && pad.modified() && pad.canUndo() && !pad.canRedo());
    stroke(200);
    CHECK(dark(200, 200));
    pad.undo();
    CHECK(pad.page() == one && pad.canRedo());
    pad.undo();
    CHECK(!dark(200, 100) && !pad.canUndo());
    pad.redo(); pad.redo();
    CHECK(dark(200, 100) && dark(200, 200) && !pad.canRedo());
    pad.setProperty("tool", "eraser");
    stroke(100);
    CHECK(!dark(200, 100) && dark(200, 200));
    const QString sketch = pad.create();
    CHECK(sketch.startsWith(home.path() + "/Pictures/Sketches/") && pad.save(sketch) == "" && !pad.modified());
    const QImage saved = pad.page().copy();
    CHECK(pad.load(sketch) && pad.page() == saved && !pad.load("/nowhere.png"));
    for (int i = 0; i < 200; i++) // undo has an end, and so has its memory
        stroke(i % 290 + 5);
    int steps = 0;
    while (pad.canUndo()) { pad.undo(); steps++; }
    CHECK(steps > 20 && steps < 200);
    { // A backup of the user's things, put back beside what is there
        QTemporaryDir from, to;
        const auto put = [](const QString &path, const QByteArray &text) { QDir().mkpath(QFileInfo(path).path()); QFile f(path); return f.open(QIODevice::WriteOnly) && f.write(text) == text.size(); };
        const auto got = [](const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("-"); };
        const QString f = from.path(), t = to.path(), own = QDir::homePath() + "/.local/share/elios/";
        CHECK(Backup::takeIn(f, t)["error"].toString().contains("no backup"));
        Config::shared()->set("bookSize", 120);
        put(own + "words", "alpha 5\n"); put(own + "reader.json", R"({"/a.pdf":{"page":3}})");
        CHECK(Backup::collect(f) && got(f + "/EliOS/settings.json").contains("bookSize") && got(f + "/EliOS/words") == "alpha 5\n");
        put(f + "/EliOS/settings.json", R"({"bookSize":140,"volume":"loud","dock":"foot","homeHidden":["a","b"],"developer":true,"fileApps":["evil"],"nonsense":1,"clock24h":false,"wallpaper":{"a":1}})");
        put(f + "/EliOS/words", "alpha 9\nbeta 3\nno number\n x 3\ngamma -1\na b 3\n"); put(f + "/EliOS/reader.json", R"({"/a.pdf":{"page":9},"/b.pdf":{"page":4},"/c.pdf":7})");
        const QString mark = QString(40, 'a') + ".json"; put(f + "/EliOS/marks/" + mark, R"({"marks":[]})"); put(f + "/EliOS/marks/evil.json", "{}"); put(f + "/EliOS/marks/" + QString(40, 'b') + ".json", "no");
        put(f + "/EliOS/websites.json", R"([{"name":"A site","address":"https://example.com/x"},{"name":"B","address":"file:///etc/passwd"},{"name":"C\nExec=sh","address":"https://example.org/"}])");
        put(f + "/EliOS/calendars.json", R"([{"name":"School","address":"webcal://example.com/c.ics","colour":99},{"address":"file:///etc/passwd"},{"id":"../../x","address":"https://example.com/d.ics"}])");
        put(f + "/Documents/Notes/one.txt", "one"); put(f + "/Documents/both.txt", "theirs"); put(f + "/Documents/.hidden", "h"); put(f + "/Pictures/same.png", "same"); put(f + "/Elsewhere/x", "x");
        QFile::link("/etc/passwd", f + "/Documents/link"); put(t + "/Documents/both.txt", "my own"); put(t + "/Pictures/same.png", "same");
        const QVariantMap r = Backup::takeIn(f, t);
        CHECK(r["error"].toString().isEmpty() && r["files"].toInt() == 3 && r["beside"].toStringList() == QStringList{"both (2).txt"});
        CHECK(got(t + "/Documents/Notes/one.txt") == "one" && got(t + "/Documents/both.txt") == "my own" && got(t + "/Documents/both (2).txt") == "theirs" && got(t + "/Documents/.hidden") == "h");
        CHECK(!QFileInfo::exists(t + "/Elsewhere") && !QFileInfo(t + "/Documents/link").isSymLink() && QDir(t + "/Pictures").entryList(QDir::Files).size() == 1);
        const auto now = [](const char *key) { return Config::shared()->value(key); };
        CHECK(now("bookSize") == 120 && now("volume") == 0.75 && now("dock").toStringList().size() == 3 && now("homeHidden").toStringList() == (QStringList{"a", "b"}) && now("clock24h") == false);
        CHECK(now("developer") == false && now("fileApps").toStringList().isEmpty() && !now("nonsense").isValid() && now("wallpaper") == "scan");
        CHECK(got(own + "words") == "alpha 5\nbeta 3\n" && got(own + "reader.json") == R"({"/a.pdf":{"page":3},"/b.pdf":{"page":4}})");
        CHECK(QDir(own + "marks").entryList(QDir::Files) == QStringList{mark});
        const auto sites = Applications::sites();
        CHECK(sites.size() == 2 && sites[0] == std::pair(QString("A site"), QString("https://example.com/x")) && sites[1].first == "C Exec=sh");
        const auto feeds = Feed::all();
        CHECK(feeds.size() == 2 && feeds[0].address == "https://example.com/c.ics" && feeds[0].colour == 5 && feeds[0].name == "School" && !feeds[1].id.contains('.'));
        put(f + "/Pictures/same.png", "same"); Backup::takeIn(f, t); CHECK(Applications::sites().size() == 2 && Feed::all().size() == 2 && QDir(t + "/Pictures").entryList(QDir::Files).size() == 1); // twice
        for (const char *key : {"bookSize", "homeHidden", "clock24h"}) Config::shared()->reset(key);
        Feed::write({}); QFile::remove(own + "words"); QFile::remove(own + "reader.json"); QDir(own + "marks").removeRecursively();
        for (const char *name : {"web-example-com", "web-example-org"}) QFile::remove(QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation) + '/' + name + ".desktop");
    }
    { // Study cards
        const QJSValue m = js.importModule(QFileInfo(QString::fromLocal8Bit(argv[1])).path() + "/cards.mjs");
        CHECK(!m.isError());
        const auto cards = [&](const char *t) { QStringList out; const QVariantList l = m.property("read").call({QString::fromUtf8(t)}).toVariant().toList(); for (const QVariant &v : l) out << v.toMap()["front"].toString() + '|' + v.toMap()["back"].toString(); return out.join('\n'); };
        CHECK(cards("Title - not a card\nmitosis – division\n- der Hund = the dog\n1. H2O: water\n**osmosis** — *slow* flow\na\tb") == QString::fromUtf8("mitosis|division\nder Hund|the dog\nH2O|water\nosmosis|slow flow\na|b"));
        CHECK(cards("T\nwell-known - famous\n# Part: one\njust a line\nhttps://example.com\nat 10:30\n--- - ---\n = x\nx = \n☐ milk") == "well-known|famous");
        CHECK(cards("T\r\na: b\r\n") == "a|b" && cards("") == "" && cards("a - b") == "");
        // What isn't known comes back after three others, until it is; it counts as missed once.
        QJSValue round = m.property("begin").call({5, js.evaluate("() => 0.999")}); // in this order
        const auto pile = [&] { QString out; for (const QVariant &v : round.property("pile").toVariant().toList()) out += v.toString(); return out; };
        const auto answer = [&](bool knew) { round = m.property("answer").call({round, knew}); return pile(); };
        CHECK(pile() == "01234" && answer(false) == "12304" && answer(true) == "2304" && answer(true) == "304" && answer(true) == "04" && answer(false) == "40" && answer(true) == "0" && answer(false) == "0" && answer(true) == "" && answer(true) == "");
        CHECK(round.property("missed").toVariant().toList().size() == 1 && round.property("count").toInt() == 5);
        QString all = m.property("begin").call({200}).property("pile").toVariant().toStringList().join(' ');
        QStringList sorted = all.split(' '); std::sort(sorted.begin(), sorted.end()); sorted.removeDuplicates();
        CHECK(sorted.size() == 200);
        // It is read again at every letter typed: a long note must not make that slow.
        QString many = "T\n";
        for (int i = 0; i < 1000; i++) many += i % 3 ? "The water comes in the evening, and the wall keeps the warmth of the day.\n" : "word – meaning of it\n";
        QElapsedTimer t; t.start();
        CHECK(m.property("read").call({many}).property("length").toInt() == 334);
        printf("cards: %.1f ms for a note of 1000 lines\n", t.nsecsElapsed() / 1e6);
    }
    { // The search on the home screen: what is a sum, and what Return opens.
        const QJSValue m = js.importModule(QFileInfo(QString::fromLocal8Bit(argv[1])).path() + "/../shell/finding.mjs");
        CHECK(!m.isError());
        const auto sum = [&](const char *t) { const QString w = m.property("written").call({QString::fromUtf8(t)}).toString(); return w.isEmpty() ? QString() : show(eval(w.toUtf8())); };
        CHECK(sum("12*7") == "84" && sum("12 x 7 =") == "84" && sum("1,5 + 1.5") == "3" && sum("sqrt(9)") == "3" && sum("200+10%") == "220" && sum("2^10") == "1024" && sum("10 - 4") == "6");
        CHECK(sum("2048") == "" && sum("e") == "" && sum("beans") == "" && sum("2026-12-24") == "" && sum("24.12.2026") == "" && sum("24/12/2026") == "" && sum("") == "");
        CHECK(sum("1,000 + 500") == "1500" && sum("1,234,567.5*2") == "2469135" && sum("0,125*2") == "0.25" && sum("2*1,5") == "3");
        const QJSValue u = js.importModule(QFileInfo(QString::fromLocal8Bit(argv[1])).path() + "/../shell/units.mjs");
        const auto to = [&](const char *t) { const QJSValue v = u.property("convert").call({QString::fromUtf8(t)}); return v.isObject() ? QString::number(v.property("value").toNumber(), 'g', 8) + ' ' + v.property("unit").toString() : QString(); };
        const auto is = [&](const char *t, const char *want) { const QString got = to(t); if (got != QString::fromUtf8(want)) printf("     \"%s\" is \"%s\"\n", t, qPrintable(got)); return got == QString::fromUtf8(want); };
        CHECK(!u.isError() && is("5 mi in km", "8.04672 km") && is("72 F to C", "22.222222 °C") && is("-40 °C in °F", "-40 °F") && is("0 degrees celsius in kelvin", "273.15 K") && is("32F in c", "0 °C"));
        CHECK(is("1/2 cup in ml", "118.29412 ml") && is("5 1/2 ft in inches", "66 in") && is("5'11\" in cm", "180.34 cm") && is("5 ft 11 in to cm", "180.34 cm") && is("5 in in cm", "12.7 cm") && is("1,000 ft in m", "304.8 m") && is("2,5 kg in lbs", "5.5115566 lb"));
        CHECK(is("1 mi in mm", "1609344 mm") && is("100 km/h in mph", "62.137119 mph") && is("180 degrees in rad", "3.1415927 rad") && is("1 acre in m2", "4046.8564 m²") && is("10 square feet in sq m", "0.9290304 m²") && is("2 gallons into liters", "7.5708236 l") && is("1 cubic meter in l = ?", "1000 l"));
        CHECK(is("3 days in hours", "72 h") && is("1 GB in MB", "1000 MB") && is("1 atm in kPa", "101.325 kPa") && is("8 fl oz in cups", "1 cup") && is("500 kcal in kJ", "2092 kJ"));
        for (const char *none : {"5 mi", "5 mi in kg", "beans in a pot", "5 in km", "1/0 m in cm", "in", "", "5 to 6", "born in 2005 in m", "1.2.3 m in cm", "meet at 5 in m"})
            CHECK(is(none, ""));
        const auto rows = [&](const char *text) { return m.property("rows").call({QString(text), js.newArray(), js.newArray(), "", js.newArray(), js.newArray()}); };
        const auto web = [&](const char *text) { return rows(text).property(0).property("open").toString(); };
        CHECK(web("fish & chips") == "https://duckduckgo.com/?q=fish%20%26%20chips" && web("example.com/a") == "https://example.com/a" && web("http://a.org") == "http://a.org" && web("javascript:alert(1)").startsWith("https://duckduckgo.com/"));
        CHECK(rows("  ").property("length").toInt() == 0 && rows("a").property("length").toInt() == 0);
        const QJSValue only = rows("beans");
        CHECK(m.property("chosen").call({only, 0, false}).isNull() && m.property("chosen").call({only, 0, true}).property("kind").toString() == "web" && m.property("chosen").call({js.newArray(), 0, true}).toVariant().isNull());
    }
    { // The way to a browser's socket: no links, which the app could have planted.
        QTemporaryDir there;
        const QString own = there.path() + "/.local/share/elios/apps/web-a/.local/share/elios";
        QDir().mkpath(own + "/elios-web");
        QLocalServer server;
        CHECK(WebSound::reach(there.path(), "web-a") == -1 && server.listen(own + "/elios-web/web-a.sock"));
        const int good = WebSound::reach(there.path(), "web-a");
        CHECK(good >= 0 && WebSound::reach(there.path(), "../web-a") == -1 && WebSound::reach(there.path(), "") == -1 && WebSound::reach(there.path(), "web-b") == -1);
        close(good);
        QFile::rename(own + "/elios-web/web-a.sock", own + "/elios-web/other");
        CHECK(QFile::link(own + "/elios-web/other", own + "/elios-web/web-a.sock") && WebSound::reach(there.path(), "web-a") == -1);
        QFile::remove(own + "/elios-web/web-a.sock");
        QFile::rename(own + "/elios-web/other", own + "/elios-web/web-a.sock");
        CHECK(QDir().rename(own + "/elios-web", own + "/moved") && QFile::link(own + "/moved", own + "/elios-web") && WebSound::reach(there.path(), "web-a") == -1);
    }
    { // What it finds on the disk.
        QTemporaryDir there;
        const auto put = [&](const char *name, const QByteArray &text) { const QString p = there.path() + '/' + name; QDir().mkpath(QFileInfo(p).path()); QFile f(p); return f.open(QIODevice::WriteOnly) && f.write(text) == text.size(); };
        CHECK(put("Documents/Notes/a.txt", "Biology\n\nBeans climb.\n") && put("Documents/Notes/b.md", "Beans\nsoup") && put("Documents/Notes/c.txt", QByteArray("Long\n") + QByteArray(500, 'x') + " beans " + QByteArray(500, 'y')));
        CHECK(put("Downloads/School/Beans report.pdf", "") && put("Pictures/my beans.png", "") && put(".cache/beans", "") && put("Documents/other.txt", "beans"));
        CHECK(QFile::link("/", there.path() + "/beans everywhere"));
        std::atomic_bool stop = false;
        const auto names = [&](const char *text) { QStringList out; for (const QVariant &v : Finder::search(there.path(), text, stop)) out << v.toMap()["title"].toString(); std::sort(out.begin(), out.end()); return out.join('|'); };
        CHECK(names("BEANS") == "Beans|Beans report.pdf|Biology|Long|my beans.png" && names("beans climb") == "Biology" && names("report beans") == "Beans report.pdf" && names("nothing") == "" && names("") == "");
        for (const QVariant &v : Finder::search(there.path(), "beans", stop)) {
            const QVariantMap f = v.toMap();
            if (f["title"] == "Biology") CHECK(f["detail"] == "Beans climb." && f["kind"] == "note");
            if (f["title"] == "Beans") CHECK(f["detail"] == "");
            if (f["title"] == "Long") CHECK(f["detail"].toString().contains(" beans ") && f["detail"].toString().size() <= 160);
            if (f["title"] == "my beans.png") CHECK(f["detail"] == "Pictures" && f["kind"] == "file");
        }
        stop = true;
        CHECK(names("beans") == "");
        const QByteArray before = qgetenv("XDG_RUNTIME_DIR");
        qputenv("XDG_RUNTIME_DIR", there.path().toUtf8());
        CHECK(Asked::leave("elios-notes", "/a b\nc") && Asked::take("elios-files") == "" && Asked::take("elios-notes") == "/a b\nc" && Asked::take("elios-notes") == "" && !Asked::leave("../x", "y") && !Asked::leave("", "y"));
        CHECK(Asked::leave("elios-notes", "old"));
        QFile old(there.path() + "/elios-asked-elios-notes");
        CHECK(old.open(QIODevice::ReadWrite) && old.setFileTime(QDateTime::currentDateTime().addSecs(-100), QFileDevice::FileModificationTime));
        old.close();
        CHECK(Asked::take("elios-notes") == "" && !QFile::exists(old.fileName()));
        qputenv("XDG_RUNTIME_DIR", before);
    }
    { // Addresses, as the browser understands them
        QJSEngine js;
        const QJSValue m = js.importModule(QFileInfo(QString::fromLocal8Bit(argv[1])).path() + "/../web/sites.mjs");
        CHECK(!m.isError());
        const auto call = [&](const char *f, const QJSValueList &a) { return m.property(f).call(a); };
        const auto meant = [&](const char *text) { return call("meant", {QString(text), "https://s/?q=%s"}).toString(); };
        CHECK(meant("example.com") == "https://example.com" && meant(" Example.org/a?b=c#d ") == "https://Example.org/a?b=c#d" && meant("example.com:8443/x") == "https://example.com:8443/x");
        CHECK(meant("http://example.com") == "http://example.com" && meant("192.168.1.1") == "http://192.168.1.1" && meant("localhost:8000/x") == "http://localhost:8000/x");
        CHECK(meant("fish & chips") == "https://s/?q=fish%20%26%20chips" && meant("fish") == "https://s/?q=fish" && meant("3.14") == "https://s/?q=3.14" && meant("") == "");
        CHECK(meant("javascript:alert(1)").startsWith("https://s/") && meant("file:///etc/passwd").startsWith("https://s/") && meant("data:text/html,x").startsWith("https://s/"));
        CHECK(meant("bank.com@evil.org").startsWith("https://s/")); // a name in front of the place would mislead
        const auto host = [&](const char *a) { return call("hostOf", {QString(a)}).toString(); };
        CHECK(host("https://A.Example.com:80/x") == "a.example.com" && host("https://youtube.com@evil.org/") == "evil.org" && host("https://evil.org/youtube.com") == "evil.org");
        CHECK(host("file:///x") == "" && host("about:blank") == "" && host("https://[::1]:80/") == "[::1]");
        QJSValue sites = js.newArray(2);
        sites.setProperty(0, "youtube.com"); sites.setProperty(1, "youtu.be");
        const auto belongs = [&](const char *a) { return call("belongs", {QString(a), sites}).toBool(); };
        CHECK(belongs("https://m.youtube.com/watch?v=1") && belongs("https://youtu.be/x") && !belongs("https://notyoutube.com/") && !belongs("https://youtube.com.evil.org/") && !belongs(""));
        const auto school = [&](const char *a) { return call("canvasHome", {QString(a)}).toString(); };
        CHECK(school(" https://School.instructure.com/login ") == "https://school.instructure.com/" && school("canvas.school.edu") == "https://canvas.school.edu/" && school("school") == "" && school("a b.com") == "");
        // What was visited, what the address line suggests from it, and what was open.
        QJSValue list = js.newArray(0);
        for (const char *p : {"https://www.bbc.com/news|News of the day", "https://beans.org/soil|Warm soil", "https://bbc.com/sport|Sport", "https://www.bbc.com/news|News", "javascript:alert(1)|x"})
            list = call("visited", {list, QString(p).section('|', 0, 0), QString(p).section('|', 1)});
        CHECK(list.property("length").toInt() == 3 && list.property(0).property("title").toString() == "News");
        CHECK(call("visited", {list, "https://a.org/" + QString(400, 'x'), "long"}).property("length").toInt() == 3);
        for (int i = 0; i < 400; i++)
            list = call("visited", {list, QString("https://site%1.org/").arg(i), i % 2 ? "Odd" : ""});
        CHECK(list.property("length").toInt() == 300 && list.property(1).property("title").toString() == "https://site398.org/");
        QJSValue kept = call("visited", {js.newArray(0), "https://beans.org/", "All about soil"});
        const auto suggested = [&](const char *text) {
            const QJSValue found = call("suggested", {kept, call("visited", {call("visited", {js.newArray(0), "https://www.soil.net/", "Net"}), "http://beans.org/", "again"}), QString(text), 2});
            QStringList out;
            for (int i = 0; i < found.property("length").toInt(); i++)
                out << found.property(i).property("address").toString();
            return out.join(' ');
        };
        CHECK(suggested("Soil") == "https://www.soil.net/ https://beans.org/" && suggested("bean") == "https://beans.org/" && suggested("soil about") == "https://beans.org/" && suggested("fish") == "" && suggested(" ") == "");
        const auto open = [&](const char *text) { const QJSValue o = call("open", {QString(text)}); return QString("%1 %2 %3").arg(o.property("pages").property("length").toInt()).arg(o.property("current").toInt()).arg(o.property("tries").toInt()); };
        CHECK(open("") == "0 0 0" && open("[]") == "0 0 0" && open("null") == "0 0 0" && open("{\"pages\":5}") == "0 0 0");
        CHECK(open(R"({"pages":[{"address":"https://a.org/"},{"address":"file:///x"},null,{"address":"http://b.org/"}],"current":7,"tries":1})") == "2 1 1");
    }
    { // Websites as apps: any address goes into the entry and comes out of it unchanged
        const QStringList odd{"https://example.com/", "https://example.com/a%20b?x=%25&y=$HOME`id`\"z", "https://example.com/%u/%f#%%"};
        for (const QString &a : odd) {
            const QUrl url(a);
            const QString entry = Applications::siteEntry("web-example-com", "Name\nExec=evil \\n", url);
            QString exec;
            for (const QString &line : entry.split('\n'))
                if (line.startsWith("Exec="))
                    exec = exec.isEmpty() ? line.mid(5) : "twice";
            CHECK((Applications::parseExec(exec) == QStringList{"elios-web", "--id", "web-example-com", "--app", url.toString(QUrl::FullyEncoded)}));
        }
        Applications apps;
        CHECK(apps.addSite("X", "javascript:alert(1)").isEmpty() && apps.addSite("X", "file:///etc/passwd").isEmpty() && apps.addSite("X", "http://example.com").isEmpty() && apps.addSite("X", "nonsense").isEmpty() && apps.addSite("X", "https://a:b@example.com").isEmpty() && apps.addSite(" ", "example.com").isEmpty());
        const QString id = apps.addSite("Docs", "docs.example.com/x"), second = apps.addSite("More docs", "docs.example.com");
        CHECK(id == "web-docs-example-com" && second == "web-docs-example-com-2");
        CHECK(apps.find(id)["name"] == "Docs" && apps.find(id)["site"].toBool() && !apps.find(id)["trusted"].toBool());
        CHECK(!apps.removeSite("elios-files") && !apps.removeSite("web-../x") && apps.removeSite(id) && !apps.removeSite(id) && apps.find(id).isEmpty() && apps.removeSite(second));
        const QStringList box = Applications::sandbox("web", {"elios-web"}, {.look = "green dark 24", .downloads = true}, "/home/x", "/run/x", "/run/d");
        const QStringList plain = Applications::sandbox("other", {"other"}, {}, "/home/x", "/run/x", "/run/d");
        CHECK(box.contains("/home/x/Downloads") && !box.contains("/home/x/Documents") && box.contains("ELIOS_LOOK") && !plain.contains("/home/x/Downloads"));
    }
    { // Storage: what is counted where, and that deleting stops at links
        QTemporaryDir root;
        const QString h = root.path() + "/home", outside = root.path() + "/outside";
        const auto put = [](const QString &path, int kilobytes) {
            QDir().mkpath(QFileInfo(path).path());
            QFile f(path);
            CHECK(f.open(QIODevice::WriteOnly) && f.write(QByteArray(kilobytes * 1024, 'x')) > 0);
        };
        put(outside + "/precious.txt", 3000);
        put(h + "/Documents/big.bin", 2048); put(h + "/Documents/small.txt", 4); put(h + "/Music/song.mp3", 5000); put(h + "/loose.bin", 1100);
        put(h + "/.config/hidden.bin", 3000);
        put(h + "/.local/share/elios/apps/org.test.Game/saves/1", 512); put(h + "/.local/share/elios/apps/org.old.App/x", 64);
        put(h + "/.local/share/Trash/files/old.txt", 700); put(h + "/.local/share/Trash/files/folder/inner.txt", 8); put(h + "/.local/share/Trash/info/old.txt.trashinfo", 1);
        const auto link = [](const QString &to, const QString &at) { CHECK(symlink(qPrintable(to), qPrintable(at)) == 0); };
        link(outside, h + "/Pictures"); link(outside, h + "/.local/share/Trash/files/link"); link(outside, h + "/.local/share/elios/apps/org.test.Game/link");
        std::atomic<bool> stop = false;
        const auto s = Storage::measure(h, stop);
        const auto folder = [&](const QString &name) { for (const auto &[n, b] : s.folders) if (n == name) return b / 1024; return qint64(-1); };
        CHECK(s.folders.size() == 5 && folder("Documents") >= 2052 && folder("Documents") < 2100 && folder("Music") >= 5000 && folder("Music") < 5100);
        CHECK(folder("Pictures") < 100); // a link, not what it leads to
        CHECK(folder("") >= 4100 && folder("") < 4200);
        CHECK(s.apps.size() == 2 && s.apps[0].first == "org.test.Game" && s.apps[0].second / 1024 >= 512 && s.apps[0].second / 1024 < 600);
        CHECK(s.trash / 1024 >= 708 && s.trash / 1024 < 800);
        CHECK(s.largest.size() == 3 && s.largest[0].first == h + "/Music/song.mp3" && s.largest[2].first == h + "/loose.bin");
        CHECK(Storage::emptyFolder(h + "/.local/share/Trash/files") && QDir(h + "/.local/share/Trash/files").isEmpty(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot));
        CHECK(!Storage::emptyFolder(h + "/Pictures")); // itself a link
        CHECK(Storage::emptyFolder(h + "/not/there"));
        CHECK(QFileInfo(outside + "/precious.txt").size() == 3000 * 1024 && QFile::exists(h + "/Documents/small.txt"));
    }
    printf("units: %d checks, %d failed\n", checks, failed);
    return failed != 0;
}
