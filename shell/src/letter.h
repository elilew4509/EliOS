// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QList>
#include <QLocale>
#include <QTimeZone>

// Is paper here 8.5 by 11 inches? Else it is A4. The time zone tells: the language is the same everywhere.
inline bool letterPaper()
{
    static const QList<QLocale::Territory> letters{QLocale::UnitedStates, QLocale::Canada, QLocale::Mexico, QLocale::Philippines, QLocale::Chile, QLocale::Colombia, QLocale::Venezuela};
    return letters.contains(QTimeZone::systemTimeZone().territory());
}
