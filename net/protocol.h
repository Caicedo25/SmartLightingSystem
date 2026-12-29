#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QVector>

// 灯具节点通信协议（JSON Lines）：UTF-8 编码，一行一个 JSON 帧，以 '\n' 分隔。
// 上行 Up   = 灯具节点 -> Qt 端；下行 Down = Qt 端 -> 灯具节点。
namespace proto {

enum Direction {
    Up = 0,
    Down = 1
};

// 报文类型：hello/welcome 完成设备识别与握手，
// telemetry/state 为周期上报，cmd/ack 为命令与应答，event 为故障事件，ping/pong 为心跳
enum MsgType {
    MsgHello = 0,
    MsgWelcome,
    MsgTelemetry,
    MsgState,
    MsgCommand,
    MsgAck,
    MsgEvent,
    MsgPing,
    MsgPong,
    MsgUnknown
};

// 一盏灯在节点侧的状态
struct LampState {
    int id = 0;
    int zoneId = 0;
    bool online = false;
    bool on = false;
    int brightness = 0;
    bool dimmable = true;
};

// 通信日志中的一条帧记录
struct FrameRecord {
    QString time;
    Direction dir = Up;
    QString type;
    QString summary;
    QString raw;
};

QString typeKey(MsgType type);
MsgType typeFromKey(const QString &key);
QString typeLabel(const QString &key);   // 报文类型的中文名，用于日志表格
QString dirLabel(Direction dir);

QByteArray pack(const QJsonObject &object);                        // 对象 -> 一行帧
bool unpack(const QByteArray &line, QJsonObject *out, QString *error);

QJsonObject makeHello(const QString &nodeId, const QString &firmware,
                      const QVector<LampState> &lamps);
QJsonObject makeWelcome(const QString &client, int version);
QJsonObject makeTelemetry(const QString &nodeId, int zoneId, double lux, bool occupied);
QJsonObject makeState(const QString &nodeId, const QVector<LampState> &lamps);
QJsonObject makeCommand(qint64 seq, int lampId, const QString &action,
                        int brightness, const QString &source);
QJsonObject makeSyncCommand(qint64 seq, const QVector<LampState> &lamps);
QJsonObject makeAck(qint64 seq, int lampId, bool ok, const LampState &state,
                    const QString &code);
QJsonObject makeEvent(const QString &nodeId, const QString &level, int lampId,
                      const QString &code, const QString &message);
QJsonObject makePing(qint64 seq);
QJsonObject makePong(qint64 seq);

QString summarize(const QJsonObject &object);   // 生成一行摘要，便于日志表格阅读
QVector<LampState> readLampArray(const QJsonObject &object);

} // namespace proto

#endif // PROTOCOL_H