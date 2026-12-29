#ifndef LAMPCLIENT_H
#define LAMPCLIENT_H

#include "../net/protocol.h"

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QVector>

class QTcpSocket;
class QTimer;

// Qt 端灯具节点客户端：
// 负责建立/重建 TCP 连接、按行拆帧、区分报文类型、维护心跳与命令应答超时。
// 上层（Simulator）只消费解析后的信号，不直接处理字节流。
class LampClient : public QObject
{
    Q_OBJECT
public:
    explicit LampClient(QObject *parent = nullptr);

    void connectToNode(const QString &host, quint16 port);
    void disconnectFromNode();

    bool isConnected() const;
    qint64 sendCommand(int lampId, const QString &action, int brightness,
                       const QString &source);
    qint64 sendSync(const QVector<proto::LampState> &lamps);
    bool sendRaw(const QJsonObject &object);

    QString host() const { return m_host; }
    quint16 port() const { return m_port; }
    QString nodeId() const { return m_nodeId; }
    QString firmware() const { return m_firmware; }
    QString lastError() const { return m_lastError; }
    int rttMs() const { return m_rttMs; }
    int rxCount() const { return m_rxCount; }
    int txCount() const { return m_txCount; }
    int reconnectCount() const { return m_reconnectCount; }
    int pendingCount() const { return m_pending.size(); }
    QDateTime lastRxTime() const { return m_lastRx; }

signals:
    void linkStateChanged(bool connected, const QString &detail);
    void nodeIdentified(const QString &nodeId, const QString &firmware);
    void telemetryReceived(int zoneId, double lux, bool occupied);
    void stateReceived(const QVector<proto::LampState> &lamps);
    void commandAcked(qint64 seq, int lampId, bool ok, int brightness, const QString &code);
    void commandTimeout(qint64 seq, int lampId);
    void eventReceived(const QString &level, int lampId, const QString &code,
                       const QString &message);
    void frameLogged(const proto::FrameRecord &record);

private slots:
    void onConnected();
    void onDisconnected();
    void onReadyRead();
    void onError();
    void onHeartbeat();
    void onPendingCheck();
    void tryReconnect();

private:
    void scheduleReconnect();
    void handleFrame(const QJsonObject &object);
    void logFrame(proto::Direction dir, const QJsonObject &object);

    QTcpSocket *m_socket = nullptr;
    QTimer *m_heartbeat = nullptr;
    QTimer *m_pendingTimer = nullptr;
    QTimer *m_reconnectTimer = nullptr;

    QString m_host = QStringLiteral("127.0.0.1");
    quint16 m_port = 17603;
    QString m_nodeId;
    QString m_firmware;
    QString m_lastError;
    QByteArray m_buffer;

    qint64 m_seq = 0;
    qint64 m_pingSeq = 0;
    QDateTime m_pingSent;
    QDateTime m_lastRx;
    int m_rttMs = 0;
    int m_rxCount = 0;
    int m_txCount = 0;
    int m_reconnectCount = 0;
    bool m_manualClose = false;

    struct Pending {
        int lampId = 0;
        QDateTime sentAt;
    };
    QHash<qint64, Pending> m_pending;
};

#endif // LAMPCLIENT_H