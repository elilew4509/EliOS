// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QDir>
#include <QObject>
#include <QQuickTextDocument>
#include <QSyntaxHighlighter>
#include <QVariantList>

// Notes are plain text files in ~/Documents/Notes, one each; the first line is the title.
class Notes : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    Q_INVOKABLE QVariantList list(const QString &search = {}) const; // latest first: path, title, preview, modified
    Q_INVOKABLE QString create() const; // a free name; the file comes with the first text
    static QString folder() { return QDir::homePath() + "/Documents/Notes"; }
};

// How a note looks while it is edited: a large first line, and ticked lines of a list in grey.
class NoteStyle : public QSyntaxHighlighter {
    Q_OBJECT
    Q_PROPERTY(QQuickTextDocument *document READ target WRITE setTarget NOTIFY changed)
    Q_PROPERTY(QColor muted MEMBER m_muted NOTIFY changed)
    Q_PROPERTY(QColor accent MEMBER m_accent NOTIFY changed)
    Q_PROPERTY(bool spelling MEMBER m_spelling NOTIFY changed) // a line under misspelled English words
    Q_PROPERTY(int cursor READ cursor WRITE setCursor NOTIFY moved) // the word that is being written isn't wrong yet; -1 for none
public:
    explicit NoteStyle(QObject *parent = nullptr);
    QQuickTextDocument *target() const { return m_target; }
    void setTarget(QQuickTextDocument *document);
    int cursor() const { return m_cursor; }
    void setCursor(int position);

signals:
    void changed();
    void moved();

protected:
    void highlightBlock(const QString &text) override;

private:
    QQuickTextDocument *m_target = nullptr;
    QColor m_muted, m_accent;
    bool m_spelling = false;
    int m_cursor = -1, m_waits = -1; // m_waits: a place in a word that was left out because of the cursor
};
