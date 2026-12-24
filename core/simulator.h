#ifndef SIMULATOR_H
#define SIMULATOR_H

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QVector>

class QTimer;

// 传感器模拟 + 自动控制 + 能耗统计引擎
class Simulator : public QObject
{
    Q_OBJECT
public:
    explicit Simulator(QObject *parent = nullptr);

    void start();
    void stop();

    double zoneLux(int zoneId) const;
    bool zoneOccupied(int zoneId) const;

    double currentPowerW() const { return m_currentPowerW; }
    double todayEnergyKwh() const { return m_todayEnergy; }
    double todayBaselineKwh() const { return m_todayBaseline; }
    double savingRate() const;
    int onlineCount() const { return m_onlineCount; }
    int onCount() const { return m_onCount; }
    int lampCount() const { return m_lampCount; }
    double todayZoneEnergy(int zoneId) const { return m_zoneEnergy.value(zoneId, 0.0); }

    // 手动控制（写入 database，mode 置为 manual）
    void setLampManual(int lampId, bool on, int brightness);
    void setZoneManual(int zoneId, bool on);
    void setZoneBrightness(int zoneId, int brightness);
    void setZoneAuto(int zoneId);
    void setLampAuto(int lampId);
    void simulateFault(int lampId);

signals:
    void tick();
    void dataChanged();
    void alarmRaised(const QString &message);

private slots:
    void onTick();

private:
    struct ZoneState {
        double lux = 300.0;
        bool occupied = false;
    };

    void loadTodayEnergy();
    void syncZones();
    void updateEnvironment();
    void applyControl();
    void accumulateEnergy(double seconds);
    void flushEnergy();
    void triggerRandomFault();

    QTimer *m_timer = nullptr;
    QHash<int, ZoneState> m_zones;
    QHash<int, QDateTime> m_lastOccupied;
    QHash<int, int> m_lastBrightness;
    QHash<int, double> m_zoneEnergy;
    QHash<int, double> m_zoneBaseline;

    QDate m_energyDay;
    double m_currentPowerW = 0.0;
    double m_todayEnergy = 0.0;
    double m_todayBaseline = 0.0;
    int m_onlineCount = 0;
    int m_onCount = 0;
    int m_lampCount = 0;
    int m_tickCount = 0;
    bool m_demoMode = false;
};

#endif // SIMULATOR_H