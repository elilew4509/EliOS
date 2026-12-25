// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QObject>
#include <QTimer>
#include <QVariantList>

// How busy the processor and the GPU are, measured only while somebody looks ("running"). Everything comes from files that any
// user may read. ELIOS_SYSROOT and ELIOS_POLL_MS as in device.h.
class Meters : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(double cpu READ cpu NOTIFY changed)              // 0 to 1, of all cores together
    Q_PROPERTY(QVariantList cores READ cores NOTIFY changed)    // the same for each
    Q_PROPERTY(QVariantList history READ history NOTIFY changed) // of "cpu", oldest first
    Q_PROPERTY(int cpuMhz READ cpuMhz NOTIFY changed)           // 0: unknown
    Q_PROPERTY(int cpuMaxMhz READ cpuMaxMhz NOTIFY changed)
    Q_PROPERTY(double memory READ memory NOTIFY changed)        // 0 to 1
    Q_PROPERTY(QString gpu READ gpu NOTIFY changed)             // "off": no driver uses it; "asleep"; "awake"
    Q_PROPERTY(double gpuAwake READ gpuAwake NOTIFY changed)    // the part of the time that it had power; -1: unknown
    Q_PROPERTY(int gpuMhz READ gpuMhz NOTIFY changed)
public:
    explicit Meters(QObject *parent = nullptr);
    bool running() const { return m_timer.isActive(); }
    void setRunning(bool on);
    double cpu() const { return m_cpu; }
    QVariantList cores() const { return m_cores; }
    QVariantList history() const { return m_history; }
    int cpuMhz() const { return m_cpuMhz; }
    int cpuMaxMhz() const { return m_cpuMaxMhz; }
    double memory() const { return m_memory; }
    QString gpu() const { return m_gpu; }
    double gpuAwake() const { return m_gpuAwake; }
    int gpuMhz() const { return m_gpuMhz; }

signals:
    void runningChanged();
    void changed();

private:
    struct Ticks { quint64 busy = 0, all = 0; };
    QString read(const QString &path) const;
    void measure();
    bool readCpu(); // false: nothing to compare with yet
    void readGpu();
    QString m_root, m_gpu = "off";
    QTimer m_timer;
    int m_interval;
    QList<Ticks> m_ticks; // all cores, then each
    double m_cpu = 0, m_memory = 0, m_gpuAwake = -1;
    QVariantList m_cores, m_history;
    int m_cpuMhz = 0, m_cpuMaxMhz = 0, m_gpuMhz = 0;
    qint64 m_gpuActive = -1, m_gpuSuspended = -1; // milliseconds
};
