// SPDX-License-Identifier: GPL-2.0-or-later
#include "words.h"
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>
#include <array>
#include <cstring>

constexpr int MOST_OWN = 2000, KNOWN_AFTER = 2;

namespace {
struct Line {
    QByteArrayView key, word;
    int common = 0;
};

// "KEY WORD COMMONNESS" or "WORD COMMONNESS".
Line parse(const char *at, const char *end)
{
    Line line;
    const char *space = static_cast<const char *>(memchr(at, ' ', size_t(end - at)));
    if (!space)
        return line;
    line.key = line.word = QByteArrayView(at, space);
    const char *second = static_cast<const char *>(memchr(space + 1, ' ', size_t(end - space - 1)));
    if (second) {
        line.word = QByteArrayView(space + 1, second);
        space = second;
    }
    for (const char *c = space + 1; c < end && *c >= '0' && *c <= '9'; c++)
        line.common = line.common * 10 + (*c - '0');
    return line;
}

bool inWord(QChar c) { return c.isLetter() || c.isMark() || c == '\'' || c == u'’' || c == '-'; }

// Neighbours on a keyboard, for fingers that are a little beside the key. Looked up a few hundred thousand times a word.
bool near(char a, char b)
{
    static const auto table = [] {
        std::array<std::array<bool, 26>, 26> t{};
        static const char *const rows[] = {"qwertyuiop", "asdfghjkl", "zxcvbnm"};
        double x[26], y[26];
        for (int r = 0; r < 3; r++)
            for (int i = 0; rows[r][i]; i++) {
                x[rows[r][i] - 'a'] = i + r * 0.6;
                y[rows[r][i] - 'a'] = r;
            }
        for (int i = 0; i < 26; i++)
            for (int j = 0; j < 26; j++)
                t[size_t(i)][size_t(j)] = qAbs(x[i] - x[j]) < 1.1 && qAbs(y[i] - y[j]) < 1.1;
        return t;
    }();
    return a >= 'a' && a <= 'z' && b >= 'a' && b <= 'z' && table[size_t(a - 'a')][size_t(b - 'a')];
}
}

QByteArray Words::key(const QString &word)
{
    QString out;
    for (const QChar c : word.toLower().normalized(QString::NormalizationForm_D)) {
        switch (c.unicode()) {
        case u'ß': out += "ss"; break;
        case u'æ': out += "ae"; break;
        case u'œ': out += "oe"; break;
        case u'ø': out += 'o'; break;
        case u'ł': out += 'l'; break;
        case u'đ': case u'ð': out += 'd'; break;
        case u'þ': out += "th"; break;
        case '\'': case u'’': case '-': break;
        default: if (!c.isMark()) out += c;
        }
    }
    return out.toUtf8();
}

Words::Words(QObject *parent) : QObject(parent), m_path(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/elios/words")
{
    m_save.setSingleShot(true);
    m_save.setInterval(20000); // the flash lasts longer with few writes
    connect(&m_save, &QTimer::timeout, this, &Words::saveOwn);
}

Words::~Words()
{
    if (m_save.isActive())
        saveOwn();
}

void Words::setLanguage(const QString &language)
{
    if (language == m_language)
        return;
    if (m_data)
        m_file.unmap(reinterpret_cast<uchar *>(const_cast<char *>(m_data)));
    m_file.close();
    m_data = nullptr;
    m_size = 0;
    m_language = language;
    const QString path = QStandardPaths::locate(QStandardPaths::GenericDataLocation, "elios/words/" + language + ".words");
    if (!language.isEmpty() && !language.contains('/') && !path.isEmpty()) {
        m_file.setFileName(path);
        // Mapped, not read: only the parts that are looked at take memory, and those can go again.
        if (m_file.open(QIODevice::ReadOnly) && (m_data = reinterpret_cast<const char *>(m_file.map(0, m_file.size()))))
            m_size = m_file.size();
    }
    emit changed();
}

QString Words::start(const QString &before)
{
    qsizetype at = before.size();
    while (at > 0 && inWord(before[at - 1]))
        at--;
    const QString word = before.mid(at);
    // Part of an address, a path, a number or a name with signs in it.
    if (word.isEmpty() || word.size() > 24 || !word[0].isLetter() || (at > 0 && (before[at - 1].isDigit() || QStringLiteral("@/\\_#~=&%$").contains(before[at - 1]))) ||
        (at > 1 && QStringLiteral(".:").contains(before[at - 1]) && !before[at - 2].isSpace()))
        return {};
    return word;
}

bool Words::startsSentence(const QString &before)
{
    qsizetype at = before.size();
    bool space = false, line = false;
    while (at > 0 && before[at - 1].isSpace()) {
        line |= before[at - 1] == '\n';
        space = true;
        at--;
    }
    if (at == 0 || line)
        return true;
    while (at > 0 && QStringLiteral("\"'”’»)").contains(before[at - 1]))
        at--;
    return space && at > 0 && QStringLiteral(".!?").contains(before[at - 1]);
}

// How many slips lie between them. A neighbouring key, two letters in the wrong order or a doubled one count less.
double Words::distance(QByteArrayView a, QByteArrayView b, double most)
{
    constexpr int SIZE = 40;
    const int n = int(a.size()), m = int(b.size());
    if (n >= SIZE || m >= SIZE || qAbs(n - m) > most / 0.5)
        return 99;
    double rows[3][SIZE];
    double *before = rows[0], *last = rows[1], *now = rows[2];
    for (int j = 0; j <= m; j++)
        last[j] = j;
    for (int i = 1; i <= n; i++) {
        double least = now[0] = i;
        for (int j = 1; j <= m; j++) {
            const bool twiceA = i > 1 && a[i - 1] == a[i - 2], twiceB = j > 1 && b[j - 1] == b[j - 2];
            double d = last[j - 1] + (a[i - 1] == b[j - 1] ? 0 : near(a[i - 1], b[j - 1]) ? 0.7 : 1.1);
            d = std::min({d, last[j] + (twiceA ? 0.5 : 0.9), now[j - 1] + (twiceB ? 0.5 : 0.9)});
            if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1] && a[i - 1] != a[i - 2])
                d = std::min(d, before[j - 2] + 0.6);
            now[j] = d;
            least = std::min(least, d);
        }
        if (least > most)
            return 99;
        double *old = before;
        before = last;
        last = now;
        now = old;
    }
    return last[m];
}

qsizetype Words::find(const QByteArray &key) const
{
    qsizetype low = 0, high = m_size; // of line starts
    while (low < high) {
        qsizetype middle = low + (high - low) / 2;
        while (middle > low && m_data[middle - 1] != '\n')
            middle--;
        const char *end = static_cast<const char *>(memchr(m_data + middle, '\n', size_t(m_size - middle)));
        const qsizetype next = end ? end + 1 - m_data : m_size;
        if (parse(m_data + middle, m_data + next).key.compare(key) < 0)
            low = next;
        else
            high = middle;
    }
    return low;
}

void Words::add(QList<Found> *found, const QString &word, double score) const
{
    for (Found &f : *found)
        if (f.word == word) {
            f.score = std::max(f.score, score);
            return;
        }
    found->append({word, score});
    std::sort(found->begin(), found->end(), [](const Found &a, const Found &b) { return a.score > b.score; });
    if (found->size() > 8)
        found->removeLast();
}

QStringList Words::suggest(const QString &start)
{
    if (!m_read)
        readOwn();
    const QByteArray typed = key(start);
    if (typed.isEmpty() || m_language.isEmpty())
        return {};
    QList<Found> found;
    bool known = false;
    // Words that begin like this. A short rest is likelier than a long one.
    const auto complete = [&](QByteArrayView key, const QString &word, int common) {
        if (key.size() == typed.size()) {
            known |= common > 60;
            if (word.compare(start, Qt::CaseInsensitive) == 0 && (word == start || word.at(0).isLower() || start.at(0).isUpper()))
                return; // it stands there already
            add(&found, word, common + 45);
        } else {
            add(&found, word, common - 3.0 * double(std::min<qsizetype>(key.size() - typed.size(), 8)));
        }
    };
    for (qsizetype at = m_data ? find(typed) : 0; at < m_size;) {
        const char *end = static_cast<const char *>(memchr(m_data + at, '\n', size_t(m_size - at)));
        const Line line = parse(m_data + at, end ? end : m_data + m_size);
        if (!line.key.startsWith(typed))
            break;
        const double best = found.size() >= 3 ? found[2].score : 0;
        if (line.common + 45 > best || line.key.size() == typed.size())
            complete(line.key, QString::fromUtf8(line.word), line.common);
        at = end ? end + 1 - m_data : m_size;
    }
    for (auto it = m_own.cbegin(); it != m_own.cend(); ++it)
        if (it->used >= KNOWN_AFTER && it.key().startsWith(typed))
            complete(it.key(), it->word, 170 + std::min(it->used, 40));
    // Or was it meant to be another one?
    if (!known && typed.size() >= 3 && (typed.size() > 3 || found.size() < 3)) {
        const double most = typed.size() >= 7 ? 1.9 : 1.2;
        for (qsizetype at = 0; at < m_size;) {
            const char *end = static_cast<const char *>(memchr(m_data + at, '\n', size_t(m_size - at)));
            const Line line = parse(m_data + at, end ? end : m_data + m_size);
            at = end ? end + 1 - m_data : m_size;
            const char first = line.key.isEmpty() ? 0 : line.key[0];
            if (line.common < 80 || qAbs(line.key.size() - typed.size()) > 2 || !(first == typed[0] || first == typed[1] || near(first, typed[0])))
                continue;
            const double d = distance(typed, line.key, most);
            if (d <= most)
                add(&found, QString::fromUtf8(line.word), line.common + 40 - 65 * d - (first == typed[0] ? 0 : 25));
        }
    }
    // Written as the user began it.
    const bool capital = start[0].isUpper(), all = capital && start.size() > 1 && start == start.toUpper();
    QStringList out;
    for (const Found &f : std::as_const(found)) {
        QString word = all ? f.word.toUpper() : f.word;
        if (capital && !all)
            word[0] = word[0].toUpper();
        if (start.contains(u'’'))
            word.replace('\'', u'’');
        if (word != start && !out.contains(word))
            out << word;
        if (out.size() == 3)
            break;
    }
    return out;
}

// Is it in the list? "Garden" is, though only "garden" stands there; "paris" isn't, but for any case.
bool Words::listed(const QString &word, bool anyCase) const
{
    const QByteArray k = key(word);
    for (qsizetype at = m_data && !k.isEmpty() ? find(k) : m_size; at < m_size;) {
        const char *end = static_cast<const char *>(memchr(m_data + at, '\n', size_t(m_size - at)));
        const Line line = parse(m_data + at, end ? end : m_data + m_size);
        if (line.key.compare(k) != 0)
            break;
        const QString there = QString::fromUtf8(line.word);
        if (there == word || (there.compare(word, Qt::CaseInsensitive) == 0 && (anyCase || (word[0].isUpper() && there.sliced(1) == word.sliced(1)))))
            return true;
        at = end ? end + 1 - m_data : m_size;
    }
    return false;
}

void Words::left()
{
    m_before.clear();
    if (!m_read || QFileInfo(m_path).lastModified() != m_ownTime)
        readOwn(); // Settings has emptied it
}

void Words::typed(const QString &before)
{
    if (!m_read)
        readOwn();
    const QString last = std::exchange(m_before, before);
    if (!m_learns || m_language.isEmpty() || before.size() != last.size() + 1 || !before.startsWith(last) || inWord(before.back()) || before.back().isDigit())
        return;
    if (QStringLiteral("@/\\_#~=&%$:").contains(before.back()))
        return;
    QString word = start(last);
    while (word.endsWith('\'') || word.endsWith('-') || word.endsWith(u'’'))
        word.chop(1);
    const QByteArray k = key(word);
    if (k.size() < 3)
        return;
    if (listed(word, true)) // known already
        return;
    if (m_own.size() >= MOST_OWN && !m_own.contains(k)) // the ones used only once make room
        m_own.removeIf([](const auto &own) { return own->used < KNOWN_AFTER; });
    if (m_own.size() >= MOST_OWN && !m_own.contains(k))
        return;
    Own &own = m_own[k];
    // A capital may only be the sentence's.
    if (own.word.isEmpty() || (own.word[0].isUpper() && word[0].isLower()))
        own.word = word;
    own.used++;
    m_save.start();
    if (own.used == KNOWN_AFTER)
        emit changed();
}

int Words::learned()
{
    if (!m_read)
        readOwn();
    return int(std::count_if(m_own.cbegin(), m_own.cend(), [](const Own &own) { return own.used >= KNOWN_AFTER; }));
}

void Words::readOwn()
{
    m_own.clear();
    const bool again = std::exchange(m_read, true);
    m_save.stop();
    QFile f(m_path);
    m_ownTime = QFileInfo(m_path).lastModified();
    if (f.open(QIODevice::ReadOnly))
        while (!f.atEnd() && m_own.size() < MOST_OWN) {
            const QList<QByteArray> line = f.readLine(200).trimmed().split(' ');
            const QString word = QString::fromUtf8(line[0]);
            if (line.size() == 2 && !word.isEmpty())
                m_own.insert(key(word), {word, line[1].toInt()});
        }
    if (again)
        emit changed();
}

void Words::saveOwn()
{
    m_save.stop();
    if (QFileInfo(m_path).lastModified() != m_ownTime) {
        readOwn(); // emptied meanwhile; what came since is lost with it, as the user wanted
        return;
    }
    QDir().mkpath(QFileInfo(m_path).path());
    QSaveFile f(m_path);
    if (!f.open(QIODevice::WriteOnly))
        return;
    f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    // Only those that were used twice reach the flash.
    for (const Own &own : std::as_const(m_own))
        if (own.used >= KNOWN_AFTER)
            f.write(own.word.toUtf8() + ' ' + QByteArray::number(own.used) + '\n');
    f.commit();
    m_ownTime = QFileInfo(m_path).lastModified();
}

void Words::forget()
{
    m_own.clear();
    m_save.stop();
    QFile::remove(m_path);
    m_ownTime = {};
    emit changed();
}
