// SPDX-License-Identifier: GPL-2.0-or-later
#include "notes.h"
#include "paper.h"
#include "spelling.h"
#include <QDateTime>
#include <QDir>
#include <QTextDocument>

QVariantList Notes::list(const QString &search) const
{
    QVariantList out;
    for (const QFileInfo &i : QDir(folder()).entryInfoList({"*.txt", "*.md"}, QDir::Files | QDir::Readable, QDir::Time)) {
        QFile f(i.filePath());
        if (i.size() > 2 * 1024 * 1024 || !f.open(QIODevice::ReadOnly))
            continue;
        const QString text = QString::fromUtf8(search.isEmpty() ? f.read(600) : f.readAll());
        if (!search.isEmpty() && !text.contains(search, Qt::CaseInsensitive))
            continue;
        QString plain = text; // the list shows the words, not the boxes
        plain.remove(u'☐').remove(u'☑');
        const QStringList lines = plain.trimmed().split('\n', Qt::SkipEmptyParts);
        out << QVariantMap{{"path", i.filePath()}, {"title", lines.value(0).trimmed().left(120)},
            {"preview", lines.mid(1, 3).join("  ").simplified().left(160)}, {"modified", i.lastModified()}};
    }
    return out;
}

QString Notes::create() const
{
    QDir().mkpath(folder());
    const QString base = folder() + "/Note " + QDateTime::currentDateTime().toString("yyyy-MM-dd HH.mm");
    QString path = base + ".txt";
    for (int i = 2; QFileInfo::exists(path); i++)
        path = base + QString(" (%1).txt").arg(i);
    return path;
}

NoteStyle::NoteStyle(QObject *parent) : QSyntaxHighlighter(parent)
{
    connect(this, &NoteStyle::changed, this, &QSyntaxHighlighter::rehighlight);
    connect(Spelling::shared(), &Spelling::changed, this, &QSyntaxHighlighter::rehighlight);
}

void NoteStyle::setTarget(QQuickTextDocument *document)
{
    m_target = document;
    setDocument(document ? document->textDocument() : nullptr);
    emit changed();
}

void NoteStyle::setCursor(int position)
{
    if (position == m_cursor)
        return;
    m_cursor = position;
    emit moved();
    if (m_waits < 0 || !document())
        return;
    const QTextBlock b = document()->findBlock(m_waits); // the cursor may have left the word
    m_waits = -1;
    if (b.isValid())
        rehighlightBlock(b);
}

void NoteStyle::highlightBlock(const QString &text)
{
    QTextCharFormat f;
    if (currentBlock().blockNumber() == 0) {
        f.setProperty(QTextFormat::FontPixelSize, 28);
        f.setFontFamilies({"EliOS Phosphor 28"});
        f.setFontWeight(QFont::Bold);
        setFormat(0, int(text.size()), f);
    } else if (text.startsWith("# ") || text.startsWith("## ") || text.startsWith("### ")) {
        f.setFontWeight(QFont::Bold);
        f.setForeground(m_accent);
        setFormat(0, int(text.size()), f);
    } else if (text.startsWith(u'☑')) {
        f.setForeground(m_muted);
        f.setFontStrikeOut(true);
        setFormat(2, int(text.size()) - 2, f);
    }
    if (currentBlock().blockNumber() > 0 && text.contains('*')) { // **bold** and *italic*, as Paper reads them; the signs stay, but quietly
        QList<int> signs;
        for (const Paper::Run &r : Paper::runs(text, &signs)) {
            for (int i = r.from; (r.bold || r.italic) && i < r.to; i++) {
                f = format(i);
                f.setFontWeight(r.bold ? QFont::Bold : QFont::Normal);
                f.setFontItalic(r.italic);
                setFormat(i, 1, f);
            }
        }
        for (const int i : signs) {
            f = format(i);
            f.setForeground(m_muted);
            setFormat(i, 1, f);
        }
    }
    if (text.startsWith(u'☐') || text.startsWith(u'☑')) {
        QTextCharFormat box;
        box.setForeground(m_accent);
        box.setFontFamilies({"EliOS Phosphor 24"});
        box.setProperty(QTextFormat::FontPixelSize, 24);
        setFormat(0, 1, box);
    }
    if (m_spelling && document()->characterCount() < 300000)
        for (const auto &[from, length] : Spelling::shared()->check(text)) {
            const int cursor = m_cursor - currentBlock().position();
            if (m_cursor >= 0 && cursor >= from && cursor <= from + length) {
                m_waits = currentBlock().position() + from;
                continue;
            }
            for (int i = from; i < from + length; i++) {
                QTextCharFormat f = format(i);
                f.setFontUnderline(true);
                setFormat(i, 1, f);
            }
        }
}
