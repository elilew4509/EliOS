// SPDX-License-Identifier: GPL-2.0-or-later
#include "notifications.h"
#include <QDBusConnection>
#include <QDateTime>

static constexpr int KEEP = 50;

Notifications::Notifications(QObject *parent) : QObject(parent)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.registerObject("/org/freedesktop/Notifications", this,
                       QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportScriptableSignals);
    if (!bus.registerService("org.freedesktop.Notifications"))
        qWarning("elios: another notification service is running, or there is no session bus");
}

QString Notifications::GetServerInformation(QString &vendor, QString &version, QString &spec) const
{
    vendor = "EliOS";
    version = ELIOS_VERSION;
    spec = "1.2";
    return "elios-shell";
}

uint Notifications::Notify(const QString &app, uint replaces, const QString &icon, const QString &summary,
                           const QString &body, const QStringList &actions, const QVariantMap &hints, int)
{
    qsizetype at = -1;
    for (qsizetype i = 0; i < m_list.size(); i++)
        if (replaces && m_list[i].toMap()["id"].toUInt() == replaces)
            at = i;
    const uint id = at >= 0 ? replaces : ++m_next;
    QVariantList buttons;
    bool hasDefault = false;
    for (qsizetype i = 0; i + 1 < actions.size(); i += 2) {
        if (actions[i] == "default")
            hasDefault = true;
        else
            buttons << QVariantMap{{"id", actions[i]}, {"label", actions[i + 1].left(40)}};
    }
    // Apps are not trusted with the shell's memory: long texts are cut.
    const QVariantMap n{{"id", id}, {"app", app.left(80)}, {"icon", icon.left(200)}, {"summary", summary.left(200)},
        {"body", body.left(1000)}, {"actions", buttons.first(std::min<qsizetype>(3, buttons.size()))},
        {"hasDefault", hasDefault}, {"urgency", hints.value("urgency", 1).toInt()},
        {"desktop", hints.value("desktop-entry").toString().left(200)}, {"time", QDateTime::currentDateTime()}};
    if (at >= 0)
        m_list.removeAt(at);
    if (!hints.value("transient").toBool())
        m_list.prepend(n);
    while (m_list.size() > KEEP)
        close(m_list.last().toMap()["id"].toUInt(), 1);
    emit changed();
    emit arrived(n);
    return id;
}

void Notifications::close(uint id, uint reason)
{
    for (qsizetype i = 0; i < m_list.size(); i++) {
        if (m_list[i].toMap()["id"].toUInt() == id) {
            m_list.removeAt(i);
            emit NotificationClosed(id, reason);
            emit closed(id);
            emit changed();
            return;
        }
    }
}

void Notifications::CloseNotification(uint id) { close(id, 3); }
void Notifications::dismiss(uint id) { close(id, 2); }

void Notifications::dismissAll()
{
    while (!m_list.isEmpty())
        close(m_list.first().toMap()["id"].toUInt(), 2);
}

void Notifications::invoke(uint id, const QString &action)
{
    emit ActionInvoked(id, action);
    close(id, 2);
}
