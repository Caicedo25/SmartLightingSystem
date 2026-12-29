#include "protocol.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QTime>

namespace proto {

QString typeKey(MsgType type)
{
    switch (type) {
    case MsgHello:     return QStringLiteral("hello");
    case MsgWelcome:   return QStringLiteral("welcome");
    case MsgTelemetry: return QStringLiteral("telemetry");
    case MsgState:     return QStringLiteral("state");
    case MsgCommand:   return QStringLiteral("cmd");
    case MsgAck:       return QStringLiteral("ack");
    case MsgEvent:     return QStringLiteral("event");
    case MsgPing:      return QStringLiteral("ping");
    case MsgPong:      return QStringLiteral("pong");
    default:           return QStringLiteral("unknown");
    }
}

MsgType typeFromKey(const QString &key)
{
    if (key == QStringLiteral("hello"))     return MsgHello;
    if (key == QStringLiteral("welcome"))   return MsgWelcome;
    if (key == QStringLiteral("telemetry")) return MsgTelemetry;
    if (key == QStringLiteral("state"))     return MsgState;
    if (key == QStringLiteral("cmd"))       return MsgCommand;
    if (key == QStringLiteral("ack"))       return MsgAck;
    if (key == QStringLiteral("event"))     return MsgEvent;
    if (key == QStringLiteral("ping"))      return MsgPing;
    if (key == QStringLiteral("pong"))      return MsgPong;
    return MsgUnknown;
}

QString typeLabel(const QString &key)
{
    if (key == QStringLiteral("hello"))     return QStringLiteral("设备注册");
    if (key == QStringLiteral("welcome"))   return QStringLiteral("握手应答");
    if (key == QStringLiteral("telemetry")) return QStringLiteral("遥测上报");
    if (key == QStringLiteral("state"))     return QStringLiteral("状态同步");
    if (key == QStringLiteral("cmd"))       return QStringLiteral("命令下发");
    if (key == QStringLiteral("ack"))       return QStringLiteral("命令应答");
    if (key == QStringLiteral("event"))     return QStringLiteral("故障事件");
    if (key == QStringLiteral("ping"))      return QStringLiteral("心跳请求");
    if (key == QStringLiteral("pong"))      return QStringLiteral("心跳应答");
    return QStringLiteral("未知报文");
}

QString dirLabel(Direction dir)
{
    return dir == Up ? QStringLiteral("↑ 上报") : QStringLiteral("↓ 下发");
}

// 一帧 = 紧凑 JSON + '\n'，接收端按行切分即可还原，无需额外长度字段
QByteArray pack(const QJsonObject &object)
{
    return QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n';
}

bool unpack(const QByteArray &line, QJsonObject *out, QString *error)
{
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(line, &err);
    if (err.error != QJsonParseError::NoError) {
        if (error) {
            *error = err.errorString();
        }
        return false;
    }
    if (!doc.isObject()) {
        if (error) {
            *error = QStringLiteral("帧内容不是 JSON 对象");
        }
        return false;
    }
    if (out) {
        *out = doc.object();
    }
    return true;
}

static QJsonArray lampArray(const QVector<LampState> &lamps)
{
    QJsonArray array;
    for (const LampState &lamp : lamps) {
        QJsonObject item;
        item.insert(QStringLiteral("id"), lamp.id);
        item.insert(QStringLiteral("zone"), lamp.zoneId);
        item.insert(QStringLiteral("online"), lamp.online ? 1 : 0);
        item.insert(QStringLiteral("on"), lamp.on ? 1 : 0);
        item.insert(QStringLiteral("bri"), lamp.brightness);
        item.insert(QStringLiteral("dimmable"), lamp.dimmable ? 1 : 0);
        array.append(item);
    }
    return array;
}

QJsonObject makeHello(const QString &nodeId, const QString &firmware,
                      const QVector<LampState> &lamps)
{
    QJsonObject object;
    object.insert(QStringLiteral("type"), typeKey(MsgHello));
    object.insert(QStringLiteral("ver"), 1);
    object.insert(QStringLiteral("node"), nodeId);
    object.insert(QStringLiteral("fw"), firmware);
    object.insert(QStringLiteral("lamps"), lampArray(lamps));
    return object;
}

QJsonObject makeWelcome(const QString &client, int version)
{
    QJsonObject object;
    object.insert(QStringLiteral("type"), typeKey(MsgWelcome));
    object.insert(QStringLiteral("ver"), version);
    object.insert(QStringLiteral("client"), client);
    object.insert(QStringLiteral("ts"), QTime::currentTime().toString("HH:mm:ss"));
    return object;
}

QJsonObject makeTelemetry(const QString &nodeId, int zoneId, double lux, bool occupied)
{
    QJsonObject object;
    object.insert(QStringLiteral("type"), typeKey(MsgTelemetry));
    object.insert(QStringLiteral("node"), nodeId);
    object.insert(QStringLiteral("zone"), zoneId);
    object.insert(QStringLiteral("lux"), QString::number(lux, 'f', 1).toDouble());
    object.insert(QStringLiteral("occ"), occupied ? 1 : 0);
    object.insert(QStringLiteral("ts"), QTime::currentTime().toString("HH:mm:ss"));
    return object;
}

QJsonObject makeState(const QString &nodeId, const QVector<LampState> &lamps)
{
    QJsonObject object;
    object.insert(QStringLiteral("type"), typeKey(MsgState));
    object.insert(QStringLiteral("node"), nodeId);
    object.insert(QStringLiteral("lamps"), lampArray(lamps));
    object.insert(QStringLiteral("ts"), QTime::currentTime().toString("HH:mm:ss"));
    return object;
}

QJsonObject makeCommand(qint64 seq, int lampId, const QString &action,
                        int brightness, const QString &source)
{
    QJsonObject object;
    object.insert(QStringLiteral("type"), typeKey(MsgCommand));
    object.insert(QStringLiteral("seq"), QString::number(seq));
    object.insert(QStringLiteral("id"), lampId);
    object.insert(QStringLiteral("action"), action);
    object.insert(QStringLiteral("bri"), brightness);
    object.insert(QStringLiteral("source"), source);
    return object;
}

QJsonObject makeSyncCommand(qint64 seq, const QVector<LampState> &lamps)
{
    QJsonObject object;
    object.insert(QStringLiteral("type"), typeKey(MsgCommand));
    object.insert(QStringLiteral("seq"), QString::number(seq));
    object.insert(QStringLiteral("action"), QStringLiteral("sync"));
    object.insert(QStringLiteral("lamps"), lampArray(lamps));
    return object;
}

QJsonObject makeAck(qint64 seq, int lampId, bool ok, const LampState &state,
                    const QString &code)
{
    QJsonObject object;
    object.insert(QStringLiteral("type"), typeKey(MsgAck));
    object.insert(QStringLiteral("seq"), QString::number(seq));
    object.insert(QStringLiteral("id"), lampId);
    object.insert(QStringLiteral("result"), ok ? QStringLiteral("ok") : QStringLiteral("err"));
    object.insert(QStringLiteral("code"), code);
    object.insert(QStringLiteral("on"), state.on ? 1 : 0);
    object.insert(QStringLiteral("bri"), state.brightness);
    object.insert(QStringLiteral("online"), state.online ? 1 : 0);
    return object;
}

QJsonObject makeEvent(const QString &nodeId, const QString &level, int lampId,
                      const QString &code, const QString &message)
{
    QJsonObject object;
    object.insert(QStringLiteral("type"), typeKey(MsgEvent));
    object.insert(QStringLiteral("node"), nodeId);
    object.insert(QStringLiteral("level"), level);
    object.insert(QStringLiteral("id"), lampId);
    object.insert(QStringLiteral("code"), code);
    object.insert(QStringLiteral("msg"), message);
    object.insert(QStringLiteral("ts"), QTime::currentTime().toString("HH:mm:ss"));
    return object;
}

QJsonObject makePing(qint64 seq)
{
    QJsonObject object;
    object.insert(QStringLiteral("type"), typeKey(MsgPing));
    object.insert(QStringLiteral("seq"), QString::number(seq));
    return object;
}

QJsonObject makePong(qint64 seq)
{
    QJsonObject object;
    object.insert(QStringLiteral("type"), typeKey(MsgPong));
    object.insert(QStringLiteral("seq"), QString::number(seq));
    return object;
}

QVector<LampState> readLampArray(const QJsonObject &object)
{
    QVector<LampState> lamps;
    const QJsonArray array = object.value(QStringLiteral("lamps")).toArray();
    for (const QJsonValue &value : array) {
        const QJsonObject item = value.toObject();
        LampState lamp;
        lamp.id = item.value(QStringLiteral("id")).toInt();
        lamp.zoneId = item.value(QStringLiteral("zone")).toInt();
        lamp.online = item.value(QStringLiteral("online")).toInt() == 1;
        lamp.on = item.value(QStringLiteral("on")).toInt() == 1;
        lamp.brightness = item.value(QStringLiteral("bri")).toInt();
        lamp.dimmable = item.value(QStringLiteral("dimmable")).toInt() == 1;
        if (lamp.id > 0) {
            lamps.append(lamp);
        }
    }
    return lamps;
}

QString summarize(const QJsonObject &object)
{
    const QString type = object.value(QStringLiteral("type")).toString();

    if (type == QStringLiteral("hello")) {
        return QStringLiteral("节点 %1 固件 %2，挂载灯具 %3 盏")
            .arg(object.value(QStringLiteral("node")).toString(),
                 object.value(QStringLiteral("fw")).toString())
            .arg(object.value(QStringLiteral("lamps")).toArray().size());
    }
    if (type == QStringLiteral("telemetry")) {
        return QStringLiteral("区域%1 光照 %2 lx，%3")
            .arg(object.value(QStringLiteral("zone")).toInt())
            .arg(object.value(QStringLiteral("lux")).toDouble(), 0, 'f', 1)
            .arg(object.value(QStringLiteral("occ")).toInt() == 1
                     ? QStringLiteral("有人") : QStringLiteral("无人"));
    }
    if (type == QStringLiteral("state")) {
        return QStringLiteral("同步 %1 盏灯状态")
            .arg(object.value(QStringLiteral("lamps")).toArray().size());
    }
    if (type == QStringLiteral("cmd")) {
        const QString action = object.value(QStringLiteral("action")).toString();
        if (action == QStringLiteral("sync")) {
            return QStringLiteral("同步台账 %1 盏灯")
                .arg(object.value(QStringLiteral("lamps")).toArray().size());
        }
        return QStringLiteral("%1 #%2 bri=%3 (%4)")
            .arg(action)
            .arg(object.value(QStringLiteral("id")).toInt())
            .arg(object.value(QStringLiteral("bri")).toInt())
            .arg(object.value(QStringLiteral("source")).toString());
    }
    if (type == QStringLiteral("ack")) {
        return QStringLiteral("seq=%1 #%2 %3 %4")
            .arg(object.value(QStringLiteral("seq")).toString())
            .arg(object.value(QStringLiteral("id")).toInt())
            .arg(object.value(QStringLiteral("result")).toString())
            .arg(object.value(QStringLiteral("code")).toString());
    }
    if (type == QStringLiteral("event")) {
        return QStringLiteral("%1 #%2 %3")
            .arg(object.value(QStringLiteral("level")).toString())
            .arg(object.value(QStringLiteral("id")).toInt())
            .arg(object.value(QStringLiteral("msg")).toString());
    }
    if (type == QStringLiteral("ping") || type == QStringLiteral("pong")) {
        return QStringLiteral("seq=%1").arg(object.value(QStringLiteral("seq")).toString());
    }
    if (type == QStringLiteral("welcome")) {
        return QStringLiteral("客户端 %1 协议 v%2")
            .arg(object.value(QStringLiteral("client")).toString())
            .arg(object.value(QStringLiteral("ver")).toInt());
    }
    return QStringLiteral("-");
}

} // namespace proto