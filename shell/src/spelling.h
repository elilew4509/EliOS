// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "meanings.h"
#include "words.h"
#include <QSet>

// Is an English word written correctly? The keyboard's list has the common words in all their forms, the dictionary the rare ones.
// What the user has called right is kept in ~/.local/share/elios/spelling. The words the keyboard learned don't count: a mistake made twice is learned, too.
class Spelling : public QObject {
    Q_OBJECT
public:
    explicit Spelling(QObject *parent = nullptr);
    static Spelling *shared();
    Q_INVOKABLE bool wrong(const QString &word);
    Q_INVOKABLE QStringList instead(const QString &word); // up to three
    Q_INVOKABLE void allow(const QString &word);
    // Where the wrong words of a line stand: from, length. None in a line that seems to be in another language.
    QList<std::pair<int, int>> check(const QString &line);

signals:
    void changed();

private:
    bool known(const QString &word);
    void read();
    Words m_words;
    Meanings m_meanings;
    QHash<QString, bool> m_seen;
    QSet<QString> m_allowed;
    QString m_path;
};
