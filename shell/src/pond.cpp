// SPDX-License-Identifier: GPL-2.0-or-later
#include "pond.h"
#include "look.h"
#include <QPainter>
#include <QQuickPaintedItem>
#include <QQuickWindow>
#include <cmath>

static constexpr double PACE = 0.125;     // seconds between two pictures
static constexpr double SPINE = 5;       // points between two places on the path
// What a character is painted with: one of the inks, and how much of it on the ground.
enum Ink { PHOSPHOR, OWN, WHITES, REDS, GOLDS, BLUES, BLACKS };
enum Level { FAINT, DIM, PLAIN, BRIGHT, OWN_DIM, OWN_PLAIN, OWN_BRIGHT, WHITE_DIM, WHITE, RED_DIM, RED, GOLD_DIM, GOLD, BLUE_DIM, BLUE, BLACK,
    DEEP_OWN, DEEP_WHITE, DEEP_RED, DEEP_GOLD, DEEP_BLUE, LEVELS };
static constexpr struct { Ink ink; double part; bool bold; Level deep; } PAINTS[LEVELS] = { // deep: the same below something to read
    {PHOSPHOR, 0.24, false, FAINT}, {PHOSPHOR, 0.42, false, FAINT}, {PHOSPHOR, 0.7, false, FAINT}, {PHOSPHOR, 1, true, FAINT},
    {OWN, 0.42, false, DEEP_OWN}, {OWN, 0.7, false, DEEP_OWN}, {OWN, 1, true, DEEP_OWN},
    {WHITES, 0.55, false, DEEP_WHITE}, {WHITES, 0.95, false, DEEP_WHITE}, {REDS, 0.65, false, DEEP_RED}, {REDS, 1, true, DEEP_RED},
    {GOLDS, 0.6, false, DEEP_GOLD}, {GOLDS, 1, true, DEEP_GOLD}, {BLUES, 0.6, false, DEEP_BLUE}, {BLUES, 1, false, DEEP_BLUE}, {BLACKS, 0.45, false, DEEP_WHITE},
    {OWN, 0.24, false, DEEP_OWN}, {WHITES, 0.22, false, DEEP_WHITE}, {REDS, 0.32, false, DEEP_RED}, {GOLDS, 0.27, false, DEEP_GOLD}, {BLUES, 0.27, false, DEEP_BLUE}};
// On a black screen, and on a lit one, where white has to be gray to be seen, and black can be black.
static constexpr QRgb INKS[2][BLACKS + 1] = {{0, 0, 0xfffff4e6, 0xffff5522, 0xffffb42e, 0xff7fa8d8, 0xff8a8690}, {0, 0, 0xff77706a, 0xffb82c08, 0xff9a6200, 0xff2f5f96, 0xff000000}};

// The kinds of fish. The patterns are painted in drawFish.
enum Pattern { KOHAKU, SANKE, SHOWA, TANCHO, OGON, ASAGI, BUTTERFLY, GOLDFISH, MINNOW };
static constexpr struct { const char *name; double length, girth, fins, tail, pace; bool barbels; } TYPES[] = {
    {"kohaku", 1, 1, 1, 1, 1, true},         // white with red patches
    {"sanke", 1, 1, 1, 1, 1, true},          // and black spots besides
    {"showa", 1, 1, 1, 1, 1, true},          // red and black, with a little white
    {"tancho", 1, 1, 1, 1, 1, true},         // white, but for a red disc on the head
    {"ogon", 1, 1, 1, 1, 1, true},           // gold all over
    {"asagi", 1, 1, 1, 1, 1, true},          // a net of blue scales, red at the sides
    {"butterfly", 1, 0.9, 1.45, 1.7, 0.85, true}, // white and gold, with long fins
    {"goldfish", 0.62, 1.5, 1.05, 1.5, 0.8, false}, // short and round, with a veil
    {"minnow", 0.42, 0.75, 0.75, 0.8, 1.5, false}};  // small, slim and quick
static constexpr double VEIL = 0.42; // how long the tail fin is, as a part of the body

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
void Pond::setColors(const QString &colors) { m_colors = colors; m_glyphs.clear(); m_shown.clear(); look(); emit changed(); }
void Pond::setSpeed(double speed) { m_speed = std::isfinite(speed) ? std::clamp(speed, 0.1, 4.0) : 1; emit changed(); }
void Pond::setLeaves(bool on) { m_leaves = on; look(); emit changed(); }

// Those that swim stay where they are, whatever is changed about them.
void Pond::setSize(double size)
{
    m_size = std::isfinite(size) ? std::clamp(size, 0.3, 2.5) : 1;
    for (Fish &fish : m_fish)
        measure(fish);
    look();
    emit changed();
}

void Pond::setTypes(const QStringList &types)
{
    m_types = types;
    m_kinds.clear();
    for (int i = 0; i < int(std::size(TYPES)); i++)
        if (types.contains(QLatin1String(TYPES[i].name)))
            m_kinds.append(i);
    for (Fish &fish : m_fish)
        if (!m_kinds.contains(fish.type)) {
            fish.type = pick(&fish);
            measure(fish);
        }
    // One that was just chosen should not have to wait for the next to come in.
    for (int kind : std::as_const(m_kinds)) {
        const auto of = [&](int k) { return std::count_if(m_fish.cbegin(), m_fish.cend(), [&](const Fish &f) { return f.type == k; }); };
        if (of(kind))
            continue;
        for (Fish &fish : m_fish)
            if (of(fish.type) > 1) {
                fish.type = kind;
                measure(fish);
                break;
            }
    }
    look();
    emit changed();
}

void Pond::setCount(int count)
{
    m_count = std::clamp(count, 1, 20);
    if (!m_fish.isEmpty()) {
        while (m_fish.size() > m_count)
            m_fish.removeLast();
        while (m_fish.size() < m_count) {
            m_fish.append(Fish());
            enter(m_fish.last(), height() * (0.2 + m_random.bounded(0.7)));
        }
        look();
    }
    emit changed();
}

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
    for (int i = 0; i < m_count; i++) {
        m_fish.append(Fish());
        enter(m_fish.last(), height() * (i + 0.6) / m_count);
    }
    for (int i = 0; i < 20; i++)
        step(PACE);
}

// One of the chosen kinds, rather one that isn't there yet.
int Pond::pick(const Fish *besides)
{
    const QList<int> kinds = m_kinds.isEmpty() ? QList<int>{KOHAKU} : m_kinds;
    int kind = 0;
    for (int i = 0; i < 5; i++) {
        kind = kinds[m_random.bounded(int(kinds.size()))];
        if (std::none_of(m_fish.cbegin(), m_fish.cend(), [&](const Fish &f) { return &f != besides && f.type == kind; }))
            break;
    }
    return kind;
}

// Its length, and as much of the way behind it as that needs.
void Pond::measure(Fish &fish)
{
    fish.length = fish.natural * TYPES[fish.type].length * m_size;
    const int places = int(fish.length * (1.2 + VEIL * TYPES[fish.type].tail) / SPINE) + 2;
    if (fish.path.isEmpty())
        fish.path.append(fish.head);
    const QPointF back = fish.path.size() > 1 ? fish.path.last() - fish.path[fish.path.size() - 2] : -QPointF(std::sin(fish.heading), std::cos(fish.heading)) * SPINE;
    while (fish.path.size() < places)
        fish.path.append(fish.path.last() + back);
    fish.path.resize(places);
}

void Pond::enter(Fish &fish, double y)
{
    fish.seed = m_random.generate();
    fish.type = pick(&fish);
    fish.natural = 125 + m_random.bounded(80.0);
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
    measure(fish);
}

void Pond::touch(QPointF at)
{
    if (!running())
        return;
    if (m_rings)
        m_ripples = {{at, 0}}; // one at a time: see the tiles
    for (Fish &fish : m_fish) {
        if (!m_shy)
            break;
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
        const double pace = fish.speed * TYPES[fish.type].pace * m_speed, way = pace * push * hurry * seconds;
        fish.phase += seconds * std::min(15.0, 2.2 + 3.2 * push * hurry * pace / 40);
        fish.head += QPointF(std::sin(fish.heading), std::cos(fish.heading)) * way;
        while (length(fish.head - fish.path.first()) >= SPINE) {
            const QPointF from = fish.path.first(), to = fish.head - from;
            fish.path.prepend(from + to / length(to) * SPINE);
            fish.path.removeLast();
        }
        if (m_rings && m_random.bounded(1.0) < seconds / 14 && m_ripples.isEmpty() && fish.head.y() > 40 && fish.head.y() < height() - 40)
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
    const auto &type = TYPES[fish.type];
    const double whole = 1 + VEIL * type.tail;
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
    const double reach = fish.length * std::max(0.36, 0.33 * type.fins);
    box.adjust(-reach, -reach, reach, reach);
    if (!box.intersects(boundingRect()))
        return;

    const bool natural = m_colors == u"natural";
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
        if (off < girth(t) * type.girth)
            return BODY;
        if (beyond)
            return WATER;
        // The tail fin: opens behind the body, with a notch in the middle.
        if (t > 0.94 && off < 0.022 + (t - 0.94) * 0.55 && t < 1 + (0.12 + off * 1.6) * type.tail)
            return TAIL;
        // Two pairs of fins, wide and round like fans, swept back; the front ones beat slowly. They begin where the body ends.
        const double beat = 0.03 * std::sin(fish.phase * 0.5), out = off - 0.1 * (type.girth - 1);
        const double front = t - 0.25 - (out - 0.1) * (0.65 + beat), rear = t - 0.6 - (out - 0.07) * 1.0;
        if (out < 0.3 * type.fins + beat && front > 0 && front < 0.17 * type.fins - std::max(0.0, out - 0.22 * type.fins) * 1.3)
            return FIN;
        if (out < 0.17 * type.fins && rear > 0 && rear < 0.09 * type.fins)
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
            // The colors, in the fish's own coordinates: large patches along the back, with soft edges.
            const double across = md / std::max(0.02, girth(std::min(mt, 0.98)) * type.girth), side = std::abs(across);
            const auto patches = [&](int which, double size, double share) {
                const double at = mt * size + 0.35 * across * (chance(fish.seed, which, 9) - 0.5) + chance(fish.seed, which, 7);
                return chance(fish.seed, int(at + 10), which) < share;
            };
            const double grain = chance(fish.seed, int(mt * 23), int(across * 3 + 9));
            const bool disc = std::hypot((mt - 0.16) / 0.075, across / 0.75) < 1;
            int color = WHITE, fins = WHITE_DIM;
            switch (fish.type) {
            case KOHAKU: color = mt > 0.1 && mt < 0.92 && patches(1, 4.5, 0.6) ? RED : WHITE; break;
            case SANKE: color = mt > 0.2 && side < 0.8 && patches(2, 9, 0.25) ? BLACK : mt > 0.08 && patches(1, 4.5, 0.55) ? RED : WHITE; break;
            case SHOWA: color = patches(2, 7, 0.35) ? BLACK : patches(1, 4.5, 0.65) ? RED : WHITE; fins = tail ? RED_DIM : WHITE_DIM; break;
            case TANCHO: color = disc ? RED : WHITE; break;
            case OGON: color = GOLD; fins = GOLD_DIM; break;
            case ASAGI: color = mt < 0.16 ? WHITE : side > 0.6 ? RED : BLUE; fins = tail ? BLUE_DIM : RED_DIM; break;
            case BUTTERFLY: color = mt > 0.1 && patches(1, 4.5, 0.5) ? GOLD : WHITE; break;
            case GOLDFISH: color = side > 0.7 && mt > 0.3 ? GOLD : RED; fins = GOLD_DIM; break;
            case MINNOW: color = side < 0.35 ? BLUE : WHITE; break;
            }
            if (!natural) { // all in one color, but for the white spots
                const bool spot = fish.type == TANCHO ? disc : fish.type == MINNOW ? false : color == WHITE;
                color = spot ? int(WHITE) : color == BLACK ? int(OWN_DIM) : int(OWN_BRIGHT);
                fins = tail ? OWN_PLAIN : OWN_DIM;
            }
            const bool dark = color == BLACK || color == OWN_DIM;
            if (body * 2 < all) // fins: rays
                put(x, y, all > 5 ? (tail ? '|' : (md > 0) == (std::cos(fish.heading) > 0) ? '/' : '\\') : all > 3 ? ':' : weight.y() > 0 ? '.' : '\'', fins);
            else if (mt > 0.075 && mt < 0.115 && side > 0.45)
                put(x, y, 'o', color == WHITE && natural ? BLACK : WHITE); // eyes
            else if (all < 7) // the outline, by where the fish is in the character
                put(x, y, outline(weight), color == BLACK ? int(WHITE_DIM) : color == OWN_DIM ? int(OWN_PLAIN) : color);
            else if (dark)
                put(x, y, grain < 0.5 ? ':' : 'x', color);
            else if (color == BLUE)
                put(x, y, (x + y) % 2 ? 'x' : '+', color); // the net
            else if (color == WHITE)
                put(x, y, grain < 0.5 ? '%' : '&', color);
            else
                put(x, y, grain < 0.5 ? '#' : '@', color);
        }
    if (!type.barbels)
        return;
    // The barbels beside the mouth, which no goldfish has.
    const QPointF nose = spine.first(), back = spine[1] - nose, on = -back / std::max(0.01, length(back)), out(-on.y(), on.x());
    for (const int side : {-1, 1}) {
        const QPointF tip = nose + on * fish.length * 0.035 + out * side * fish.length * 0.055;
        const int x = int(std::floor(tip.x() / CELL_W)), y = int(std::floor(tip.y() / CELL_H));
        if (x >= 0 && y >= 0 && x < m_columns && y < m_rows && m_cells[y * m_columns + x].c == ' ')
            put(x, y, (out.x() * side > 0) == (on.y() > 0) ? '\\' : '/', !natural ? OWN_PLAIN : fish.type == OGON ? GOLD_DIM : WHITE_DIM);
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
    if (m_leaves) {
        drawLeaf({width() * 0.965, height() * 0.72}, 62, 2.6, true);
        drawLeaf({width() * 0.90, height() * 0.93}, 44, -1.9, false);
        drawLeaf({width() * 0.50, height() * 0.015}, 50, 1.2, false);
        drawLeaf({width() * 0.02, height() * 0.10}, 56, 0.4, false);
    }
    for (const QVariant &area : std::as_const(m_deep)) {
        const QRectF r = area.toRectF();
        for (int y = std::max(0, int(r.top() / CELL_H)); y < std::min(m_rows, int(std::ceil(r.bottom() / CELL_H))); y++)
            for (int x = std::max(0, int(r.left() / CELL_W)); x < std::min(m_columns, int(std::ceil(r.right() / CELL_W))); x++)
                m_cells[y * m_columns + x].level = PAINTS[m_cells[y * m_columns + x].level].deep;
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
        const auto &paint = PAINTS[level];
        const QColor own(m_colors), ink = paint.ink == PHOSPHOR || (paint.ink == OWN && !own.isValid()) ? m_ink
            : paint.ink == OWN ? own : QColor(INKS[m_ground.lightness() > 127][paint.ink]);
        font.setBold(paint.bold);
        p.setFont(font);
        p.setPen(Look::mix(m_ground, ink, paint.part));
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
