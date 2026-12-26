// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QFile>
#include <QObject>
#include <QVariantMap>

// What English words mean, from WordNet, without a network (shell/words/en.meanings, made by tools/meanings).
// The file is mapped, not read: a look takes a few pages of it.
class Meanings : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool notes READ notes CONSTANT) // can cards be kept? Not in a sandbox: it has a home of its own.
public:
    explicit Meanings(QObject *parent = nullptr, bool notes = true);
    bool notes() const { return m_notes; }
    // {word, asked, meanings: [{kind: "noun", text, same: [words], example}]}; empty if it isn't known. Finds "mice" and "studied", too.
    Q_INVOKABLE QVariantMap look(const QString &word) const;
    Q_INVOKABLE QStringList begin(const QString &letters, int most = 30) const; // words that begin so
    // "define osmosis", "meaning of osmosis": the word; "" if nobody asks for one
    Q_INVOKABLE static QString asked(const QString &text);
    // Puts "word – meaning" into the note "Words", where it is a study card. An error, or "".
    Q_INVOKABLE QString keep(const QString &word, const QString &meaning) const;
    bool has(const QString &word) const; // written like this, or with a capital at the start of a sentence
    static QByteArray key(const QString &word);

private:
    QByteArrayView line(qsizetype at) const; // the one in which this place lies
    qsizetype first(const QByteArray &key) const; // where the first line begins that isn't before this key
    QByteArrayView exact(const QByteArray &key) const;
    const bool m_notes;
    QFile m_file;
    QByteArrayView m_text;
};
