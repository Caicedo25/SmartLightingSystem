#ifndef LAMPNODESERVER_H
#define LAMPNODESERVER_H

#include "../net/protocol.h"

#include <QHash>
#include <QObject>
#include <QVector>

class QTcpServer;
class QTcpSocket;
class QTimer;

// 模拟灯具节点（等效于一块 ESP32 灯控板）：
// 监听本机 TCP 端口，负责生成光照/人体感应数据、维护每盏灯的开关与亮度，
// 接收 Qt 端下发的命令并回送应答，故障时主动上报事件。
// Qt 端只通过该节点的报文获取设备状态，界面不再自行生成随机数值。
class LampNodeServer : public QObject
{
    Q_OBJECT
public:
    explicit LampNodeServer(QObject *parent = nullptr);
    ~LampNodeServer() override;

    bool start(quint16 port);
    void stop();
    quint16 port() const { return m_port; }
    QString nodeId() const { return m_nodeId; }

    // 与数据库台账对齐：新增/删除灯具后由 Qt 端下发同步命令
    void syncLamps(const QVector<proto::LampState> &lamps);
    int lampCount() const { return m_lamps.size(); }

signals:
    void frameLogged(const proto::FrameRecord &record);
    void nodeLog(const QString &text);

private slots:
    void onNewConnection();
    void onReadyRead();
    void onDisconnected();
    void onTick();

private:
    void handleCommand(const QJsonObject &object);
    void handleSync(const QJsonObject &object);
    void sendObject(QTcpSocket *socket, const QJsonObject &object);
    void broadcast(const QJsonObject &object);
    void logFrame(proto::Direction dir, const QJsonObject &object);
    void updateEnvironment();
    void triggerRandomFault();

    QTcpServer *m_server = nullptr;
    QTimer *m_timer = nullptr;
    quint16 m_port = 0;
    QString m_nodeId = QStringLiteral("NODE-LGT-01");
    QString m_firmware = QStringLiteral("sl-node-1.0.3");
    QVector<QTcpSocket *> m_clients;
    QHash<QTcpSocket *, QByteArray> m_buffers;   // 半包缓存
    QHash<int, proto::LampState> m_lamps;
    QHash<int, double> m_zoneLux;
    QHash<int, bool> m_zoneOccupied;
    QHash<int, int> m_zoneStaySec;    // 本次驻留剩余秒数，模拟人停留一段时间
    QHash<int, int> m_zoneCooldown;   // 无人后的冷却秒数，避免状态每秒抖动
    int m_tickCount = 0;
    bool m_demoMode = false;
};

#endif // LAMPNODESERVER_H