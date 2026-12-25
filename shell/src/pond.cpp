// SPDX-License-Identifier: GPL-2.0-or-later
#include "pond.h"
#include "look.h"
#include <QPainter>
#include <QQuickPaintedItem>
#include <QQuickWindow>
#include <cmath>

static constexpr double PACE = 0.125;     // seconds between two pictures
static constexpr double SPINE = 5;       // points between two places on the path
static constexpr int LEVELS = 4;         // faint, dim, plain, bright
static constexpr double PARTS[LEVELS] = {0.24, 0.42, 0.7, 1.0};

namespace {
class Tile : public QQuickPaintedItem {
public:
    Tile(Pond *pond, int column, int row, QPointF at) : QQuickPaintedItem(pond), m_pond(pond), m_column(column), m_row(row)
    {
        setOpaquePainting(true);
        setPosition(at);
    }
    void paint(QPainter *painter) override { m_pond->paintTile(painter, m_column, m_row); }

private:
    Pond *m_pond;
    int m_column, m_row;
};

double length(QPointF p) { return std::hypot(p.x(), p.y()); }

// Half the width of a carp seen from above, as a part of its length; t from the nose (0) to where the tail fin begins (1).
double girth(double t)
{
    if (t < 0 || t > 1)
        return 0;
    const double front = std::sqrt(std::min(1.0, t / 0.24)), back = t < 0.3 ? 1 : 1 - std::pow((t - 0.3) / 0.7, 1.5) * 0.82;
    return 0.14 * front * back;
}

// The character for an edge, by where in it the shape lies.
char outline(QPointF weight)
{
    const double x = weight.x() * 2, y = weight.y();
    if (std::abs(x) < 0.45 * std::abs(y))
        return y > 0 ? '_' : '"';
    if (std::abs(y) < 0.45 * std::abs(x))
        return x > 0 ? '(' : ')';
    return (x > 0) == (y > 0) ? '/' : '\\';
}

// A number from 0 to 1 that is always the same for the same place on the same fish.
double chance(quint32 seed, int a, int b)
{
    quint32 h = seed ^ quint32(a) * 0x9E3779B1u ^ quint32(b) * 0x85EBCA77u;
    h = (h ^ h >> 15) * 0x2C1B3C6Du;
    h = (h ^ h >> 12) * 0x297A2D39u;
    return ((h ^ h >> 15) & 0xffff) / 65535.0;
}
}

Pond::Pond(QQuickItem *parent) : QQuickItem(parent), m_random(QRandomGenerator::securelySeeded())
{
    m_timer.setInterval(int(PACE * 1000));
    connect(&m_timer, &QTimer::timeout, this, [this] { step(PACE); look(); });
}

void Pond::setRunning(bool on)
{
    if (on == running())
        return;
    on ? m_timer.start() : m_timer.stop();
    emit changed();
}

void Pond::setInk(const QColor &c) { m_ink = c; m_glyphs.clear(); m_shown.clear(); look(); emit changed(); }
void Pond::setGround(const QColor &c) { m_ground = c; m_glyphs.clear(); m_shown.clear(); look(); emit changed(); }
void Pond::setDeep(const QVariantList &areas) { m_deep = areas; look(); emit changed(); }

void Pond::geometryChange(const QRectF &now, const QRectF &before)
{
    QQuickItem::geometryChange(now, before);
    const int columns = int(std::ceil(now.width() / CELL_W)), rows = int(std::ceil(now.height() / CELL_H));
    if (columns == m_columns && rows == m_rows)
        return;
    qDeleteAll(m_tiles);
    m_tiles.clear();
    m_columns = std::max(0, columns);
    m_rows = std::max(0, rows);
    m_shown.clear();
    // The compositor gives up on pictures that changed in more than 20 rectangles, and draws all. It counts them in rows of
    // the panel, which is upright: few and long tiles across those keep the number low.
    const bool wide = now.width() > now.height();
    m_tileW = wide ? 20 : 8;
    m_tileH = wide ? 5 : 10;
    for (int y = 0; y * m_tileH < m_rows; y++)
        for (int x = 0; x * m_tileW < m_columns; x++)
            m_tiles.append(new Tile(this, x, y, QPointF(x * m_tileW * CELL_W, y * m_tileH * CELL_H)));
    fill();
    look();
}

// As if the fish had been there before.
void Pond::fill()
{
    m_fish.clear();
    m_ripples.clear();
    if (m_columns < 20 || m_rows < 10)
        return;
    const int count = std::clamp(int(width() * height() / 125000), 3, 7);
    for (int i = 0; i < count; i++) {
        m_fish.append(Fish());
        enter(m_fish.last(), height() * (i + 0.6) / count);
    }
    for (int i = 0; i < 20; i++)
        step(PACE);
}

void Pond::enter(Fish &fish, double y)
{
    fish.seed = m_random.generate();
    fish.length = 115 + m_random.bounded(80.0);
    fish.speed = 26 + m_random.bounded(20.0);
    fish.phase = m_random.bounded(6.28);
    fish.wander = m_random.bounded(6.28);
    fish.heading = m_random.bounded(0.6) - 0.3;
    // Of some places, the one farthest from the others.
    double best = -1;
    for (int i = 0; i < 8; i++) {
        const QPointF at(width() * (0.06 + m_random.bounded(0.88)), y);
        double room = 1e9;
        for (const Fish &other : std::as_const(m_fish))
            if (&other != &fish)
                room = std::min(room, length(other.head - at));
        if (room > best) {
            best = room;
            fish.head = at;
        }
    }
    fish.path.clear();
    for (double s = 0; s < fish.length * 1.4; s += SPINE)
        fish.path.append(fish.head - QPointF(std::sin(fish.heading), std::cos(fish.heading)) * s);
}

void Pond::touch(QPointF at)
{
    if (!running())
        return;
    m_ripples = {{at, 0}}; // one at a time: see the tiles
    for (Fish &fish : m_fish) {
        const QPointF away = fish.head - QPointF(std::sin(fish.heading), std::cos(fish.heading)) * fish.length * 0.3 - at;
        const double fright = 1.25 - length(away) / 240;
        if (fright > 0.2 && fright > fish.fright) {
            fish.fright = std::min(1.0, fright);
            fish.flight = std::atan2(away.x(), away.y());
        }
    }
    look();
}

void Pond::step(double seconds)
{
    for (Fish &fish : m_fish) {
        fish.wander += seconds * 0.35;
        // Down the pond, a little to and fro, away from the banks and from each other.
        double aim = 0.42 * std::sin(fish.wander) + 0.2 * std::sin(fish.wander * 2.7 + fish.seed % 7);
        aim += 0.9 * std::max(0.0, 1 - fish.head.x() / 90) - 0.9 * std::max(0.0, 1 - (width() - fish.head.x()) / 90);
        double hurry = 1;
        for (const Fish &other : std::as_const(m_fish)) {
            const QPointF away = fish.head - (other.head - QPointF(0, other.length * 0.4));
            const double distance = length(away);
            if (&other == &fish || distance > 150)
                continue;
            aim += (away.x() >= 0 ? 0.7 : -0.7) * (1 - distance / 150);
            if (away.y() < 0)
                hurry = std::min(hurry, 0.6 + 0.4 * distance / 150); // whoever is behind waits
        }
        aim = std::clamp(aim, -1.1, 1.1);
        double turn = 1.1;
        if (fish.fright > 0.15) {
            aim = fish.flight;
            turn = 5;
            hurry = 1;
        }
        fish.heading = std::remainder(fish.heading + std::remainder(aim - fish.heading, 2 * M_PI) * std::min(1.0, seconds * turn), 2 * M_PI);
        hurry *= 1 + 5 * fish.fright;
        fish.fright = std::max(0.0, fish.fright - seconds * 0.75);
        // Fish push and glide.
        const double push = 1 + 0.35 * std::sin(fish.wander * 3.1);
        const double way = fish.speed * push * hurry * seconds;
        fish.phase += seconds * std::min(15.0, 2.2 + 3.2 * push * hurry * fish.speed / 40);
        fish.head += QPointF(std::sin(fish.heading), std::cos(fish.heading)) * way;
        while (length(fish.head - fish.path.first()) >= SPINE) {
            const QPointF from = fish.path.first(), to = fish.head - from;
            fish.path.prepend(from + to / length(to) * SPINE);
            fish.path.removeLast();
        }
        if (m_random.bounded(1.0) < seconds / 14 && m_ripples.isEmpty() && fish.head.y() > 40 && fish.head.y() < height() - 40)
            m_ripples.append({fish.head, 0});
        if (fish.head.y() > height() + fish.length * 1.5)
            enter(fish, -20 - m_random.bounded(80.0));
    }
    for (Ripple &ripple : m_ripples)
        ripple.age += seconds;
    m_ripples.removeIf([](const Ripple &r) { return r.age > 2.6; });
}

void Pond::put(int x, int y, char c, int level)
{
    if (x >= 0 && y >= 0 && x < m_columns && y < m_rows)
        m_cells[y * m_columns + x] = {c, quint8(level)};
}

void Pond::drawFish(const Fish &fish)
{
    // The backbone: the way the head took, and the wave that runs down it, wider toward the tail.
    const double whole = 1.27; // with the tail fin
    const int joints = int(fish.length * whole / SPINE) + 1;
    QList<QPointF> spine;
    QRectF box(fish.head, QSizeF(0, 0));
    for (int i = 0; i < joints && i < fish.path.size(); i++) {
        const double t = i * SPINE / fish.length;
        const QPointF along = fish.path[std::max(0, i - 1)] - fish.path[std::min(int(fish.path.size()) - 1, i + 1)];
        const QPointF side = QPointF(-along.y(), along.x()) / std::max(0.01, length(along));
        const QPointF at = (i ? fish.path[i] : fish.head) + side * fish.length * (0.008 + 0.085 * t * t) * std::sin(fish.phase - 4.2 * t);
        spine.append(at);
        box = box.united(QRectF(at, QSizeF(0.1, 0.1)));
    }
    if (spine.size() < 3)
        return;
    const double reach = fish.length * 0.3;
    box.adjust(-reach, -reach, reach, reach);
    if (!box.intersects(boundingRect()))
        return;

    enum Part { WATER, BODY, FIN, TAIL };
    // Where on the fish a place is, looked for between two joints.
    const auto part = [&](QPointF p, int from, int to, double &t, double &d) {
        double nearest = 1e18;
        for (int i = from; i < to; i++) {
            const QPointF a = spine[i], ab = spine[i + 1] - a, ap = p - a;
            const double f = std::clamp(QPointF::dotProduct(ap, ab) / std::max(0.01, QPointF::dotProduct(ab, ab)), 0.0, 1.0);
            const QPointF off = ap - ab * f;
            const double square = QPointF::dotProduct(off, off);
            if (square < nearest) {
                nearest = square;
                t = i + f;
                d = ab.x() * ap.y() - ab.y() * ap.x();
            }
        }
        const bool beyond = t > spine.size() - 1.001; // the last joint: only the distance is known, not the side
        t *= SPINE / fish.length;
        d = std::copysign(std::sqrt(nearest), d) / fish.length;
        const double off = std::abs(d);
        if (off < girth(t))
            return BODY;
        if (beyond)
            return WATER;
        // The tail fin: opens behind the body, with a notch in the middle.
        if (t > 0.94 && off < 0.022 + (t - 0.94) * 0.5 && t < 1.08 + off * 1.5)
            return TAIL;
        // Two pairs of fins, swept back; the front ones beat slowly.
        const double beat = 0.03 * std::sin(fish.phase * 0.5);
        const double front = t - 0.27 - (off - 0.1) * (0.75 + beat), rear = t - 0.62 - (off - 0.07) * 1.1;
        if (off < 0.245 + beat && front > 0 && front < 0.13 - (off - 0.1) * 0.35)
            return FIN;
        if (off < 0.145 && rear > 0 && rear < 0.075)
            return FIN;
        return WATER;
    };

    const int left = std::max(0, int(box.left() / CELL_W)), right = std::min(m_columns - 1, int(box.right() / CELL_W));
    const int top = std::max(0, int(box.top() / CELL_H)), bottom = std::min(m_rows - 1, int(box.bottom() / CELL_H));
    for (int y = top; y <= bottom; y++)
        for (int x = left; x <= right; x++) {
            // Most characters are nowhere near the fish. For the others the nearest joint is known now.
            const QPointF middle((x + 0.5) * CELL_W, (y + 0.5) * CELL_H);
            double nearest = 1e18;
            int joint = 0;
            for (int i = 0; i < spine.size(); i++)
                if (const QPointF v = spine[i] - middle; QPointF::dotProduct(v, v) < nearest) {
                    nearest = QPointF::dotProduct(v, v);
                    joint = i;
                }
            if (nearest > reach * reach)
                continue;
            const int from = std::max(0, joint - 3), to = std::min(int(spine.size()) - 1, joint + 3);
            // Each character is looked at in eight places: how many are fish, of which part, and on which side.
            int body = 0, fin = 0, tail = 0;
            double t = 0, d = 0, mt = 0, md = 0;
            QPointF weight;
            for (int k = 0; k < 8; k++) {
                const QPointF in((k % 2 + 0.5) / 2, (k / 2 + 0.5) / 4);
                const Part what = part(QPointF((x + in.x()) * CELL_W, (y + in.y()) * CELL_H), from, to, t, d);
                if (what == WATER)
                    continue;
                (what == BODY ? body : what == FIN ? fin : tail)++;
                mt += t;
                md += d;
                weight += in - QPointF(0.5, 0.5);
            }
            const int all = body + fin + tail;
            if (all < 2)
                continue;
            mt /= all;
            md /= all;
            if (body * 2 < all) {
                put(x, y, all > 5 ? (tail ? '|' : ':') : all > 3 ? ':' : weight.y() > 0 ? '.' : '\'', tail ? 2 : 1);
                continue;
            }
            if (all < 7) { // the outline, by where the fish is in the character
                put(x, y, outline(weight), 2);
                continue;
            }
            // The patches of a koi, in the fish's own coordinates.
            const double across = md / std::max(0.02, girth(std::min(mt, 0.98)));
            const bool patch = chance(fish.seed, int(mt * 5.5 + across * 0.7 + 10), 1) < 0.55;
            if (mt > 0.07 && mt < 0.15 && std::abs(across) > 0.45)
                put(x, y, 'o', 3); // eyes
            else if (patch)
                put(x, y, chance(fish.seed, int(mt * 23), int(across * 3 + 9)) < 0.5 ? '#' : '@', 3);
            else
                put(x, y, std::abs(across) < 0.25 ? '|' : chance(fish.seed, int(mt * 23), int(across * 3 + 9)) < 0.6 ? ':' : ';', 2);
        }
}

// A leaf of a water lily: round, with a notch.
void Pond::drawLeaf(QPointF at, double radius, double notch, bool flower)
{
    const auto on = [&](QPointF p) {
        const QPointF v = p - at;
        const double r = length(v), angle = std::remainder(std::atan2(v.y(), v.x()) - notch, 2 * M_PI);
        return r < radius && !(std::abs(angle) < 0.3 && r > radius * 0.15);
    };
    for (int y = int((at.y() - radius) / CELL_H) - 1; y <= int((at.y() + radius) / CELL_H) + 1; y++)
        for (int x = int((at.x() - radius) / CELL_W) - 1; x <= int((at.x() + radius) / CELL_W) + 1; x++) {
            int n = 0;
            QPointF weight;
            for (int k = 0; k < 8; k++) {
                const QPointF in((k % 2 + 0.5) / 2, (k / 2 + 0.5) / 4);
                if (on(QPointF((x + in.x()) * CELL_W, (y + in.y()) * CELL_H))) {
                    n++;
                    weight += in - QPointF(0.5, 0.5);
                }
            }
            if (n < 2)
                continue;
            const QPointF v = QPointF((x + 0.5) * CELL_W, (y + 0.5) * CELL_H) - at;
            if (flower && length(v) < radius * 0.34) {
                put(x, y, length(v) < radius * 0.12 ? '@' : '*', 3);
            } else if (n < 7) {
                put(x, y, outline(weight), 1);
            } else {
                put(x, y, (x + y) % 2 ? '.' : ' ', 0);
            }
        }
}

void Pond::look()
{
    if (!m_columns || !m_rows)
        return;
    m_cells.fill(Cell(), m_columns * m_rows);
    for (const Ripple &ripple : std::as_const(m_ripples))
        for (int ring = 0; ring < 2; ring++) {
            const double r = 6 + ripple.age * 26 - ring * 16;
            if (r < 5)
                continue;
            for (double a = 0; a < 2 * M_PI; a += 5 / r) {
                const QPointF p = ripple.at + QPointF(std::cos(a), std::sin(a)) * r;
                if (p.x() >= 0 && p.y() >= 0)
                    put(int(p.x() / CELL_W), int(p.y() / CELL_H), std::fmod(p.y(), CELL_H) > 6 ? '.' : '\'', ripple.age < 1.3 ? 1 : 0);
            }
        }
    for (const Fish &fish : std::as_const(m_fish))
        drawFish(fish);
    drawLeaf({width() * 0.965, height() * 0.72}, 62, 2.6, true);
    drawLeaf({width() * 0.90, height() * 0.93}, 44, -1.9, false);
    drawLeaf({width() * 0.50, height() * 0.015}, 50, 1.2, false);
    drawLeaf({width() * 0.02, height() * 0.10}, 56, 0.4, false);
    for (const QVariant &area : std::as_const(m_deep)) {
        const QRectF r = area.toRectF();
        for (int y = std::max(0, int(r.top() / CELL_H)); y < std::min(m_rows, int(std::ceil(r.bottom() / CELL_H))); y++)
            for (int x = std::max(0, int(r.left() / CELL_W)); x < std::min(m_columns, int(std::ceil(r.right() / CELL_W))); x++)
                m_cells[y * m_columns + x].level = 0;
    }

    const bool anew = m_shown.size() != m_cells.size();
    const int across = (m_columns + m_tileW - 1) / m_tileW;
    for (int i = 0; i < m_tiles.size(); i++) {
        bool differs = anew, any = false;
        for (int y = i / across * m_tileH; y < std::min(m_rows, (i / across + 1) * m_tileH); y++)
            for (int x = i % across * m_tileW; x < std::min(m_columns, (i % across + 1) * m_tileW); x++) {
                const Cell &cell = m_cells[y * m_columns + x];
                any |= cell.c != ' ';
                differs |= !anew && cell != m_shown[y * m_columns + x];
            }
        if (!differs)
            continue;
        m_tiles[i]->setSize(any ? QSizeF(m_tileW * CELL_W, m_tileH * CELL_H) : QSizeF(0, 0)); // an empty one keeps no picture
        if (any)
            m_tiles[i]->update();
    }
    m_shown = m_cells;
}

const QImage &Pond::glyph(char c, int level, qreal ratio)
{
    QImage &image = m_glyphs[c * LEVELS + level];
    if (image.isNull() || image.devicePixelRatio() != ratio) {
        image = QImage(qRound(CELL_W * ratio), qRound(CELL_H * ratio), QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(ratio);
        image.fill(Qt::transparent);
        QPainter p(&image);
        QFont font("EliOS Phosphor 12");
        font.setPixelSize(CELL_H);
        font.setBold(level == LEVELS - 1);
        p.setFont(font);
        p.setPen(Look::mix(m_ground, m_ink, PARTS[level]));
        p.drawText(QPointF(0, QFontMetricsF(font).ascent()), QString(QChar::fromLatin1(c)));
    }
    return image;
}

void Pond::paintTile(QPainter *painter, int column, int row)
{
    const qreal ratio = window() ? window()->effectiveDevicePixelRatio() : 1;
    painter->fillRect(0, 0, m_tileW * CELL_W, m_tileH * CELL_H, m_ground);
    const QColor line = Look::mix(m_ground, m_ink, 0.05); // the tube's lines, as behind everything else ("tile-scan")
    for (int y = (8 - row * m_tileH * CELL_H % 8) % 8 - 8; y < m_tileH * CELL_H; y += 8)
        painter->fillRect(0, y, m_tileW * CELL_W, 2, line);
    if (m_shown.size() != m_columns * m_rows)
        return;
    for (int y = 0; y < m_tileH && row * m_tileH + y < m_rows; y++)
        for (int x = 0; x < m_tileW && column * m_tileW + x < m_columns; x++)
            if (const Cell &cell = m_shown[(row * m_tileH + y) * m_columns + column * m_tileW + x]; cell.c != ' ')
                painter->drawImage(QPointF(x * CELL_W, y * CELL_H), glyph(cell.c, cell.level, ratio));
}
