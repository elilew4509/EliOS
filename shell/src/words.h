// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QDateTime>
#include <QFile>
#include <QHash>
#include <QObject>
#include <QStringList>
#include <QTimer>

// Suggestions for the on-screen keyboard, from a word list on the iPad (tools/words) and the user's own words.
// Nothing leaves the iPad, and nothing typed is kept but words of the user's own, each once it has been used twice.
class Words : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY changed) // "en", ...; "" for none
    Q_PROPERTY(bool learns MEMBER m_learns NOTIFY changed)
    Q_PROPERTY(int learned READ learned NOTIFY changed)
public:
    explicit Words(QObject *parent = nullptr);
    ~Words() override;
    QString language() const { return m_language; }
    void setLanguage(const QString &language);
    int learned(); // how many of the user's own words are suggested

    // The beginning of the word that ends the text: "" if there is none that could be completed.
    Q_INVOKABLE static QString start(const QString &before);
    // Up to three words for it, the best one first.
    Q_INVOKABLE QStringList suggest(const QString &start);
    // The text before the cursor, after each key. Notices the words that were finished.
    Q_INVOKABLE void typed(const QString &before);
    Q_INVOKABLE void left(); // that field: what comes next is another text
    Q_INVOKABLE void forget();
    bool listed(const QString &word, bool anyCase = false) const;
    // Should the next letter be a capital?
    Q_INVOKABLE static bool startsSentence(const QString &before);

    static QByteArray key(const QString &word); // as in tools/words
    static double distance(QByteArrayView typed, QByteArrayView word, double most);

signals:
    void changed();

private:
    struct Own {
        QString word;
        int used = 0;
    };
    struct Found {
        QString word;
        double score;
    };
    qsizetype find(const QByteArray &key) const; // the first line that isn't before it
    void add(QList<Found> *found, const QString &word, double score) const;
    void readOwn();
    void saveOwn();
    QFile m_file;
    const char *m_data = nullptr;
    qsizetype m_size = 0;
    QString m_language, m_before, m_path;
    QHash<QByteArray, Own> m_own;
    QDateTime m_ownTime;
    bool m_learns = true, m_read = false;
    QTimer m_save;
};
