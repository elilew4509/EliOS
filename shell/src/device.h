// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QObject>
#include <QTimer>
#include <QVariantMap>

// Battery, backlight, rotation and system facts, read straight from sysfs and procfs. ELIOS_SYSROOT puts
// another directory in front of /sys and /proc, for tests.
class Device : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool hasBattery READ hasBattery NOTIFY batteryChanged)
    Q_PROPERTY(int battery READ battery NOTIFY batteryChanged)
    Q_PROPERTY(bool charging READ charging NOTIFY batteryChanged)
    Q_PROPERTY(QVariantMap batteryDetails READ batteryDetails NOTIFY batteryChanged)
    Q_PROPERTY(bool hasBacklight READ hasBacklight CONSTANT)
    Q_PROPERTY(bool hasRotationSensor READ hasRotationSensor CONSTANT)
    Q_PROPERTY(bool watchRotation READ watchRotation WRITE setWatchRotation NOTIFY watchRotationChanged)
    Q_PROPERTY(QString orientation READ orientation NOTIFY orientationChanged)
public:
    explicit Device(QObject *parent = nullptr);
    bool hasBattery() const { return !m_batteryPath.isEmpty(); }
    int battery() const { return m_battery; }
    bool charging() const { return m_charging; }
    QVariantMap batteryDetails() const { return m_details; }
    bool hasBacklight() const { return !m_backlightPath.isEmpty(); }
    bool hasRotationSensor() const { return !m_accelPath.isEmpty(); }
    bool watchRotation() const { return m_rotationTimer.isActive(); }
    void setWatchRotation(bool on);
    QString orientation() const { return m_orientation; } // an output transform: normal, 90, 180, 270

    Q_INVOKABLE void setBrightness(double level); // 0 to 1; 0 is dim, not dark
    Q_INVOKABLE void setScreen(bool on);
    Q_INVOKABLE QVariantMap facts() const;        // for "About" and the system monitor
    Q_INVOKABLE QVariantList processes();         // largest first; "cpu" in percent of all cores together
    Q_INVOKABLE bool endProcess(int pid);
    Q_INVOKABLE bool power(const QString &what);  // suspend, restart (EliOS again), reboot (iOS), poweroff
    static QString transformFor(double x, double y, const QString &current);

signals:
    void batteryChanged();
    void watchRotationChanged();
    void orientationChanged();
    void noRestart(const QString &why); // everything goes on

private:
    QString read(const QString &path) const;
    void readBattery();
    void readRotation();
    QString m_root, m_batteryPath, m_backlightPath, m_accelPath, m_orientation, m_candidate;
    int m_battery = -1;
    bool m_charging = false;
    QVariantMap m_details;
    QTimer m_batteryTimer, m_rotationTimer;
    QHash<int, quint64> m_cpu;
    quint64 m_cpuTotal = 0;
};
