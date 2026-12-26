// SPDX-License-Identifier: GPL-2.0-or-later
#include "meanings.h"
#include "notes.h"
#include <QDir>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

Meanings::Meanings(QObject *parent, bool notes) : QObject(parent), m_notes(notes), m_file(QStandardPaths::locate(QStandardPaths::GenericDataLocation, "elios/words/en.meanings"))
{
    if (m_file.open(QIODevice::ReadOnly))
        if (const uchar *p = m_file.map(0, m_file.size()))
            m_text = QByteArrayView(p, m_file.size());
}

// As tools/meanings makes it: small letters without accents.
QByteArray Meanings::key(const QString &word)
{
    QString plain;
    for (const QChar c : word.simplified().toLower().normalized(QString::NormalizationForm_D))
        if (c.category() != QChar::Mark_NonSpacing)
            plain += c == u'’' ? u'\'' : c;
    return plain.toUtf8();
}

QByteArrayView Meanings::line(qsizetype at) const
{
    const qsizetype from = at > 0 ? m_text.first(at).lastIndexOf('\n') + 1 : 0, to = m_text.indexOf('\n', at);
    return m_text.sliced(from, (to < 0 ? m_text.size() : to) - from);
}

qsizetype Meanings::first(const QByteArray &key) const
{
    qsizetype low = 0, high = m_text.size(); // both where a line begins
    while (low < high) {
        const QByteArrayView l = line(low + (high - low) / 2);
        const qsizetype from = l.data() - m_text.data();
        if (l.first(std::max<qsizetype>(0, l.indexOf('\t'))).compare(key) < 0)
            low = std::min(m_text.size(), from + l.size() + 1);
        else
            high = from;
    }
    return low;
}

QByteArrayView Meanings::exact(const QByteArray &key) const
{
    const qsizetype at = first(key);
    const QByteArrayView l = at < m_text.size() ? line(at) : QByteArrayView();
    return l.size() > key.size() && l.startsWith(key) && l[key.size()] == '\t' ? l : QByteArrayView();
}

QVariantMap Meanings::look(const QString &word) const
{
    const QByteArray k = key(word);
    if (k.isEmpty() || k.size() > 100 || m_text.isEmpty())
        return {};
    QByteArrayView l = exact(k);
    if (l.isEmpty()) // the rules of WordNet; what follows none is in the file
        for (const auto &[end, back] : {std::pair{"ies", "y"}, {"ied", "y"}, {"ses", "s"}, {"xes", "x"}, {"zes", "z"}, {"ches", "ch"}, {"shes", "sh"}, {"men", "man"},
                                        {"s", ""}, {"ed", "e"}, {"ed", ""}, {"ing", "e"}, {"ing", ""}, {"er", "e"}, {"er", ""}, {"est", "e"}, {"est", ""}, {"'s", ""}})
            if (k.endsWith(end) && k.size() > qsizetype(strlen(end)) + 1)
                if (l = exact(k.chopped(qsizetype(strlen(end))) + back); !l.isEmpty())
                    break;
    QList<QByteArray> parts = l.toByteArray().split('\t');
    if (parts.value(1) == ">")
        parts = exact(key(QString::fromUtf8(parts.value(2)))).toByteArray().split('\t');
    if (parts.size() < 3)
        return {};
    static const QHash<char, QString> kinds{{'n', tr("noun")}, {'v', tr("verb")}, {'a', tr("adjective")}, {'r', tr("adverb")}};
    QVariantList meanings;
    for (const QByteArray &m : std::as_const(parts).sliced(2)) {
        const QStringList f = QString::fromUtf8(m.sliced(std::min<qsizetype>(1, m.size()))).split('|');
        meanings << QVariantMap{{"kind", kinds.value(m.isEmpty() ? '?' : m[0])}, {"text", f[0]}, {"same", f.value(1).split(", ", Qt::SkipEmptyParts)}, {"example", f.value(2)}};
    }
    return {{"word", QString::fromUtf8(parts[1])}, {"asked", word.simplified()}, {"meanings", meanings}};
}

bool Meanings::has(const QString &word) const
{
    const QByteArray k = key(word);
    const QByteArrayView l = k.isEmpty() || m_text.isEmpty() ? QByteArrayView() : exact(k);
    if (l.isEmpty())
        return false;
    const qsizetype end = l.indexOf('\t', k.size() + 1);
    const QString there = QString::fromUtf8(l.sliced(k.size() + 1, (end < 0 ? l.size() : end) - k.size() - 1));
    return there == ">" || there == word || (word[0].isUpper() && there.sliced(1) == word.sliced(1) && there[0] == word[0].toLower());
}

QStringList Meanings::begin(const QString &letters, int most) const
{
    QStringList out;
    const QByteArray k = key(letters);
    if (k.isEmpty())
        return out;
    for (qsizetype at = first(k); at < m_text.size() && out.size() < most;) {
        const QByteArrayView l = line(at);
        if (!l.startsWith(k))
            break;
        const qsizetype a = l.indexOf('\t'), b = l.indexOf('\t', a + 1);
        if (a > 0 && b > a && l.sliced(a + 1, b - a - 1) != ">")
            out << QString::fromUtf8(l.sliced(a + 1, b - a - 1));
        at += l.size() + 1;
    }
    return out;
}

QString Meanings::asked(const QString &text)
{
    static const QRegularExpression ask(R"(^(?:define|definition of|meaning of|what does)\s+(.+?)(?:\s+mean)?\s*\??$)", QRegularExpression::CaseInsensitiveOption);
    return ask.match(text.simplified()).captured(1);
}

QString Meanings::keep(const QString &word, const QString &meaning) const
{
    const QString path = Notes::folder() + "/Words.txt", card = word.simplified() + u" – " + meaning.simplified();
    QDir().mkpath(Notes::folder());
    QFile f(path);
    if (f.size() > 1024 * 1024)
        return tr("The note Words is too long.");
    QString text = f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
    if (f.exists() && !f.isOpen())
        return tr("The note Words can't be read.");
    if (text.trimmed().isEmpty())
        text = tr("Words") + '\n';
    if (text.split('\n').contains(card))
        return {};
    if (!text.endsWith('\n'))
        text += '\n';
    QSaveFile out(path);
    const QByteArray data = (text + card + '\n').toUtf8();
    return out.open(QIODevice::WriteOnly) && out.write(data) == data.size() && out.commit() ? QString() : tr("It could not be written. Is there room left?");
}
