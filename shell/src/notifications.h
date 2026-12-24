// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QDBusContext>
#include <QObject>
#include <QVariantList>

// The desktop notification service (org.freedesktop.Notifications).
class Notifications : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Notifications")
    Q_PROPERTY(QVariantList list READ list NOTIFY changed) // newest first
public:
    explicit Notifications(QObject *parent = nullptr);
    QVariantList list() const { return m_list; }
    Q_INVOKABLE void dismiss(uint id);
    Q_INVOKABLE void dismissAll();
    Q_INVOKABLE void invoke(uint id, const QString &action = "default");

public slots:
    Q_SCRIPTABLE uint Notify(const QString &app, uint replaces, const QString &icon, const QString &summary,
                             const QString &body, const QStringList &actions, const QVariantMap &hints, int timeout);
    Q_SCRIPTABLE void CloseNotification(uint id);
    Q_SCRIPTABLE QStringList GetCapabilities() const { return {"body", "actions", "persistence"}; }
    Q_SCRIPTABLE QString GetServerInformation(QString &vendor, QString &version, QString &spec) const;

signals:
    Q_SCRIPTABLE void NotificationClosed(uint id, uint reason);
    Q_SCRIPTABLE void ActionInvoked(uint id, const QString &action);
    void changed();
    void closed(uint id);
    void arrived(const QVariantMap &notification);

private:
    void close(uint id, uint reason);
    QVariantList m_list;
    uint m_next = 0;
};
