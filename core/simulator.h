#ifndef SIMULATOR_H
#define SIMULATOR_H

#include "../net/protocol.h"

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QVector>

class QTimer;
class LampClient;
class LampNodeServer;

// 控制引擎：环境数据全部来自灯具节点的遥测上报，
// 策略计算结果经 TCP 命令下发，灯具状态以节点回传的状态帧为准落库。
class Simulator : public QObject
{
    Q_OBJECT
public:
    explicit Simulator(QObject *parent = nullptr);

    void start();
    void stop();

    LampClient *client() const { return m_client; }
    LampNodeServer *node() const { return m_node; }
    bool linkOnline() const;
    QDateTime lastTelemetryTime() const { return m_lastTelemetry; }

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

    // 手动控制：写入手动模式后通过命令下发，界面状态等节点应答后回填
    void setLampManual(int lampId, bool on, int brightness);
    void setZoneManual(int zoneId, bool on);
    void setZoneBrightness(int zoneId, int brightness);
    void setZoneAuto(int zoneId);
    void setLampAuto(int lampId);

    // 故障注入与恢复都走节点命令，节点处理后再上报事件
    void simulateFault(int lampId);
    void repairLamp(int lampId);

    // 灯具台账变化后通知节点同步挂载列表
    void syncDevices();

signals:
    void tick();
    void dataChanged();
    void alarmRaised(const QString &message);
    void frameLogged(const proto::FrameRecord &record);
    void linkStateChanged(bool connected, const QString &detail);
    void commandRejected(int lampId, const QString &code);

private slots:
    void onTick();
    void onTelemetry(int zoneId, double lux, bool occupied);
    void onStates(const QVector<proto::LampState> &lamps);
    void onLinkChanged(bool connected, const QString &detail);
    void onEvent(const QString &level, int lampId, const QString &code,
                 const QString &message);
    void onCommandAcked(qint64 seq, int lampId, bool ok, int brightness,
                        const QString &code);

private:
    struct ZoneState {
        double lux = 300.0;
        bool occupied = false;
    };

    void loadTodayEnergy();
    void syncZones();
    void applyControl();
    void accumulateEnergy(double seconds);
    void flushEnergy();
    void applyZoneCommand(int zoneId, bool on, int brightness);

    LampClient *m_client = nullptr;
    LampNodeServer *m_node = nullptr;
    QTimer *m_timer = nullptr;

    QHash<int, ZoneState> m_zones;
    QHash<int, proto::LampState> m_reported;   // 节点上报的灯具状态
    QHash<int, int> m_lastCommand;             // 最近一次下发的亮度，避免重复下发
    QHash<int, QDateTime> m_lastOccupied;
    QHash<int, int> m_lastBrightness;
    QSet<int> m_luxLatch;   // 正在补光的区域，用于光感回滞，避免临界值反复开关灯
    QHash<int, double> m_zoneEnergy;
    QHash<int, double> m_zoneBaseline;

    QString m_deviceSignature;   // 灯具台账指纹，变化时才同步给节点
    QDateTime m_lastTelemetry;
    QDate m_energyDay;
    double m_currentPowerW = 0.0;
    double m_todayEnergy = 0.0;
    double m_todayBaseline = 0.0;
    int m_onlineCount = 0;
    int m_onCount = 0;
    int m_lampCount = 0;
    int m_tickCount = 0;
    int m_ackOkCount = 0;
    int m_ackErrCount = 0;
    bool m_demoMode = false;
};

#endif // SIMULATOR_H