// SPDX-License-Identifier: GPL-2.0-or-later
#include "office.h"
#include <QDate>
#include <QHash>
#include <QLocale>
#include <QRegularExpression>
#include <QXmlStreamReader>
#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

using Qt::StringLiterals::operator""_L1;
using Qt::StringLiterals::operator""_s;
constexpr int DEEPEST = 200, MOST_NODES = 3'000'000;
constexpr qsizetype MOST_HTML = 24 << 20;

namespace {

struct Node {
    QString name, text;
    QList<std::pair<QString, QString>> attributes;
    std::vector<std::unique_ptr<Node>> children;

    const Node *child(QLatin1StringView n) const
    {
        for (const auto &c : children)
            if (c->name == n)
                return c.get();
        return nullptr;
    }
    // Along a path of names, or nullptr.
    const Node *at(std::initializer_list<QLatin1StringView> path) const
    {
        const Node *n = this;
        for (const auto &p : path)
            if (!(n = n->child(p)))
                return nullptr;
        return n;
    }
    QString get(QLatin1StringView n) const
    {
        for (const auto &[key, value] : attributes)
            if (key == n)
                return value;
        return {};
    }
    QString valueOf(QLatin1StringView n) const { const Node *c = child(n); return c ? c->get("val"_L1) : QString(); }
    // <w:b/> is on, <w:b w:val="0"/> is off; -1: it says nothing.
    int flag(QLatin1StringView n) const
    {
        const Node *c = child(n);
        if (!c)
            return -1;
        const QString v = c->get("val"_L1);
        return v != "0"_L1 && v != "false"_L1 && v != "none"_L1 && v != "off"_L1;
    }
    const Node *find(QLatin1StringView n) const // anywhere below
    {
        for (const auto &c : children) {
            if (c->name == n)
                return c.get();
            if (const Node *f = c->find(n))
                return f;
        }
        return nullptr;
    }
};

std::unique_ptr<Node> parse(const QByteArray &data)
{
    auto root = std::make_unique<Node>();
    std::vector<Node *> open{root.get()};
    int nodes = 0;
    for (QXmlStreamReader x(data); !x.atEnd();) {
        switch (x.readNext()) {
        case QXmlStreamReader::StartElement: {
            if (int(open.size()) > DEEPEST || ++nodes > MOST_NODES) {
                x.skipCurrentElement();
                break;
            }
            auto n = std::make_unique<Node>();
            n->name = x.name().toString();
            for (const auto &a : x.attributes()) // "id" and "r:id" are two things
                n->attributes.append({a.namespaceUri().endsWith("/relationships"_L1) ? "r:"_L1 + a.name() : a.name().toString(), a.value().toString()});
            open.back()->children.push_back(std::move(n));
            open.push_back(open.back()->children.back().get());
            break;
        }
        case QXmlStreamReader::EndElement:
            if (open.size() > 1)
                open.pop_back();
            break;
        case QXmlStreamReader::Characters:
            if (open.back()->name == "t"_L1)
                open.back()->text += x.text();
            break;
        default:
            break;
        }
    }
    return root;
}

QString safe(const QString &text)
{
    QString out;
    for (qsizetype i = 0; i < text.size(); i++) { // HTML would make one space of many
        const QChar c = text[i];
        if (c == ' ' && (i == 0 || text[i - 1] == ' '))
            out += i == 0 ? " "_L1 : "&nbsp;"_L1;
        else
            out += c == '<' ? u"&lt;"_s : c == '>' ? u"&gt;"_s : c == '&' ? u"&amp;"_s : c == '"' ? u"&quot;"_s : QString(c);
    }
    return out;
}

struct Relations {
    QHash<QString, QString> targets; // id: path in the file, or "" for one outside
    QString first(QLatin1StringView kind) const { return kinds.value(kind); }
    QHash<QString, QString> kinds;
};

Relations relations(const Office::Read &read, const QString &path)
{
    Relations r;
    const qsizetype slash = path.lastIndexOf('/');
    const QString folder = path.left(slash + 1);
    const auto root = parse(read(folder + "_rels/"_L1 + path.mid(slash + 1) + ".rels"_L1));
    const Node *list = root->child("Relationships"_L1);
    for (const auto &c : list ? list->children : root->children) {
        if (c->get("TargetMode"_L1) == "External"_L1)
            continue;
        const QString to = c->get("Target"_L1);
        QStringList parts = to.startsWith('/') ? QStringList() : folder.split('/', Qt::SkipEmptyParts);
        for (const QString &p : to.split('/', Qt::SkipEmptyParts)) {
            if (p == ".."_L1 && !parts.isEmpty())
                parts.removeLast();
            else if (p != "."_L1 && p != ".."_L1)
                parts << p;
        }
        r.targets.insert(c->get("Id"_L1), parts.join('/'));
        r.kinds.insert(c->get("Type"_L1).section('/', -1), parts.join('/'));
    }
    return r;
}

QString picture(const Relations &r, const QString &id, double width)
{
    const QString path = r.targets.value(id);
    if (path.isEmpty())
        return {};
    static const QStringList known{u"png"_s, u"jpg"_s, u"jpeg"_s, u"gif"_s, u"bmp"_s, u"svg"_s, u"webp"_s};
    if (!known.contains(path.section('.', -1).toLower()))
        return u"<i>[a picture that EliOS can't show]</i>"_s; // Windows metafiles, mostly
    return u"<img src=\"/%1\"%2>"_s.arg(QString::fromUtf8(path.toUtf8().toPercentEncoding("/")), width >= 1 ? u" width=\"%1\""_s.arg(int(width)) : QString());
}

// Equations on one line: a fraction with a stroke, roots with their sign, what is up and down stays so.
QString equation(const Node &n)
{
    const auto part = [&](QLatin1StringView name) { const Node *c = n.child(name); return c ? equation(*c) : QString(); };
    const auto all = [&] { QString out; for (const auto &c : n.children) out += equation(*c); return out; };
    const auto grouped = [](const QString &s) { return s.size() > 1 && s.contains(' ') + s.contains('+') + s.contains('-') + s.contains(QChar(0x2212)) + s.contains('=') + s.contains('/') > 0 ? '(' + s + ')' : s; };
    const auto sign = [&](QLatin1StringView properties, QLatin1StringView key, const QString &usual) {
        const Node *c = n.at({properties, key});
        return c ? safe(c->get("val"_L1)) : usual;
    };
    if (n.name == "t"_L1)
        return safe(n.text);
    if (n.name.endsWith("Pr"_L1))
        return {};
    if (n.name == "f"_L1)
        return grouped(part("num"_L1)) + '/' + grouped(part("den"_L1));
    if (n.name == "sSup"_L1)
        return part("e"_L1) + "<sup>"_L1 + part("sup"_L1) + "</sup>"_L1;
    if (n.name == "sSub"_L1)
        return part("e"_L1) + "<sub>"_L1 + part("sub"_L1) + "</sub>"_L1;
    if (n.name == "sSubSup"_L1)
        return part("e"_L1) + "<sub>"_L1 + part("sub"_L1) + "</sub><sup>"_L1 + part("sup"_L1) + "</sup>"_L1;
    if (n.name == "rad"_L1) {
        const QString degree = part("deg"_L1);
        return (degree.isEmpty() ? QString() : "<sup>"_L1 + degree + "</sup>"_L1) + QChar(0x221a) + '(' + part("e"_L1) + ')';
    }
    if (n.name == "nary"_L1)
        return sign("naryPr"_L1, "chr"_L1, QString(QChar(0x222b))) + "<sub>"_L1 + part("sub"_L1) + "</sub><sup>"_L1 + part("sup"_L1) + "</sup> "_L1 + part("e"_L1);
    if (n.name == "d"_L1) {
        QStringList inside;
        for (const auto &c : n.children)
            if (c->name == "e"_L1)
                inside << equation(*c);
        return sign("dPr"_L1, "begChr"_L1, u"("_s) + inside.join(sign("dPr"_L1, "sepChr"_L1, u"|"_s)) + sign("dPr"_L1, "endChr"_L1, u")"_s);
    }
    if (n.name == "func"_L1)
        return part("fName"_L1) + ' ' + part("e"_L1);
    if (n.name == "limLow"_L1)
        return part("e"_L1) + "<sub>"_L1 + part("lim"_L1) + "</sub>"_L1;
    if (n.name == "acc"_L1)
        return part("e"_L1) + sign("accPr"_L1, "chr"_L1, QString(QChar(0x302)));
    if (n.name == "m"_L1) { // a matrix
        QStringList rows;
        for (const auto &r : n.children)
            if (r->name == "mr"_L1) {
                QStringList cells;
                for (const auto &c : r->children)
                    cells << equation(*c);
                rows << cells.join(", "_L1);
            }
        return '[' + rows.join("; "_L1) + ']';
    }
    return all();
}

QString numeral(int n, const QString &format)
{
    if (format == "lowerLetter"_L1 || format == "upperLetter"_L1) {
        const QChar c = QChar(ushort((format == "lowerLetter"_L1 ? 'a' : 'A') + (std::max(1, n) - 1) % 26));
        return QString(std::clamp((n - 1) / 26 + 1, 1, 5), c);
    }
    if (format == "lowerRoman"_L1 || format == "upperRoman"_L1) {
        static constexpr std::pair<int, const char *> signs[]{{1000, "m"}, {900, "cm"}, {500, "d"}, {400, "cd"}, {100, "c"}, {90, "xc"}, {50, "l"}, {40, "xl"}, {10, "x"}, {9, "ix"}, {5, "v"}, {4, "iv"}, {1, "i"}};
        QString out;
        n = std::clamp(n, 0, 4000);
        for (const auto &[value, sign] : signs)
            for (; n >= value; n -= value)
                out += QLatin1StringView(sign);
        return format == "upperRoman"_L1 ? out.toUpper() : out;
    }
    return format == "none"_L1 ? QString() : QString::number(n);
}

class Word {
public:
    Word(const Office::Read &read, const QString &path, Office *out) : m_out(out), m_relations(relations(read, path))
    {
        styles(*parse(read(m_relations.first("styles"_L1))));
        numbering(*parse(read(m_relations.first("numbering"_L1))));
        m_notes[0] = parse(read(m_relations.first("footnotes"_L1)));
        m_notes[1] = parse(read(m_relations.first("endnotes"_L1)));
        m_path = path;
        const auto root = parse(read(path));
        const Node *body = root->at({"document"_L1, "body"_L1});
        if (!body)
            return;
        blocks(*body);
        notes();
        out->parts.append({path, "<html><body>"_L1 + m_html + "</body></html>"_L1});
    }

private:
    struct Style {
        QString based;
        int level = -1, bold = -1, italic = -1; // level: of a heading, from 0
        QString number;
        int numberLevel = 0;
        bool title = false;
    };
    struct Level {
        QString format = u"decimal"_s, text;
        int start = 1;
    };
    struct Count {
        QList<int> at = QList<int>(9, 0);
    };

    void styles(const Node &root)
    {
        const Node *list = root.child("styles"_L1);
        for (const auto &c : list ? list->children : root.children) {
            if (c->name != "style"_L1)
                continue;
            Style s;
            const QString name = c->valueOf("name"_L1).toLower();
            s.based = c->valueOf("basedOn"_L1);
            s.title = name == "title"_L1;
            if (name.startsWith("heading "_L1))
                s.level = std::clamp(name.mid(8).toInt() - 1, 0, 8);
            if (const Node *p = c->child("pPr"_L1)) {
                if (const QString l = p->valueOf("outlineLvl"_L1); !l.isEmpty() && l.toInt() < 9)
                    s.level = std::max(0, l.toInt());
                if (const Node *n = p->child("numPr"_L1)) {
                    s.number = n->valueOf("numId"_L1);
                    s.numberLevel = n->valueOf("ilvl"_L1).toInt();
                }
            }
            if (const Node *r = c->child("rPr"_L1)) {
                s.bold = r->flag("b"_L1);
                s.italic = r->flag("i"_L1);
            }
            m_styles.insert(c->get("styleId"_L1), s);
        }
    }
    Style style(const QString &id) const // with what it is based on
    {
        Style s = m_styles.value(id);
        QString next = s.based;
        for (int n = 0; n < 12 && m_styles.contains(next); n++) {
            const Style b = m_styles.value(next);
            s.level = s.level < 0 ? b.level : s.level;
            s.bold = s.bold < 0 ? b.bold : s.bold;
            s.italic = s.italic < 0 ? b.italic : s.italic;
            if (s.number.isEmpty()) {
                s.number = b.number;
                s.numberLevel = b.numberLevel;
            }
            next = b.based;
        }
        return s;
    }
    void numbering(const Node &root)
    {
        const Node *list = root.child("numbering"_L1);
        if (!list)
            return;
        QHash<QString, QHash<int, Level>> kinds;
        const auto level = [](const Node &l) {
            Level v;
            if (const QString f = l.valueOf("numFmt"_L1); !f.isEmpty())
                v.format = f;
            v.text = l.valueOf("lvlText"_L1);
            if (const Node *s = l.child("start"_L1))
                v.start = s->get("val"_L1).toInt();
            return v;
        };
        for (const auto &c : list->children)
            if (c->name == "abstractNum"_L1)
                for (const auto &l : c->children)
                    if (l->name == "lvl"_L1)
                        kinds[c->get("abstractNumId"_L1)].insert(l->get("ilvl"_L1).toInt(), level(*l));
        for (const auto &c : list->children)
            if (c->name == "num"_L1) {
                const QString id = c->get("numId"_L1), kind = c->valueOf("abstractNumId"_L1);
                m_numbers[id] = kinds.value(kind);
                m_counter[id] = kind;
                for (const auto &o : c->children) {
                    if (o->name != "lvlOverride"_L1)
                        continue;
                    const int at = o->get("ilvl"_L1).toInt();
                    if (const Node *l = o->child("lvl"_L1))
                        m_numbers[id][at] = level(*l);
                    if (const QString s = o->valueOf("startOverride"_L1); !s.isEmpty()) {
                        m_numbers[id][at].start = s.toInt();
                        m_counter[id] = "own "_L1 + id; // it counts for itself
                    }
                }
            }
    }
    QString mark(const QString &id, int at)
    {
        const auto levels = m_numbers.value(id);
        if (!levels.contains(at) || at < 0 || at > 8)
            return {};
        const Level l = levels[at];
        if (l.format == "bullet"_L1)
            return QString(QChar(at % 2 ? 0x2013 : 0x2022));
        QList<int> &count = m_counts[m_counter[id]].at;
        for (int i = 0; i < at; i++)
            if (!count[i])
                count[i] = levels.value(i).start;
        count[at] = count[at] ? count[at] + 1 : l.start;
        std::fill(count.begin() + at + 1, count.end(), 0);
        QString text = l.text;
        for (int i = 0; i < 9; i++)
            text.replace('%' + QString::number(i + 1), numeral(count[i], levels.value(i).format));
        return text;
    }

    // Everything in a run or paragraph that is text, in its order.
    QString inlines(const Node &n, int bold, int italic)
    {
        QString out;
        for (const auto &c : n.children) {
            const QString &k = c->name;
            if (k == "r"_L1) {
                out += run(*c, bold, italic);
            } else if (k == "hyperlink"_L1) {
                const QString anchor = c->get("anchor"_L1), text = inlines(*c, bold, italic);
                out += anchor.isEmpty() ? "<u>"_L1 + text + "</u>"_L1 : "<a href=\"#"_L1 + safe(anchor) + "\">"_L1 + text + "</a>"_L1;
            } else if (k == "bookmarkStart"_L1) {
                if (const QString name = c->get("name"_L1); !name.isEmpty() && name != "_GoBack"_L1)
                    m_names += "<a name=\""_L1 + safe(name) + "\"></a>"_L1;
            } else if (k == "oMath"_L1 || k == "oMathPara"_L1) {
                out += "<i>"_L1 + equation(*c) + "</i>"_L1;
            } else if (k == "AlternateContent"_L1) { // the same thing twice, for new and old programs
                if (const Node *first = c->child("Choice"_L1))
                    out += inlines(*first, bold, italic);
            } else if (k == "ins"_L1 || k == "smartTag"_L1 || k == "sdt"_L1 || k == "sdtContent"_L1 || k == "fldSimple"_L1 || k == "moveTo"_L1 || k == "dir"_L1 || k == "bdo"_L1) {
                out += inlines(*c, bold, italic);
            }
        }
        return out;
    }
    QString run(const Node &r, int bold, int italic)
    {
        const Node *p = r.child("rPr"_L1);
        QString open, close, out;
        if (p) {
            const Style s = style(p->valueOf("rStyle"_L1));
            const auto pick = [&](QLatin1StringView name, int styled, int before) { const int own = p->flag(name); return own >= 0 ? own : styled >= 0 ? styled : before; };
            bold = pick("b"_L1, s.bold, bold);
            italic = pick("i"_L1, s.italic, italic);
            if (p->flag("vanish"_L1) == 1)
                return {};
        }
        const auto wrap = [&](const char *tag) { open += u"<%1>"_s.arg(QLatin1StringView(tag)); close = u"</%1>"_s.arg(QLatin1StringView(tag)) + close; };
        if (bold == 1) wrap("b");
        if (italic == 1) wrap("i");
        if (p) {
            if (p->flag("u"_L1) == 1) wrap("u");
            if (p->flag("strike"_L1) == 1) wrap("s");
            const QString place = p->valueOf("vertAlign"_L1);
            if (place == "superscript"_L1) wrap("sup");
            if (place == "subscript"_L1) wrap("sub");
            if (p->flag("highlight"_L1) == 1) {
                open += "<span style=\"background-color:#d8d8d8\">"_L1;
                close = "</span>"_L1 + close;
            }
        }
        for (const auto &c : r.children) {
            const QString &k = c->name;
            if (k == "t"_L1) {
                const QString text = p && p->flag("caps"_L1) == 1 ? c->text.toUpper() : c->text;
                out += open + safe(text) + close;
            } else if (k == "tab"_L1) {
                out += "&nbsp;&nbsp;&nbsp;&nbsp;"_L1;
            } else if (k == "br"_L1 || k == "cr"_L1) {
                if (c->get("type"_L1) == "page"_L1)
                    m_break = true;
                else
                    out += "<br>"_L1;
            } else if (k == "noBreakHyphen"_L1) {
                out += '-';
            } else if (k == "sym"_L1) {
                out += QChar(0x2022); // of a font for signs, which isn't here
            } else if (k == "footnoteReference"_L1 || k == "endnoteReference"_L1) {
                m_wanted.append({k.startsWith('e'), c->get("id"_L1)});
                out += u"<sup>[%1]</sup>"_s.arg(m_wanted.size());
            } else if (k == "drawing"_L1 || k == "pict"_L1 || k == "object"_L1 || k == "AlternateContent"_L1) {
                out += drawing(k == "AlternateContent"_L1 && c->child("Choice"_L1) ? *c->child("Choice"_L1) : *c);
            }
        }
        return out;
    }
    QString drawing(const Node &d)
    {
        QString out;
        const Node *size = d.find("extent"_L1), *blip = d.find("blip"_L1), *old = d.find("imagedata"_L1), *box = d.find("txbxContent"_L1);
        const double width = size ? size->get("cx"_L1).toDouble() / 9525 : 0;
        if (blip)
            out += picture(m_relations, blip->get("r:embed"_L1), width);
        else if (old)
            out += picture(m_relations, old->get("r:id"_L1), 0);
        if (box) { // a text box: its paragraphs come after this one
            QString kept;
            std::swap(kept, m_html);
            blocks(*box);
            std::swap(kept, m_html);
            m_boxes += kept;
        }
        return out;
    }
    void paragraph(const Node &n)
    {
        const Node *p = n.child("pPr"_L1);
        const QString id = p ? p->valueOf("pStyle"_L1) : QString();
        const Style s = style(id);
        QString number = s.number;
        int at = s.numberLevel;
        if (const Node *own = p ? p->child("numPr"_L1) : nullptr) {
            number = own->valueOf("numId"_L1);
            at = own->valueOf("ilvl"_L1).toInt();
        }
        if (p && p->flag("pageBreakBefore"_L1) == 1)
            m_break = true;
        const bool before = std::exchange(m_break, false);
        const int level = p && p->child("outlineLvl"_L1) ? p->valueOf("outlineLvl"_L1).toInt() : s.level;
        const bool heading = level >= 0 && level < 6;
        QString text = inlines(n, heading ? -1 : s.bold, s.italic);
        const QString lead = text.isEmpty() || number.isEmpty() || number == "0"_L1 ? QString() : mark(number, at);
        QString css;
        const QString align = p ? p->valueOf("jc"_L1) : QString();
        if (align == "center"_L1 || align == "right"_L1 || align == "end"_L1)
            css += align == "center"_L1 ? "text-align:center;"_L1 : "text-align:right;"_L1;
        if (before)
            css += "page-break-before:always;"_L1;
        double left = 0;
        if (const Node *i = p ? p->child("ind"_L1) : nullptr)
            left = (i->get("left"_L1).isEmpty() ? i->get("start"_L1) : i->get("left"_L1)).toDouble() / 15; // twentieths of a point
        if (!lead.isEmpty() && !heading) {
            css += u"margin-left:%1px;text-indent:-24px;"_s.arg(qRound(std::clamp(left > 0 ? left : 48.0 * (at + 1), 24.0, 400.0)));
            text = safe(lead) + "&nbsp;&nbsp;"_L1 + text;
        } else if (!heading && left > 0) {
            css += u"margin-left:%1px;"_s.arg(qRound(std::min(left, 400.0)));
        } else if (!lead.isEmpty()) {
            text = safe(lead) + ' ' + text;
        }
        QString tag = u"p"_s;
        if (s.title && !text.isEmpty()) {
            tag = u"h1"_s;
        } else if (heading && !text.isEmpty()) {
            tag = u"h%1"_s.arg(std::min(level + 1, 4));
            QString plain;
            words(n, &plain);
            if (!plain.trimmed().isEmpty() && m_out->entries.size() < 2000) {
                const QString name = u"eo%1"_s.arg(m_out->entries.size());
                m_names += "<a name=\""_L1 + name + "\"></a>"_L1;
                m_out->entries.append({(lead.isEmpty() ? QString() : lead + ' ') + plain.simplified().left(300), "/"_L1 + m_path + '#' + name, std::min(level, 5)});
            }
        }
        m_html += '<' + tag + (css.isEmpty() ? QString() : " style=\""_L1 + css + '"') + '>' + std::exchange(m_names, QString()) + (text.isEmpty() ? u"<br>"_s : text) + "</"_L1 + tag + ">\n"_L1;
        m_html += std::exchange(m_boxes, QString());
    }
    static void words(const Node &n, QString *out)
    {
        for (const auto &c : n.children) {
            if (c->name == "t"_L1)
                *out += c->text;
            else if (c->name == "tab"_L1 || c->name == "br"_L1)
                *out += ' ';
            else if (c->name != "del"_L1 && c->name != "drawing"_L1 && c->name != "Fallback"_L1)
                words(*c, out);
        }
    }
    void table(const Node &n)
    {
        m_html += "<table border=\"1\" cellspacing=\"0\" cellpadding=\"5\" width=\"100%\">"_L1;
        for (const auto &r : n.children) {
            if (r->name != "tr"_L1)
                continue;
            m_html += "<tr>"_L1;
            for (const auto &c : r->children) {
                if (c->name != "tc"_L1)
                    continue;
                const Node *p = c->child("tcPr"_L1);
                const int across = p ? p->valueOf("gridSpan"_L1).toInt() : 0;
                m_html += across > 1 ? u"<td colspan=\"%1\">"_s.arg(std::min(across, 60)) : u"<td>"_s;
                blocks(*c);
                m_html += "</td>"_L1;
            }
            m_html += "</tr>\n"_L1;
        }
        m_html += "</table><p></p>\n"_L1;
    }
    void blocks(const Node &n)
    {
        for (const auto &c : n.children) {
            if (m_html.size() > MOST_HTML)
                return;
            if (c->name == "p"_L1)
                paragraph(*c);
            else if (c->name == "tbl"_L1)
                table(*c);
            else if (c->name == "sdt"_L1 || c->name == "sdtContent"_L1 || c->name == "ins"_L1 || c->name == "customXml"_L1)
                blocks(*c);
        }
    }
    void notes()
    {
        const auto wanted = std::exchange(m_wanted, {});
        if (wanted.isEmpty())
            return;
        m_html += "<hr>"_L1;
        for (qsizetype i = 0; i < wanted.size(); i++)
            for (const auto &list : m_notes[wanted[i].first]->children)
                for (const auto &note : list->children)
                    if (note->get("id"_L1) == wanted[i].second) {
                        QString text;
                        for (const auto &p : note->children)
                            text += (text.isEmpty() ? QString() : u"<br>"_s) + inlines(*p, -1, -1);
                        m_html += u"<p>[%1] "_s.arg(i + 1) + text + "</p>\n"_L1;
                    }
    }

    Office *m_out;
    Relations m_relations;
    QString m_path, m_html, m_names, m_boxes;
    bool m_break = false;
    QHash<QString, Style> m_styles;
    QHash<QString, QHash<int, Level>> m_numbers;
    QHash<QString, QString> m_counter; // lists that go on counting together
    QHash<QString, Count> m_counts;
    std::unique_ptr<Node> m_notes[2];
    QList<std::pair<int, QString>> m_wanted;
};

class Slides {
public:
    Slides(const Office::Read &read, const QString &path, Office *out)
    {
        const Relations main = relations(read, path);
        const auto root = parse(read(path));
        const Node *list = root->at({"presentation"_L1, "sldIdLst"_L1});
        if (!list)
            return;
        for (const auto &c : list->children) {
            const QString slide = main.targets.value(c->get("r:id"_L1));
            if (slide.isEmpty() || out->parts.size() >= 2000)
                continue;
            m_relations = relations(read, slide);
            m_title.clear();
            m_name.clear();
            m_body.clear();
            const auto page = parse(read(slide));
            if (const Node *tree = page->at({"sld"_L1, "cSld"_L1, "spTree"_L1}))
                shapes(*tree);
            const qsizetype number = out->parts.size() + 1;
            QString html = "<html><body><p style=\"text-align:right\">"_L1 + QString::number(number) + "</p>"_L1 + (m_title.isEmpty() ? QString() : "<h1>"_L1 + m_title + "</h1>"_L1) + m_body;
            const QString shown = m_name.simplified().left(300);
            if (const QString notes = m_relations.first("notesSlide"_L1); !notes.isEmpty()) {
                m_relations = {};
                m_body.clear();
                const auto n = parse(read(notes));
                if (const Node *tree = n->at({"notes"_L1, "cSld"_L1, "spTree"_L1})) {
                    m_notes = true;
                    shapes(*tree);
                    m_notes = false;
                }
                if (!m_body.isEmpty())
                    html += "<hr><p><b>Notes</b></p>"_L1 + m_body;
            }
            out->parts.append({slide, html + "</body></html>"_L1});
            out->entries.append({QString::number(number) + (shown.isEmpty() ? QString() : "  "_L1 + shown), '/' + slide, 0});
        }
    }

private:
    void shapes(const Node &tree)
    {
        for (const auto &c : tree.children) {
            const Node *n = c.get();
            if (n->name == "AlternateContent"_L1 && !(n = n->child("Choice"_L1)))
                continue;
            if (n->name == "grpSp"_L1 || n->name == "Choice"_L1) {
                shapes(*n);
            } else if (n->name == "sp"_L1) {
                const Node *place = n->at({"nvSpPr"_L1, "nvPr"_L1, "ph"_L1});
                const QString kind = place ? place->get("type"_L1) : QString();
                static const QStringList empty{u"sldNum"_s, u"dt"_s, u"ftr"_s, u"hdr"_s, u"sldImg"_s};
                if (empty.contains(kind) || (m_notes && kind != "body"_L1))
                    continue;
                if (const Node *text = n->child("txBody"_L1))
                    texts(*text, kind == "title"_L1 || kind == "ctrTitle"_L1, place && kind != "subTitle"_L1 && !m_notes);
            } else if (n->name == "pic"_L1) {
                const Node *blip = n->find("blip"_L1), *size = n->find("ext"_L1);
                if (blip)
                    m_body += "<p style=\"text-align:center\">"_L1 + picture(m_relations, blip->get("r:embed"_L1), size ? size->get("cx"_L1).toDouble() / 9525 * 0.7 : 0) + "</p>"_L1;
            } else if (n->name == "graphicFrame"_L1) {
                if (const Node *t = n->find("tbl"_L1))
                    table(*t);
            }
        }
    }
    static QString line(const Node &p, QString *plain)
    {
        QString out;
        for (const auto &c : p.children) {
            if (c->name == "br"_L1) {
                out += "<br>"_L1;
                *plain += ' ';
            } else if (c->name == "r"_L1 || c->name == "fld"_L1) {
                const Node *t = c->child("t"_L1), *f = c->child("rPr"_L1);
                if (!t)
                    continue;
                const bool bold = f && f->get("b"_L1) == "1"_L1, italic = f && f->get("i"_L1) == "1"_L1;
                const int shift = f ? f->get("baseline"_L1).toInt() : 0;
                QString text = safe(t->text);
                if (shift)
                    text = (shift > 0 ? "<sup>"_L1 : "<sub>"_L1) + text + (shift > 0 ? "</sup>"_L1 : "</sub>"_L1);
                out += (bold ? "<b>"_L1 : ""_L1) + (italic ? "<i>"_L1 : ""_L1) + text + (italic ? "</i>"_L1 : ""_L1) + (bold ? "</b>"_L1 : ""_L1);
                *plain += t->text;
            } else if (c->name == "m"_L1 || c->name == "AlternateContent"_L1) {
                const Node *m = c->find("oMath"_L1);
                out += m ? "<i>"_L1 + equation(*m) + "</i>"_L1 : QString();
            }
        }
        return out;
    }
    void texts(const Node &body, bool title, bool points)
    {
        int counts[9] = {};
        for (const auto &p : body.children) {
            if (p->name != "p"_L1)
                continue;
            QString plain;
            const QString text = line(*p, &plain);
            if (title) {
                m_title += (m_title.isEmpty() || text.isEmpty() ? QString() : u"<br>"_s) + text;
                m_name += ' ' + plain;
                continue;
            }
            if (text.isEmpty() || m_body.size() > MOST_HTML)
                continue;
            const Node *f = p->child("pPr"_L1);
            const int level = f ? std::clamp(f->get("lvl"_L1).toInt(), 0, 8) : 0;
            QString lead;
            if (const Node *number = f ? f->child("buAutoNum"_L1) : nullptr) {
                const QString kind = number->get("type"_L1);
                const QString format = kind.startsWith("alphaLc"_L1) ? u"lowerLetter"_s : kind.startsWith("alphaUc"_L1) ? u"upperLetter"_s : kind.startsWith("romanLc"_L1) ? u"lowerRoman"_s : kind.startsWith("romanUc"_L1) ? u"upperRoman"_s : u"decimal"_s;
                lead = numeral(std::max(1, number->get("startAt"_L1).toInt()) + counts[level]++, format) + (kind.contains("Paren"_L1) ? ')' : '.');
            } else {
                counts[level] = 0;
                if ((points || (f && f->child("buChar"_L1))) && !(f && f->child("buNone"_L1)))
                    lead = QChar(level % 2 ? 0x2013 : 0x2022);
            }
            std::fill(counts + level + 1, counts + 9, 0);
            m_body += u"<p style=\"margin-left:%1px;text-indent:%2px\">"_s.arg((lead.isEmpty() ? 0 : 28) + 32 * level).arg(lead.isEmpty() ? 0 : -24) + (lead.isEmpty() ? QString() : lead + "&nbsp;&nbsp;"_L1) + text + "</p>\n"_L1;
        }
    }
    void table(const Node &t)
    {
        m_body += "<table border=\"1\" cellspacing=\"0\" cellpadding=\"5\" width=\"100%\">"_L1;
        for (const auto &r : t.children) {
            if (r->name != "tr"_L1)
                continue;
            m_body += "<tr>"_L1;
            for (const auto &c : r->children) {
                if (c->name != "tc"_L1 || c->get("hMerge"_L1) == "1"_L1)
                    continue;
                const int across = c->get("gridSpan"_L1).toInt();
                m_body += across > 1 ? u"<td colspan=\"%1\">"_s.arg(std::min(across, 60)) : u"<td>"_s;
                if (const Node *b = c->child("txBody"_L1))
                    texts(*b, false, false);
                m_body += "</td>"_L1;
            }
            m_body += "</tr>"_L1;
        }
        m_body += "</table>"_L1;
    }

    Relations m_relations;
    QString m_title, m_name, m_body;
    bool m_notes = false;
};

// Spreadsheets: what each cell last showed. Nothing is calculated again; charts and colors are left out.
class Sheets {
public:
    Sheets(const Office::Read &read, const QString &path, Office *out)
    {
        const Relations main = relations(read, path);
        const auto book = parse(read(path));
        const Node *w = book->child("workbook"_L1), *list = w ? w->child("sheets"_L1) : nullptr;
        if (!list)
            return;
        if (const Node *p = w->child("workbookPr"_L1); p && (p->get("date1904"_L1) == "1"_L1 || p->get("date1904"_L1) == "true"_L1))
            m_first = QDate(1904, 1, 1);
        words(read(main.first("sharedStrings"_L1)));
        formats(read(main.first("styles"_L1)));
        for (const auto &c : list->children) {
            const QString sheet = main.targets.value(c->get("r:id"_L1)), name = c->get("name"_L1).simplified().left(300);
            if (sheet.isEmpty() || c->get("state"_L1).contains("idden"_L1) || out->parts.size() >= 200)
                continue;
            const QString text = table(read(sheet));
            out->parts.append({sheet, "<html><body><h2>"_L1 + safe(name) + "</h2>"_L1 + (text.isEmpty() ? u"<p><i>Nothing in this sheet.</i></p>"_s : text) + "</body></html>"_L1});
            out->entries.append({name, '/' + sheet, 0});
        }
    }

private:
    static constexpr int MOST_ROWS = 2000, MOST_COLUMNS = 200, PAGE = 78; // PAGE: letters side by side
    struct Format {
        bool date = false, time = false, sum = false, percent = false, groups = false; // sum: of hours, beyond a day
        int decimals = -1, spare = 0; // spare: those of them that are left out when they are 0
        QString before;
    };
    struct Cell {
        QString text;
        bool number = false;
    };

    void words(const QByteArray &data)
    {
        QString one;
        int sounds = 0; // how Japanese is spoken stands beside it
        for (QXmlStreamReader x(data); !x.atEnd();) {
            const auto t = x.readNext();
            if (t == QXmlStreamReader::StartElement && x.name() == "rPh"_L1)
                sounds++;
            else if (t == QXmlStreamReader::EndElement && x.name() == "rPh"_L1)
                sounds--;
            else if (t == QXmlStreamReader::StartElement && x.name() == "t"_L1 && !sounds)
                one += x.readElementText(QXmlStreamReader::SkipChildElements);
            else if (t == QXmlStreamReader::EndElement && x.name() == "si"_L1)
                m_words << std::exchange(one, QString());
        }
    }
    static Format format(int id, const QString &code)
    {
        Format f;
        if (code.isEmpty()) {
            f.date = (id >= 14 && id <= 17) || id == 22;
            f.time = (id >= 18 && id <= 22) || (id >= 45 && id <= 47);
            f.sum = id == 46;
            f.percent = id == 9 || id == 10;
            f.groups = (id >= 3 && id <= 4) || (id >= 37 && id <= 44);
            f.decimals = id == 1 || id == 3 || id == 9 || id == 37 || id == 38 || id == 41 || id == 42 ? 0 : id == 2 || id == 4 || id == 10 || id == 39 || id == 40 || id == 43 || id == 44 ? 2 : -1;
            f.before = id == 42 || id == 44 ? u"$"_s : QString();
            return f;
        }
        const QString first = code.section(';', 0, 0);
        QString plain; // without what is only written
        for (qsizetype i = 0; i < first.size(); i++) {
            if (first[i] == '"') {
                const qsizetype end = first.indexOf('"', i + 1);
                if (plain.isEmpty() && end > i)
                    f.before += first.mid(i + 1, end - i - 1);
                i = end < 0 ? first.size() : end;
            } else if (first[i] == '[') {
                const qsizetype end = first.indexOf(']', i + 1);
                const QString in = first.mid(i + 1, end - i - 1);
                if (in.startsWith('$'))
                    f.before += in.mid(1).section('-', 0, 0);
                else if (in.startsWith('h', Qt::CaseInsensitive) || in.startsWith('m', Qt::CaseInsensitive))
                    f.time = f.sum = true;
                i = end < 0 ? first.size() : end;
            } else if (first[i] == '\\' || first[i] == '_' || first[i] == '*') {
                i++;
            } else if (QStringView(u"$€£¥").contains(first[i])) {
                f.before += first[i];
            } else {
                plain += first[i].toLower();
            }
        }
        if (plain == "general"_L1 || plain == "@"_L1)
            return {};
        f.date = plain.contains('y') || plain.contains('d');
        f.time |= plain.contains('h') || plain.contains('s');
        f.date |= !f.time && plain.contains('m');
        f.percent = plain.contains('%');
        f.groups = plain.contains(QRegularExpression(u"[#0?],[#0?]"_s));
        const qsizetype dot = plain.indexOf('.');
        f.decimals = plain.contains('0') || plain.contains('#') ? 0 : -1;
        for (qsizetype i = dot + 1; dot >= 0 && i < plain.size() && (plain[i] == '0' || plain[i] == '#' || plain[i] == '?'); i++)
            f.decimals++, f.spare = plain[i] == '0' ? 0 : f.spare + 1;
        if (plain.contains("e+"_L1) || plain.contains('/') || plain.contains('?'))
            f.decimals = -1; // as it is
        return f;
    }
    void formats(const QByteArray &data)
    {
        const auto root = parse(data);
        const Node *s = root->child("styleSheet"_L1);
        QHash<int, QString> own;
        if (const Node *n = s ? s->child("numFmts"_L1) : nullptr)
            for (const auto &c : n->children)
                own.insert(c->get("numFmtId"_L1).toInt(), c->get("formatCode"_L1));
        if (const Node *n = s ? s->child("cellXfs"_L1) : nullptr)
            for (const auto &c : n->children) {
                const int id = c->get("numFmtId"_L1).toInt();
                m_formats << format(id, own.value(id));
            }
    }
    QString number(const QString &value, int style) const
    {
        bool good;
        double v = value.toDouble(&good);
        if (!good || !std::isfinite(v))
            return value;
        const Format f = style >= 0 && style < m_formats.size() ? m_formats[style] : Format();
        if ((f.date || f.time) && v >= 0 && v < 3e6) {
            const qint64 seconds = qRound64((v - std::floor(v)) * 86400);
            const QTime time = QTime(0, 0).addSecs(int(seconds % 86400));
            const QString clock = time.toString(time.second() ? u"HH:mm:ss"_s : u"HH:mm"_s);
            if (!f.date)
                return !f.sum ? clock : u"%1:%2"_s.arg(qRound64(v * 1440) / 60).arg(qRound64(v * 1440) % 60, 2, 10, '0'_L1);
            // The first calendars had a 29 February 1900; from March on it is right.
            const QDate day = m_first.addDays(qint64(v) + seconds / 86400 + (m_first.year() == 1899 && v < 60 ? 1 : 0));
            return QLocale::c().toString(day, u"d MMM yyyy"_s) + (f.time ? ' ' + clock : QString());
        }
        if (f.percent)
            v *= 100;
        QString out;
        if (f.decimals >= 0) {
            out = QString::number(std::abs(v), 'f', std::min(f.decimals, 10));
            for (int i = 0; i < f.spare && out.contains('.') && out.endsWith('0'); i++)
                out.chop(out.endsWith(".0"_L1) ? 2 : 1);
            if (f.groups) {
                qsizetype at = out.indexOf('.');
                for (at = (at < 0 ? out.size() : at) - 3; at > 0; at -= 3)
                    out.insert(at, ',');
            }
        } else {
            out = QString::number(std::abs(v), 'g', 10);
        }
        return (v < 0 && out.contains(QRegularExpression(u"[1-9]"_s)) ? u"−"_s : QString()) + f.before + out + (f.percent ? "%"_L1 : ""_L1);
    }
    static QString letters(int column)
    {
        QString out;
        for (column++; column > 0; column = (column - 1) / 26)
            out.prepend(QChar('A' + (column - 1) % 26));
        return out;
    }
    QString table(const QByteArray &data)
    {
        std::vector<std::vector<Cell>> rows;
        std::vector<int> width;
        int more = 0, next = 0;
        for (QXmlStreamReader x(data); !x.atEnd();) {
            if (x.readNext() != QXmlStreamReader::StartElement)
                continue;
            if (x.name() == "row"_L1) {
                next = 0;
                if (!rows.empty() && rows.back().empty())
                    rows.pop_back();
                if (int(rows.size()) >= MOST_ROWS || m_size > MOST_HTML / 4) {
                    more++;
                    x.skipCurrentElement();
                } else {
                    rows.emplace_back();
                }
            } else if (x.name() == "c"_L1 && !rows.empty()) {
                const QXmlStreamAttributes a = x.attributes();
                const QString place = a.value("r"_L1).toString(), type = a.value("t"_L1).toString();
                const int style = a.value("s"_L1).toInt();
                int column = 0;
                for (const QChar c : place)
                    if (c >= 'A' && c <= 'Z' && column < 1000)
                        column = column * 26 + (c.unicode() - 'A' + 1);
                column = column ? column - 1 : next;
                next = column + 1;
                QString value;
                while (!x.atEnd() && !(x.readNext() == QXmlStreamReader::EndElement && x.name() == "c"_L1))
                    if (x.tokenType() == QXmlStreamReader::StartElement && (x.name() == "v"_L1 || x.name() == "t"_L1))
                        value += x.readElementText(QXmlStreamReader::SkipChildElements);
                if (value.trimmed().isEmpty() || column >= MOST_COLUMNS)
                    continue;
                Cell cell;
                if (type == "s"_L1) {
                    cell.text = m_words.value(value.toInt());
                    if (cell.text.trimmed().isEmpty())
                        continue;
                } else if (type == "b"_L1) {
                    cell.text = value == "1"_L1 ? u"TRUE"_s : u"FALSE"_s;
                } else if (type.isEmpty() || type == "n"_L1) {
                    cell = {number(value, style), true};
                } else {
                    cell.text = value;
                }
                cell.text = cell.text.left(4000);
                m_size += cell.text.size() + 20;
                std::vector<Cell> &row = rows.back();
                if (int(row.size()) <= column)
                    row.resize(size_t(column) + 1);
                if (int(width.size()) <= column)
                    width.resize(size_t(column) + 1);
                int longest = 0;
                for (const auto &line : cell.text.split('\n'))
                    longest = std::max(longest, int(line.size()));
                width[size_t(column)] = std::max(width[size_t(column)], std::clamp(longest, 2, 36));
                row[size_t(column)] = cell;
            }
        }
        if (!rows.empty() && rows.back().empty())
            rows.pop_back();
        // As many columns as fit; the others follow below, each time with the first one, which mostly says what a row is about.
        std::vector<int> used;
        for (int c = 0; c < int(width.size()); c++)
            if (width[size_t(c)])
                used.push_back(c);
        QString out;
        for (size_t at = 0; at < used.size();) {
            std::vector<int> columns;
            int room = PAGE;
            if (at)
                columns.push_back(used[0]), room -= std::min(width[size_t(used[0])] + 2, PAGE / 2);
            const size_t from = at;
            while (at < used.size() && (at == from || room >= width[size_t(used[at])] + 2))
                room -= width[size_t(used[at])] + 2, columns.push_back(used[at++]);
            if (from || at < used.size())
                out += "<p><b>"_L1 + letters(used[from]) + (at - from > 1 ? u"–"_s + letters(used[at - 1]) : QString()) + "</b></p>"_L1;
            out += "<table border=\"1\" cellspacing=\"0\" cellpadding=\"4\">"_L1;
            for (const auto &row : rows) {
                if (out.size() > MOST_HTML)
                    break;
                out += "<tr>"_L1;
                for (const int c : columns) {
                    const Cell cell = c < int(row.size()) ? row[size_t(c)] : Cell();
                    out += (cell.number ? "<td align=\"right\">"_L1 : "<td>"_L1) + safe(cell.text).replace('\n', "<br>"_L1) + "</td>"_L1;
                }
                out += "</tr>"_L1;
            }
            out += "</table><p></p>\n"_L1;
        }
        if (more)
            out += "<p><i>And "_L1 + QString::number(more) + " more rows.</i></p>"_L1;
        return out;
    }

    QDate m_first{1899, 12, 30};
    QStringList m_words;
    QList<Format> m_formats;
    qsizetype m_size = 0;
};

} // namespace

bool Office::open(const Read &read)
{
    const QString path = relations(read, QString()).first("officeDocument"_L1);
    if (path.isEmpty())
        return false;
    // The first element says what it is.
    QXmlStreamReader x(read(path));
    x.readNextStartElement();
    if (x.name() == "document"_L1)
        Word(read, path, this);
    else if (x.name() == "presentation"_L1)
        Slides(read, path, this);
    else if (x.name() == "workbook"_L1)
        Sheets(read, path, this);
    return !parts.isEmpty();
}
