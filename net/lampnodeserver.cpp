#include "lampnodeserver.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QSet>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTime>
#include <QTimer>
#include <QtMath>

static const double kPi = 3.14159265358979323846;

LampNodeServer::LampNodeServer(QObject *parent)
    : QObject(parent)
{
    // --capture 截图模式下也要有稳定的人员分布，否则截图会出现整层无人
    m_demoMode = qEnvironmentVariableIsSet("SMARTLIGHT_DEMO")
                 || QCoreApplication::arguments().contains(QStringLiteral("--capture"));
    m_server = new QTcpServer(this);
    connect(m_server, &QTcpServer::newConnection, this, &LampNodeServer::onNewConnection);

    m_timer = new QTimer(this);
    m_timer->setInterval(1000);
    connect(m_timer, &QTimer::timeout, this, &LampNodeServer::onTick);
}

LampNodeServer::~LampNodeServer()
{
    stop();
}

bool LampNodeServer::start(quint16 port)
{
    if (m_server->isListening()) {
        return true;
    }
    if (!m_server->listen(QHostAddress::LocalHost, port)) {
        emit nodeLog(QStringLiteral("节点监听 %1 失败：%2")
                         .arg(port)
                         .arg(m_server->errorString()));
        return false;
    }
    m_port = m_server->serverPort();
    m_timer->start();
    emit nodeLog(QStringLiteral("模拟灯具节点 %1 已启动，监听 127.0.0.1:%2")
                     .arg(m_nodeId)
                     .arg(m_port));
    return true;
}

void LampNodeServer::stop()
{
    m_timer->stop();
    for (QTcpSocket *socket : m_clients) {
        socket->disconnect(this);
        socket->abort();
        socket->deleteLater();
    }
    m_clients.clear();
    if (m_server->isListening()) {
        m_server->close();
    }
}

void LampNodeServer::syncLamps(const QVector<proto::LampState> &lamps)
{
    QSet<int> alive;
    for (const proto::LampState &incoming : lamps) {
        alive.insert(incoming.id);
        if (m_lamps.contains(incoming.id)) {
            // 台账只同步挂载关系与可调光能力，运行状态仍由节点自己维护
            m_lamps[incoming.id].zoneId = incoming.zoneId;
            m_lamps[incoming.id].dimmable = incoming.dimmable;
        } else {
            proto::LampState fresh = incoming;
            fresh.on = false;
            fresh.brightness = 0;
            fresh.online = true;
            m_lamps.insert(fresh.id, fresh);
        }
    }
    for (auto it = m_lamps.begin(); it != m_lamps.end();) {
        if (alive.contains(it.key())) {
            ++it;
        } else {
            it = m_lamps.erase(it);
        }
    }
}

void LampNodeServer::onNewConnection()
{
    while (m_server->hasPendingConnections()) {
        QTcpSocket *socket = m_server->nextPendingConnection();
        m_clients.append(socket);
        connect(socket, &QTcpSocket::readyRead, this, &LampNodeServer::onReadyRead);
        connect(socket, &QTcpSocket::disconnected, this, &LampNodeServer::onDisconnected);
        emit nodeLog(QStringLiteral("Qt 端已连接：%1:%2")
                         .arg(socket->peerAddress().toString())
                         .arg(socket->peerPort()));

        // 连接建立后先上报设备信息，完成设备识别
        QTimer::singleShot(80, this, [this, socket]() {
            if (!m_clients.contains(socket)) {
                return;
            }
            QVector<proto::LampState> lamps = m_lamps.values().toVector();
            sendObject(socket, proto::makeHello(m_nodeId, m_firmware, lamps));
        });
    }
}

void LampNodeServer::onDisconnected()
{
    QTcpSocket *socket = qobject_cast<QTcpSocket *>(sender());
    if (!socket) {
        return;
    }
    m_clients.removeAll(socket);
    socket->deleteLater();
    emit nodeLog(QStringLiteral("Qt 端连接已断开"));
}

void LampNodeServer::sendObject(QTcpSocket *socket, const QJsonObject &object)
{
    if (!socket || socket->state() != QAbstractSocket::ConnectedState) {
        return;
    }
    socket->write(proto::pack(object));
    socket->flush();
    logFrame(proto::Up, object);
}

void LampNodeServer::broadcast(const QJsonObject &object)
{
    for (QTcpSocket *socket : m_clients) {
        sendObject(socket, object);
    }
}

void LampNodeServer::logFrame(proto::Direction dir, const QJsonObject &object)
{
    proto::FrameRecord record;
    record.time = QTime::currentTime().toString("HH:mm:ss.zzz");
    record.dir = dir;
    record.type = object.value(QStringLiteral("type")).toString();
    record.summary = proto::summarize(object);
    record.raw = QString::fromUtf8(proto::pack(object)).trimmed();
    emit frameLogged(record);
}

void LampNodeServer::onReadyRead()
{
    QTcpSocket *socket = qobject_cast<QTcpSocket *>(sender());
    if (!socket) {
        return;
    }
    // 一行一帧，可能出现半包，按 '\n' 切分后剩余字节留在缓冲里等下一批数据
    QByteArray &pending = m_buffers[socket];
    pending.append(socket->readAll());

    int index = pending.indexOf('\n');
    while (index >= 0) {
        const QByteArray line = pending.left(index);
        pending.remove(0, index + 1);
        if (!line.trimmed().isEmpty()) {
            QJsonObject object;
            QString error;
            if (!proto::unpack(line, &object, &error)) {
                emit nodeLog(QStringLiteral("收到非法帧：%1").arg(error));
            } else {
                logFrame(proto::Down, object);
                const QString type = object.value(QStringLiteral("type")).toString();
                if (type == QStringLiteral("cmd")) {
                    handleCommand(object);
                } else if (type == QStringLiteral("ping")) {
                    sendObject(socket, proto::makePong(
                                           object.value(QStringLiteral("seq")).toString().toLongLong()));
                }
            }
        }
        index = pending.indexOf('\n');
    }
    if (socket->state() != QAbstractSocket::ConnectedState) {
        m_buffers.remove(socket);
    }
}

void LampNodeServer::handleSync(const QJsonObject &object)
{
    QVector<proto::LampState> lamps = proto::readLampArray(object);
    syncLamps(lamps);
    emit nodeLog(QStringLiteral("台账同步完成，当前挂载 %1 盏灯").arg(m_lamps.size()));
}

void LampNodeServer::handleCommand(const QJsonObject &object)
{
    QTcpSocket *socket = qobject_cast<QTcpSocket *>(sender());
    const qint64 seq = object.value(QStringLiteral("seq")).toString().toLongLong();
    const QString action = object.value(QStringLiteral("action")).toString();
    const int lampId = object.value(QStringLiteral("id")).toInt();

    if (action == QStringLiteral("sync")) {
        handleSync(object);
        proto::LampState empty;
        QTimer::singleShot(20, this, [this, socket, seq, empty]() {
            sendObject(socket, proto::makeAck(seq, 0, true, empty, QStringLiteral("SYNCED")));
        });
        return;
    }

    if (action == QStringLiteral("reboot")) {
        // 模拟节点重启：先应答，再断开连接，由 Qt 端触发断线重连
        proto::LampState empty;
        sendObject(socket, proto::makeAck(seq, 0, true, empty, QStringLiteral("REBOOT")));
        QTimer::singleShot(150, socket, [socket]() { socket->disconnectFromHost(); });
        emit nodeLog(QStringLiteral("节点重启命令已执行，主动断开链路供重连验证"));
        return;
    }

    if (!m_lamps.contains(lampId)) {
        proto::LampState empty;
        QTimer::singleShot(20, this, [this, socket, seq, lampId, empty]() {
            sendObject(socket, proto::makeAck(seq, lampId, false, empty,
                                              QStringLiteral("UNKNOWN_LAMP")));
        });
        emit nodeLog(QStringLiteral("未知灯具 #%1，命令被拒绝").arg(lampId));
        return;
    }

    proto::LampState &lamp = m_lamps[lampId];

    if (action == QStringLiteral("inject_fault")) {
        lamp.online = false;
        lamp.on = false;
        lamp.brightness = 0;
        const proto::LampState snapshot = lamp;
        // 命令处理有 30~90ms 的处理时延，应答异步返回，贴近真实设备
        const int latency = 30 + QRandomGenerator::global()->bounded(60);
        QTimer::singleShot(latency, this, [this, socket, seq, lampId, snapshot]() {
            sendObject(socket, proto::makeAck(seq, lampId, true, snapshot,
                                              QStringLiteral("FAULT_INJECTED")));
        });
        QTimer::singleShot(latency + 40, this, [this, lampId]() {
            broadcast(proto::makeEvent(m_nodeId, QStringLiteral("fault"), lampId,
                                       QStringLiteral("PWR_FAIL"),
                                       QStringLiteral("驱动电源无响应，节点判定灯具离线")));
        });
        return;
    }

    if (action == QStringLiteral("repair")) {
        lamp.online = true;
        lamp.on = false;
        lamp.brightness = 0;
        const proto::LampState snapshot = lamp;
        const int latency = 30 + QRandomGenerator::global()->bounded(60);
        QTimer::singleShot(latency, this, [this, socket, seq, lampId, snapshot]() {
            sendObject(socket, proto::makeAck(seq, lampId, true, snapshot,
                                              QStringLiteral("RECOVERED")));
        });
        QTimer::singleShot(latency + 40, this, [this, lampId]() {
            broadcast(proto::makeEvent(m_nodeId, QStringLiteral("recover"), lampId,
                                       QStringLiteral("ONLINE"),
                                       QStringLiteral("灯具已恢复在线，可重新接受控制")));
        });
        return;
    }

    if (action == QStringLiteral("query")) {
        const proto::LampState snapshot = lamp;
        QTimer::singleShot(15, this, [this, socket, seq, lampId, snapshot]() {
            sendObject(socket, proto::makeAck(seq, lampId, true, snapshot,
                                              QStringLiteral("STATE")));
        });
        return;
    }

    // 默认按调光/开关命令处理
    if (!lamp.online) {
        const proto::LampState snapshot = lamp;
        QTimer::singleShot(20, this, [this, socket, seq, lampId, snapshot]() {
            sendObject(socket, proto::makeAck(seq, lampId, false, snapshot,
                                              QStringLiteral("OFFLINE")));
        });
        return;
    }

    int brightness = qBound(0, object.value(QStringLiteral("bri")).toInt(), 100);
    if (!lamp.dimmable) {
        brightness = brightness > 0 ? 100 : 0;   // 非调光灯具只接受全开/全关
    }
    lamp.brightness = brightness;
    lamp.on = brightness > 0;

    const proto::LampState snapshot = lamp;
    const int latency = 30 + QRandomGenerator::global()->bounded(60);
    QTimer::singleShot(latency, this, [this, socket, seq, lampId, snapshot]() {
        sendObject(socket, proto::makeAck(seq, lampId, true, snapshot, QStringLiteral("OK")));
    });
}

void LampNodeServer::updateEnvironment()
{
    const QTime now = QTime::currentTime();
    const double hour = now.hour() + now.minute() / 60.0;

    double daylight = 20.0;
    if (hour >= 6.0 && hour <= 18.0) {
        daylight = 60.0 + 640.0 * qSin(kPi * (hour - 6.0) / 12.0);
    }
    // 天气每 3 分钟才变一次，环境光不会逐秒乱跳
    static double weather = 0.75;
    if (++m_tickCount % 180 == 0) {
        weather = 0.55 + QRandomGenerator::global()->bounded(45) / 100.0;
    }
    if (m_demoMode) {
        daylight = 210.0;
        weather = 0.85;
    }

    QSet<int> zones;
    for (const proto::LampState &lamp : m_lamps) {
        zones.insert(lamp.zoneId);
    }

    const bool officeHour = (now.hour() >= 8 && now.hour() < 18);
    for (int zoneId : zones) {
        const bool corridor = (zoneId == 2 || zoneId == 6 || zoneId == 9);
        // 各区域采光不同：靠窗大厅最亮，内区办公/会议室偏暗，走廊基本靠灯
        double daylightFactor = 0.85;
        if (corridor) {
            daylightFactor = 0.30;
        } else if (zoneId == 5) {
            daylightFactor = 0.45;
        } else if (zoneId == 3 || zoneId == 4) {
            daylightFactor = 0.55;
        } else if (zoneId == 7) {
            daylightFactor = 0.50;
        } else if (zoneId == 8) {
            daylightFactor = 0.65;
        }

        const double noise = QRandomGenerator::global()->bounded(21) - 10.0;
        const double sample = qMax(5.0, daylight * weather * daylightFactor + noise
                                            + (corridor ? 15.0 : 0.0));
        // 一阶低通滤波：真实环境光连续变化，不会一秒跳几十 lux
        const double previous = m_zoneLux.value(zoneId, sample);
        m_zoneLux[zoneId] = previous * 0.75 + sample * 0.25;

        // 人员用"驻留时长"描述：进来后停留数分钟才离开，而不是每秒掷骰子
        bool occupied = m_zoneOccupied.value(zoneId, false);
        int staySec = m_zoneStaySec.value(zoneId, 0);
        int cooldown = m_zoneCooldown.value(zoneId, 0);

        if (m_demoMode) {
            occupied = !corridor || QRandomGenerator::global()->bounded(100) < 70;
        } else if (occupied) {
            if (--staySec <= 0) {
                occupied = false;
                staySec = 0;
                cooldown = 30 + QRandomGenerator::global()->bounded(60);
            }
        } else if (cooldown > 0) {
            --cooldown;
        } else if (QRandomGenerator::global()->bounded(1000)
                   < (corridor ? (officeHour ? 60 : 30) : (officeHour ? 20 : 6))) {
            occupied = true;
            // 房间 4~10 分钟，走廊 1~2 分钟（路过为主）
            staySec = corridor ? 60 + QRandomGenerator::global()->bounded(61)
                               : 240 + QRandomGenerator::global()->bounded(361);
        } else {
            cooldown = 20 + QRandomGenerator::global()->bounded(40);
        }

        m_zoneOccupied[zoneId] = occupied;
        m_zoneStaySec[zoneId] = staySec;
        m_zoneCooldown[zoneId] = cooldown;
    }
}

void LampNodeServer::triggerRandomFault()
{
    if (m_demoMode || m_lamps.isEmpty()) {
        return;
    }
    if (QRandomGenerator::global()->bounded(2000) >= 1) {
        return;
    }
    QVector<int> online;
    for (const proto::LampState &lamp : m_lamps) {
        if (lamp.online) {
            online.append(lamp.id);
        }
    }
    if (online.isEmpty()) {
        return;
    }
    const int lampId = online.at(QRandomGenerator::global()->bounded(online.size()));
    proto::LampState &lamp = m_lamps[lampId];
    lamp.online = false;
    lamp.on = false;
    lamp.brightness = 0;
    broadcast(proto::makeEvent(m_nodeId, QStringLiteral("fault"), lampId,
                               QStringLiteral("PWR_FAIL"),
                               QStringLiteral("驱动电源无响应，节点判定灯具离线")));
    emit nodeLog(QStringLiteral("节点检测到灯具 #%1 故障并主动上报").arg(lampId));
}

// 每秒上报：每个区域一条遥测帧，再加一条全量灯具状态帧
void LampNodeServer::onTick()
{
    if (m_clients.isEmpty()) {
        return;
    }
    updateEnvironment();

    for (auto it = m_zoneLux.constBegin(); it != m_zoneLux.constEnd(); ++it) {
        broadcast(proto::makeTelemetry(m_nodeId, it.key(), it.value(),
                                       m_zoneOccupied.value(it.key(), false)));
    }

    QVector<proto::LampState> lamps = m_lamps.values().toVector();
    broadcast(proto::makeState(m_nodeId, lamps));

    triggerRandomFault();
}