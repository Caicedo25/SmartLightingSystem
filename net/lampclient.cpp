#include "lampclient.h"

#include <QJsonObject>
#include <QRandomGenerator>
#include <QTcpSocket>
#include <QTime>
#include <QTimer>

LampClient::LampClient(QObject *parent)
    : QObject(parent)
{
    m_socket = new QTcpSocket(this);
    connect(m_socket, &QTcpSocket::connected, this, &LampClient::onConnected);
    connect(m_socket, &QTcpSocket::disconnected, this, &LampClient::onDisconnected);
    connect(m_socket, &QTcpSocket::readyRead, this, &LampClient::onReadyRead);
    connect(m_socket, QOverload<QAbstractSocket::SocketError>::of(&QTcpSocket::error),
            this, &LampClient::onError);

    // 心跳：每 5 秒发一次 ping，15 秒收不到任何数据判定链路异常
    m_heartbeat = new QTimer(this);
    m_heartbeat->setInterval(5000);
    connect(m_heartbeat, &QTimer::timeout, this, &LampClient::onHeartbeat);

    // 命令应答超时检查：3 秒没有收到 ack 视为超时
    m_pendingTimer = new QTimer(this);
    m_pendingTimer->setInterval(1000);
    connect(m_pendingTimer, &QTimer::timeout, this, &LampClient::onPendingCheck);

    m_reconnectTimer = new QTimer(this);
    m_reconnectTimer->setSingleShot(true);
    connect(m_reconnectTimer, &QTimer::timeout, this, &LampClient::tryReconnect);
}

void LampClient::connectToNode(const QString &host, quint16 port)
{
    m_host = host;
    m_port = port;
    m_manualClose = false;
    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->abort();
    }
    m_lastError.clear();
    m_socket->connectToHost(host, port);
}

void LampClient::disconnectFromNode()
{
    m_manualClose = true;
    m_reconnectTimer->stop();
    m_heartbeat->stop();
    m_socket->disconnectFromHost();
    emit linkStateChanged(false, QStringLiteral("已手动断开"));
}

bool LampClient::isConnected() const
{
    return m_socket->state() == QAbstractSocket::ConnectedState;
}

void LampClient::onConnected()
{
    m_buffer.clear();
    m_pending.clear();
    m_heartbeat->start();
    m_pendingTimer->start();
    m_reconnectCount = 0;
    emit linkStateChanged(true, QStringLiteral("已连接 %1:%2").arg(m_host).arg(m_port));
}

void LampClient::onDisconnected()
{
    m_heartbeat->stop();
    m_pendingTimer->stop();
    m_pending.clear();
    m_buffer.clear();
    emit linkStateChanged(false, QStringLiteral("链路断开：%1")
                                    .arg(m_lastError.isEmpty()
                                             ? QStringLiteral("对端关闭")
                                             : m_lastError));
    scheduleReconnect();
}

void LampClient::onError()
{
    m_lastError = m_socket->errorString();
    if (m_socket->state() == QAbstractSocket::UnconnectedState) {
        emit linkStateChanged(false, QStringLiteral("连接失败：%1").arg(m_lastError));
        scheduleReconnect();
    }
}

void LampClient::scheduleReconnect()
{
    if (m_manualClose || m_reconnectTimer->isActive()) {
        return;
    }
    ++m_reconnectCount;
    // 退避重连：2s、4s、6s……最长 10s，避免断线后频繁冲击节点
    const int delay = qMin(2000 + (m_reconnectCount - 1) * 2000, 10000);
    m_reconnectTimer->start(delay);
    emit linkStateChanged(false, QStringLiteral("将在 %1 秒后重连（第 %2 次）")
                                    .arg(delay / 1000)
                                    .arg(m_reconnectCount));
}

void LampClient::tryReconnect()
{
    if (m_manualClose) {
        return;
    }
    m_socket->abort();
    m_socket->connectToHost(m_host, m_port);
}

void LampClient::onHeartbeat()
{
    if (!isConnected()) {
        return;
    }
    if (m_lastRx.isValid() && m_lastRx.secsTo(QDateTime::currentDateTime()) > 15) {
        // 连续多个心跳周期没有收到任何帧，主动断开交给重连逻辑处理
        m_lastError = QStringLiteral("心跳超时");
        m_socket->abort();
        return;
    }
    m_pingSeq = ++m_seq;
    m_pingSent = QDateTime::currentDateTime();
    sendRaw(proto::makePing(m_pingSeq));
}

void LampClient::onPendingCheck()
{
    const QDateTime now = QDateTime::currentDateTime();
    QVector<qint64> timeout;
    for (auto it = m_pending.constBegin(); it != m_pending.constEnd(); ++it) {
        if (it.value().sentAt.msecsTo(now) > 3000) {
            timeout.append(it.key());
        }
    }
    for (qint64 seq : timeout) {
        const int lampId = m_pending.value(seq).lampId;
        m_pending.remove(seq);
        emit commandTimeout(seq, lampId);
    }
}

qint64 LampClient::sendCommand(int lampId, const QString &action, int brightness,
                               const QString &source)
{
    if (!isConnected()) {
        return -1;
    }
    const qint64 seq = ++m_seq;
    Pending pending;
    pending.lampId = lampId;
    pending.sentAt = QDateTime::currentDateTime();
    m_pending.insert(seq, pending);
    sendRaw(proto::makeCommand(seq, lampId, action, brightness, source));
    return seq;
}

qint64 LampClient::sendSync(const QVector<proto::LampState> &lamps)
{
    if (!isConnected()) {
        return -1;
    }
    const qint64 seq = ++m_seq;
    Pending pending;
    pending.lampId = 0;
    pending.sentAt = QDateTime::currentDateTime();
    m_pending.insert(seq, pending);
    sendRaw(proto::makeSyncCommand(seq, lamps));
    return seq;
}

bool LampClient::sendRaw(const QJsonObject &object)
{
    if (!isConnected()) {
        return false;
    }
    const QByteArray data = proto::pack(object);
    m_socket->write(data);
    m_socket->flush();
    ++m_txCount;
    logFrame(proto::Down, object);
    return true;
}

void LampClient::logFrame(proto::Direction dir, const QJsonObject &object)
{
    proto::FrameRecord record;
    record.time = QTime::currentTime().toString("HH:mm:ss.zzz");
    record.dir = dir;
    record.type = object.value(QStringLiteral("type")).toString();
    record.summary = proto::summarize(object);
    record.raw = QString::fromUtf8(proto::pack(object)).trimmed();
    emit frameLogged(record);
}

void LampClient::onReadyRead()
{
    m_buffer.append(m_socket->readAll());
    int index = m_buffer.indexOf('\n');
    while (index >= 0) {
        const QByteArray line = m_buffer.left(index);
        m_buffer.remove(0, index + 1);
        if (!line.trimmed().isEmpty()) {
            QJsonObject object;
            QString error;
            if (!proto::unpack(line, &object, &error)) {
                m_lastError = QStringLiteral("非法帧：%1").arg(error);
                emit linkStateChanged(isConnected(), m_lastError);
            } else {
                ++m_rxCount;
                m_lastRx = QDateTime::currentDateTime();
                logFrame(proto::Up, object);
                handleFrame(object);
            }
        }
        index = m_buffer.indexOf('\n');
    }
}

void LampClient::handleFrame(const QJsonObject &object)
{
    const QString type = object.value(QStringLiteral("type")).toString();

    if (type == QStringLiteral("hello")) {
        m_nodeId = object.value(QStringLiteral("node")).toString();
        m_firmware = object.value(QStringLiteral("fw")).toString();
        emit nodeIdentified(m_nodeId, m_firmware);
        // 收到设备注册后回送握手应答，完成连接建立
        sendRaw(proto::makeWelcome(QStringLiteral("smartlighting-desktop"), 1));
        return;
    }

    if (type == QStringLiteral("telemetry")) {
        emit telemetryReceived(object.value(QStringLiteral("zone")).toInt(),
                              object.value(QStringLiteral("lux")).toDouble(),
                              object.value(QStringLiteral("occ")).toInt() == 1);
        return;
    }

    if (type == QStringLiteral("state")) {
        emit stateReceived(proto::readLampArray(object));
        return;
    }

    if (type == QStringLiteral("ack")) {
        const qint64 seq = object.value(QStringLiteral("seq")).toString().toLongLong();
        const int lampId = object.value(QStringLiteral("id")).toInt();
        const bool ok = object.value(QStringLiteral("result")).toString() == QStringLiteral("ok");
        m_pending.remove(seq);
        emit commandAcked(seq, lampId, ok,
                          object.value(QStringLiteral("bri")).toInt(),
                          object.value(QStringLiteral("code")).toString());
        return;
    }

    if (type == QStringLiteral("event")) {
        emit eventReceived(object.value(QStringLiteral("level")).toString(),
                           object.value(QStringLiteral("id")).toInt(),
                           object.value(QStringLiteral("code")).toString(),
                           object.value(QStringLiteral("msg")).toString());
        return;
    }

    if (type == QStringLiteral("pong")) {
        if (m_pingSent.isValid()) {
            m_rttMs = int(m_pingSent.msecsTo(QDateTime::currentDateTime()));
        }
        return;
    }
}