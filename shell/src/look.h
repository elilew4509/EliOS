// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QColor>
#include <QHash>
#include <QString>

// The colours of ui/Theme.qml for programs that aren't drawn with it: the terminal and apps from elsewhere.
// tests/test_shell.py holds the two against each other.
struct Look {
    QColor ground, ink;
    Look(const QString &phosphor, bool dark)
    {
        static const QHash<QString, QColor> glows{{"amber", "#ffb02e"}, {"white", "#e9efe6"}, {"ice", "#7cd8ff"}, {"violet", "#b9a0ff"}, {"rose", "#ff8cc6"}, {"lime", "#d8ff3e"}};
        const QColor own = phosphor.size() == 7 && phosphor.startsWith('#') ? QColor(phosphor) : QColor(); // the user's own
        const QColor glow = own.isValid() ? own : glows.value(phosphor, "#4dff88");
        ground = dark ? mix(Qt::black, glow, 0.035) : mix(Qt::white, glow, 0.3);
        ink = dark ? glow : mix(glow, Qt::black, 0.86);
    }
    QColor at(double part) const { return mix(ground, ink, part); }
    static QColor mix(const QColor &a, const QColor &b, double part)
    {
        const auto m = [part](double x, double y) { return float(x + (y - x) * part); };
        return QColor::fromRgbF(m(a.redF(), b.redF()), m(a.greenF(), b.greenF()), m(a.blueF(), b.blueF()));
    }
};
