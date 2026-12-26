// SPDX-License-Identifier: GPL-2.0-or-later
#include "spelling.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

Spelling::Spelling(QObject *parent) : QObject(parent), m_path(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/elios/spelling")
{
    m_words.setLanguage("en");
    m_words.setProperty("learns", false);
    QFile f(m_path);
    if (f.open(QIODevice::ReadOnly))
        while (!f.atEnd() && m_allowed.size() < 5000)
            if (const QString word = QString::fromUtf8(f.readLine(200)).trimmed(); !word.isEmpty())
                m_allowed.insert(word);
}

Spelling *Spelling::shared()
{
    static auto *s = new Spelling(qApp);
    return s;
}

bool Spelling::known(const QString &word)
{
    if (m_words.listed(word) || m_meanings.has(word))
        return true;
    // Forms of rare words: "catabolized". The common ones are all in the list, so "childs" is wrong.
    for (const auto &[end, back] : {std::pair{"ies", "y"}, {"ied", "y"}, {"es", ""}, {"s", ""}, {"ed", "e"}, {"ed", ""}, {"ing", "e"}, {"ing", ""}, {"ly", ""}})
        if (word.endsWith(QLatin1StringView(end), Qt::CaseInsensitive) && word.size() > qsizetype(strlen(end)) + 3) {
            const QString base = word.chopped(qsizetype(strlen(end))) + QLatin1StringView(back);
            if (!m_words.listed(base) && m_meanings.has(base))
                return true;
        }
    return false;
}

bool Spelling::wrong(const QString &asked)
{
    QString word = asked;
    word.replace(u'’', '\'');
    word.remove(QChar::SoftHyphen);
    while (word.startsWith('\'')) word.remove(0, 1);
    while (word.endsWith('\'')) word.chop(1);
    if (word.endsWith("'s", Qt::CaseInsensitive))
        word.chop(2);
    // Letters alone are no words, and neither are "DNA" and "iPad".
    if (word.size() < 2 || word.size() > 40 || word.sliced(1).toLower() != word.sliced(1))
        return false;
    if (const auto it = m_seen.constFind(word); it != m_seen.cend())
        return *it;
    if (m_seen.size() > 20000)
        m_seen.clear();
    return m_seen[word] = !m_allowed.contains(word) && !m_allowed.contains(word.toLower()) && !known(word);
}

QList<std::pair<int, int>> Spelling::check(const QString &line)
{
    QList<std::pair<int, int>> out;
    int words = 0;
    const auto in = [&](qsizetype i) { return i < line.size() && (line[i].isLetter() || line[i].isMark() || line[i] == QChar::SoftHyphen); };
    for (qsizetype i = 0; i < line.size();) {
        if (!in(i)) {
            i++;
            continue;
        }
        const qsizetype from = i;
        while (in(i) || ((line[i] == '\'' || line[i] == u'’') && in(i + 1)))
            if (++i >= line.size())
                break;
        // Not in addresses, file names, x2 and #tags.
        qsizetype a = from, z = i;
        while (a > 0 && !line[a - 1].isSpace()) a--;
        while (z < line.size() && !line[z].isSpace()) z++;
        const QStringView whole = QStringView(line).sliced(a, z - a);
        bool sign = false;
        for (qsizetype k = 0; k < whole.size() && !sign; k++)
            sign = whole[k].isDigit() || u"@_\\=<>{}#~$%"_s.contains(whole[k]) || (whole[k] == '.' && k + 1 < whole.size() && whole[k + 1].isLetter()) || whole.sliced(k).startsWith(u"://"_s);
        if (sign)
            continue;
        words++;
        const QString word = line.sliced(from, i - from);
        // A name in the middle of a sentence.
        qsizetype before = from;
        while (before > 0 && !line[before - 1].isLetterOrNumber() && !u".!?:\n"_s.contains(line[before - 1])) before--;
        bool begins = before == 0 || !line[before - 1].isLetterOrNumber();
        if (begins && before > 1 && line[before - 1] == '.') { // "Mr. Bean"
            qsizetype k = before - 1;
            while (k > 0 && line[k - 1].isLetter()) k--;
            static const QStringList titles{"mr", "mrs", "ms", "dr", "st", "prof"};
            begins = before - 1 - k != 1 && !titles.contains(line.sliced(k, before - 1 - k).toLower());
        }
        if (wrong(word) && (begins || !word[0].isUpper()))
            out << std::pair{int(from), int(i - from)};
    }
    if (words >= 4 && out.size() * 2 > words)
        out.clear();
    return out;
}

QStringList Spelling::instead(const QString &word)
{
    static const QHash<QString, QString> two{{"alot", "a lot"}, {"infact", "in fact"}, {"aswell", "as well"}, {"eachother", "each other"}, {"incase", "in case"}, {"atleast", "at least"}, {"everytime", "every time"}, {"alright", "all right"}};
    if (const QString t = two.value(word.toLower()); !t.isEmpty())
        return {word[0].isUpper() ? t[0].toUpper() + t.sliced(1) : t};
    QStringList out = m_words.suggest(word);
    out.removeIf([this](const QString &w) { return wrong(w); });
    return out;
}

void Spelling::allow(const QString &word)
{
    if (word.simplified().isEmpty() || word.size() > 60)
        return;
    m_allowed.insert(word);
    m_seen.clear();
    QDir().mkpath(QFileInfo(m_path).path());
    QSaveFile f(m_path);
    if (f.open(QIODevice::WriteOnly)) {
        f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
        QStringList all(m_allowed.cbegin(), m_allowed.cend());
        all.sort();
        f.write((all.join('\n') + '\n').toUtf8());
        f.commit();
    }
    emit changed();
}
