// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QColor>
#include <QImage>
#include <QQuickItem>
#include <QRandomGenerator>
#include <QTimer>

// A pond seen from above, in characters: fish swim down it, for the lock screen. The fish are shapes that are looked at
// through a grid of characters eight times a second. The grid is cut into tiles, and only tiles with changed characters are
// drawn again; those without any are empty items. So the cost is that of the few fish and not that of the screen.
class Pond : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY changed)
    Q_PROPERTY(QColor ink MEMBER m_ink WRITE setInk NOTIFY changed)
    Q_PROPERTY(QColor ground MEMBER m_ground WRITE setGround NOTIFY changed)
    Q_PROPERTY(QVariantList deep MEMBER m_deep WRITE setDeep NOTIFY changed) // rectangles with something to read above them: the fish are faint there
public:
    static constexpr int CELL_W = 6, CELL_H = 12;    // points; the size of the 12-point font
    struct Cell {
        char c = ' ';
        quint8 level = 0;
        bool operator==(const Cell &) const = default;
    };

    explicit Pond(QQuickItem *parent = nullptr);
    bool running() const { return m_timer.isActive(); }
    void setRunning(bool on);
    void setInk(const QColor &c);
    void setGround(const QColor &c);
    void setDeep(const QVariantList &areas);
    Q_INVOKABLE void touch(QPointF at); // a finger in the water: a ripple, and the fish dart away
    void paintTile(QPainter *painter, int column, int row);

signals:
    void changed();

protected:
    void geometryChange(const QRectF &now, const QRectF &before) override;

private:
    struct Fish {
        QList<QPointF> path; // where the head was, newest first, a step apart
        QPointF head;
        double heading = 0;  // from straight down, in radians
        double length = 0, speed = 0, phase = 0, wander = 0;
        double fright = 0, flight = 0; // how much, 1 to 0, and where to
        quint32 seed = 0;
    };
    struct Ripple {
        QPointF at;
        double age = 0;
    };
    void fill();
    void enter(Fish &fish, double y);
    void step(double seconds);
    void look();
    void drawFish(const Fish &fish);
    void drawLeaf(QPointF at, double radius, double notch, bool flower);
    void put(int x, int y, char c, int level);
    const QImage &glyph(char c, int level, qreal ratio);

    QTimer m_timer;
    QRandomGenerator m_random;
    QColor m_ink = Qt::white, m_ground = Qt::black;
    QVariantList m_deep;
    QList<Fish> m_fish;
    QList<Ripple> m_ripples;
    int m_columns = 0, m_rows = 0;
    int m_tileW = 12, m_tileH = 5; // cells
    QList<Cell> m_cells, m_shown;
    QList<QQuickItem *> m_tiles;
    QHash<int, QImage> m_glyphs;
};
