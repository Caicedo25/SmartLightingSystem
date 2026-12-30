#include "simulator.h"

#include "database.h"
#include "../net/lampclient.h"
#include "../net/lampnodeserver.h"

#include <QDate>
#include <QSet>
#include <QSqlQuery>
#include <QTime>
#include <QTimer>
#include <QVariant>

#include <algorithm>

namespace {

// 一条策略的运行时快照
struct PolicyRule {
    int zoneId = 0;          // 0 表示全部区域
    QString type;
    double threshold = 0.0;
    QTime start;
    QTime end;
    int brightness = 100;
    int delaySec = 120;
};

// 某个区域最终生效的参数（全局策略打底，区域策略覆盖）
struct ZoneRule {
    double luxThreshold = 0.0;   // 0 表示该区域未启用光感调光
    int luxCap = 100;
    int delaySec = 120;
    bool scheduleActive = false;
    int scheduleBrightness = 0;
};

bool timeInRange(const QTime &now, const QTime &start, const QTime &end)
{
    if (start <= end) {
        return now >= start && now < end;
    }
    return now >= start || now < end;   // 跨零点，如 22:00-06:00
}

} // namespace

Simulator::Simulator(QObject *parent)
    : QObject(parent)
{
    m_demoMode = qEnvironmentVariableIsSet("SMARTLIGHT_DEMO");
    m_energyDay = QDate::currentDate();

    // 节点服务端与客户端都跑在本进程内，但走真实的本地回环 TCP 链路，
    // 界面拿到的每个数值都来自节点上报的报文，而不是界面自己生成
    m_node = new LampNodeServer(this);
    m_client = new LampClient(this);

    connect(m_client, &LampClient::telemetryReceived, this, &Simulator::onTelemetry);
    connect(m_client, &LampClient::stateReceived, this, &Simulator::onStates);
    connect(m_client, &LampClient::linkStateChanged, this, &Simulator::onLinkChanged);
    connect(m_client, &LampClient::eventReceived, this, &Simulator::onEvent);
    connect(m_client, &LampClient::commandAcked, this, &Simulator::onCommandAcked);
    connect(m_client, &LampClient::frameLogged, this, &Simulator::frameLogged);
    connect(m_client, &LampClient::commandTimeout, this, [this](qint64, int lampId) {
        m_lastCommand.remove(lampId);
        emit commandRejected(lampId, QStringLiteral("TIMEOUT"));
    });

    m_timer = new QTimer(this);
    m_timer->setInterval(1000);
    connect(m_timer, &QTimer::timeout, this, &Simulator::onTick);
}

void Simulator::start()
{
    loadTodayEnergy();

    quint16 port = 17603;
    const int envPort = qEnvironmentVariableIntValue("SMARTLIGHT_NODE_PORT");
    if (envPort > 0) {
        port = quint16(envPort);
    }
    if (m_node->start(port)) {
        port = m_node->port();
    }
    m_client->connectToNode(QStringLiteral("127.0.0.1"), port);
    m_timer->start();
}

void Simulator::stop()
{
    m_timer->stop();
    m_client->disconnectFromNode();
    m_node->stop();
}

bool Simulator::linkOnline() const
{
    return m_client && m_client->isConnected();
}

double Simulator::zoneLux(int zoneId) const
{
    return m_zones.value(zoneId).lux;
}

bool Simulator::zoneOccupied(int zoneId) const
{
    return m_zones.value(zoneId).occupied;
}

double Simulator::savingRate() const
{
    if (m_todayBaseline <= 0.0001) {
        return 0.0;
    }
    const double rate = (m_todayBaseline - m_todayEnergy) / m_todayBaseline * 100.0;
    return qBound(0.0, rate, 100.0);
}

void Simulator::loadTodayEnergy()
{
    m_zoneEnergy.clear();
    m_zoneBaseline.clear();
    m_todayEnergy = 0.0;
    m_todayBaseline = 0.0;
    m_energyDay = QDate::currentDate();

    QSqlQuery q(Database::instance().db());
    q.prepare("SELECT zone_id, energy, baseline FROM energy_daily WHERE day=?");
    q.addBindValue(m_energyDay.toString("yyyy-MM-dd"));
    q.exec();
    while (q.next()) {
        const int zoneId = q.value(0).toInt();
        const double e = q.value(1).toDouble();
        const double b = q.value(2).toDouble();
        m_zoneEnergy[zoneId] = e;
        m_zoneBaseline[zoneId] = b;
        m_todayEnergy += e;
        m_todayBaseline += b;
    }
}

// 与 zones 表对齐：新增区域立刻纳入统计，删除区域清理残留状态
void Simulator::syncZones()
{
    QSqlQuery q(Database::instance().db());
    q.exec("SELECT id FROM zones");

    QSet<int> alive;
    while (q.next()) {
        const int zoneId = q.value(0).toInt();
        alive.insert(zoneId);
        if (!m_zones.contains(zoneId)) {
            m_zones.insert(zoneId, ZoneState());
        }
    }

    for (auto it = m_zones.begin(); it != m_zones.end();) {
        if (alive.contains(it.key())) {
            ++it;
        } else {
            it = m_zones.erase(it);
        }
    }
    for (auto it = m_lastOccupied.begin(); it != m_lastOccupied.end();) {
        if (alive.contains(it.key())) {
            ++it;
        } else {
            it = m_lastOccupied.erase(it);
        }
    }
    // 被删除区域的当日电量不再计入总量，否则节能率会失真
    for (auto it = m_zoneEnergy.begin(); it != m_zoneEnergy.end();) {
        if (alive.contains(it.key())) {
            ++it;
            continue;
        }
        m_todayEnergy -= it.value();
        m_todayBaseline -= m_zoneBaseline.value(it.key(), 0.0);
        m_zoneBaseline.remove(it.key());
        it = m_zoneEnergy.erase(it);
    }
}

// 灯具台账（新增/删除/改区域）变化时，通过 sync 命令通知节点重新挂载
void Simulator::syncDevices()
{
    QVector<proto::LampState> lamps;
    QString signature;

    QSqlQuery q(Database::instance().db());
    q.exec("SELECT id, zone_id, dimmable FROM lamps ORDER BY id");
    while (q.next()) {
        proto::LampState lamp;
        lamp.id = q.value(0).toInt();
        lamp.zoneId = q.value(1).toInt();
        lamp.dimmable = q.value(2).toInt() == 1;
        lamp.online = true;
        lamps.append(lamp);
        signature += QStringLiteral("%1:%2:%3;")
                         .arg(lamp.id)
                         .arg(lamp.zoneId)
                         .arg(lamp.dimmable ? 1 : 0);
    }

    if (signature == m_deviceSignature || !m_client->isConnected()) {
        return;
    }
    if (m_client->sendSync(lamps) < 0) {
        return;
    }
    m_deviceSignature = signature;
    m_lampCount = lamps.size();
}

// 每秒心跳：对齐台账 -> 读取遥测算策略 -> 下发命令 -> 按上报状态累计电量
void Simulator::onTick()
{
    ++m_tickCount;

    if (m_energyDay != QDate::currentDate()) {
        flushEnergy();
        loadTodayEnergy();
    }

    syncZones();
    syncDevices();

    if (m_client->isConnected()) {
        applyControl();
        accumulateEnergy(1.0);
        if (m_tickCount % 5 == 0) {
            flushEnergy();
        }
    }

    emit tick();
    emit dataChanged();
}

void Simulator::onTelemetry(int zoneId, double lux, bool occupied)
{
    ZoneState &state = m_zones[zoneId];
    state.lux = lux;
    state.occupied = occupied;
    m_lastTelemetry = QDateTime::currentDateTime();
    if (occupied) {
        m_lastOccupied[zoneId] = m_lastTelemetry;
    }
}

// 节点上报的全量状态是唯一可信来源：只有变化时才写库，避免每秒整表更新
void Simulator::onStates(const QVector<proto::LampState> &lamps)
{
    QSqlQuery update(Database::instance().db());
    update.prepare("UPDATE lamps SET is_on=?, brightness=?, online=? WHERE id=?");

    QSet<int> alive;
    for (const proto::LampState &lamp : lamps) {
        alive.insert(lamp.id);
        const bool known = m_reported.contains(lamp.id);
        const proto::LampState old = m_reported.value(lamp.id);
        m_reported.insert(lamp.id, lamp);

        if (known && old.on == lamp.on && old.brightness == lamp.brightness
            && old.online == lamp.online) {
            continue;
        }
        if (m_lastCommand.contains(lamp.id) && lamp.brightness == m_lastCommand.value(lamp.id)) {
            m_lastCommand.remove(lamp.id);
        }
        update.bindValue(0, lamp.on ? 1 : 0);
        update.bindValue(1, lamp.brightness);
        update.bindValue(2, lamp.online ? 1 : 0);
        update.bindValue(3, lamp.id);
        update.exec();
    }

    for (auto it = m_reported.begin(); it != m_reported.end();) {
        if (alive.contains(it.key())) {
            ++it;
        } else {
            it = m_reported.erase(it);
        }
    }

    int online = 0;
    int on = 0;
    double power = 0.0;
    QSqlQuery rated(Database::instance().db());
    rated.exec("SELECT id, rated_power FROM lamps");
    QHash<int, double> powerMap;
    while (rated.next()) {
        powerMap.insert(rated.value(0).toInt(), rated.value(1).toDouble());
    }
    for (const proto::LampState &lamp : m_reported) {
        if (!lamp.online) {
            continue;
        }
        ++online;
        if (lamp.brightness > 0) {
            ++on;
            power += powerMap.value(lamp.id) * lamp.brightness / 100.0;
        }
    }
    m_onlineCount = online;
    m_onCount = on;
    m_currentPowerW = power;
}

void Simulator::onLinkChanged(bool connected, const QString &detail)
{
    if (connected) {
        // 重连后清空缓存，让台账与状态重新同步一次
        m_deviceSignature.clear();
        m_reported.clear();
        m_lastCommand.clear();
    } else {
        // 链路中断时设备不再可信，统一标记离线，恢复连接后由状态帧回填
        m_reported.clear();
        m_lastCommand.clear();
        QSqlQuery q(Database::instance().db());
        q.exec("UPDATE lamps SET online=0");
        m_onlineCount = 0;
        m_onCount = 0;
        m_currentPowerW = 0.0;
    }
    emit linkStateChanged(connected, detail);
    emit dataChanged();
}

void Simulator::onCommandAcked(qint64, int lampId, bool ok, int brightness,
                               const QString &code)
{
    if (ok) {
        ++m_ackOkCount;
        m_lastCommand[lampId] = brightness;
    } else {
        ++m_ackErrCount;
        m_lastCommand.remove(lampId);
        emit commandRejected(lampId, code);
    }
}

// 节点主动上报的故障/恢复事件 -> 落库 + 告警
void Simulator::onEvent(const QString &level, int lampId, const QString &code,
                        const QString &message)
{
    QSqlQuery info(Database::instance().db());
    info.prepare("SELECT l.name, z.name, z.id FROM lamps l JOIN zones z ON z.id=l.zone_id"
                 " WHERE l.id=?");
    info.addBindValue(lampId);
    info.exec();
    QString lampName = QStringLiteral("#%1").arg(lampId);
    QString zoneName = QStringLiteral("未知区域");
    int zoneId = 0;
    if (info.next()) {
        lampName = info.value(0).toString();
        zoneName = info.value(1).toString();
        zoneId = info.value(2).toInt();
    }

    if (level == QStringLiteral("fault")) {
        QSqlQuery update(Database::instance().db());
        update.prepare("UPDATE lamps SET online=0, is_on=0, brightness=0 WHERE id=?");
        update.addBindValue(lampId);
        update.exec();

        const QString text = QStringLiteral("%1 %2 通讯中断，请检查驱动电源").arg(zoneName, lampName);
        QSqlQuery alarm(Database::instance().db());
        alarm.prepare("INSERT INTO alarms(zone_id, level, message, created_at, acknowledged)"
                      " VALUES(?,?,?,?,0)");
        alarm.addBindValue(zoneId);
        alarm.addBindValue(QStringLiteral("故障"));
        alarm.addBindValue(text);
        alarm.addBindValue(Database::nowText());
        alarm.exec();

        Database::writeLog(QStringLiteral("system"), QStringLiteral("设备告警"), text);
        emit alarmRaised(text);
    } else {
        QSqlQuery update(Database::instance().db());
        update.prepare("UPDATE lamps SET online=1, mode='auto' WHERE id=?");
        update.addBindValue(lampId);
        update.exec();

        const QString text = QStringLiteral("%1 %2 已恢复在线（%3）").arg(zoneName, lampName, code);
        Database::writeLog(QStringLiteral("system"), QStringLiteral("设备恢复"), text);
        emit alarmRaised(text);
    }
    emit dataChanged();
}

// 读启用的策略逐盏计算目标亮度；manual 模式的灯不受策略覆盖。
// 目标亮度与节点上报值不一致时才下发命令，命令结果由 ack 与状态帧确认。
void Simulator::applyControl()
{
    QSqlQuery pol(Database::instance().db());
    pol.exec("SELECT zone_id, type, threshold, start_time, end_time, brightness, delay_sec"
             " FROM policies WHERE enabled=1 ORDER BY id");

    QVector<PolicyRule> rules;
    while (pol.next()) {
        PolicyRule p;
        p.zoneId = pol.value(0).toInt();
        p.type = pol.value(1).toString();
        p.threshold = pol.value(2).toDouble();
        p.start = QTime::fromString(pol.value(3).toString(), "HH:mm");
        p.end = QTime::fromString(pol.value(4).toString(), "HH:mm");
        p.brightness = pol.value(5).toInt();
        p.delaySec = pol.value(6).toInt();
        rules.append(p);
    }

    const QTime now = QTime::currentTime();

    // 先加载“全部区域”策略打底，再用该区域自己的策略覆盖，实现全局 + 区域两级生效
    auto buildRule = [&rules, &now](int zoneId) {
        ZoneRule rule;
        for (int pass = 0; pass < 2; ++pass) {
            if (pass == 1 && zoneId == 0) {
                break;  // 全局策略没有第二级
            }
            const int scope = (pass == 0) ? 0 : zoneId;
            for (const PolicyRule &p : rules) {
                if (p.zoneId != scope) {
                    continue;
                }
                if (p.type == QStringLiteral("lux")) {
                    rule.luxThreshold = p.threshold;
                    rule.luxCap = p.brightness;
                } else if (p.type == QStringLiteral("delay")) {
                    rule.delaySec = p.delaySec;
                } else if (p.type == QStringLiteral("schedule")
                           && timeInRange(now, p.start, p.end)) {
                    rule.scheduleActive = true;
                    rule.scheduleBrightness = qMax(rule.scheduleBrightness, p.brightness);
                }
            }
        }
        return rule;
    };

    QHash<int, ZoneRule> zoneRules;

    QSqlQuery lamps(Database::instance().db());
    lamps.exec("SELECT id, zone_id, dimmable, mode FROM lamps");

    struct LampRow {
        int id; int zoneId; bool dimmable; QString mode;
    };
    QVector<LampRow> rows;
    while (lamps.next()) {
        LampRow r;
        r.id = lamps.value(0).toInt();
        r.zoneId = lamps.value(1).toInt();
        r.dimmable = lamps.value(2).toInt() == 1;
        r.mode = lamps.value(3).toString();
        rows.append(r);
    }

    struct PlannedLamp {
        int id;
        int zoneId;
        bool dimmable;
        bool autoMode;
        bool occupied;
        double lux;
        int target;
    };
    QVector<PlannedLamp> plans;
    plans.reserve(rows.size());

    for (const LampRow &r : rows) {
        if (!m_reported.contains(r.id)) {
            continue;   // 节点还没上报这盏灯，等状态帧到达后再控制
        }
        const proto::LampState rep = m_reported.value(r.id);
        if (!rep.online) {
            continue;
        }

        // 上报值已经等于上一条命令，说明命令执行完毕，可以接受新的目标
        if (m_lastCommand.contains(r.id) && rep.brightness == m_lastCommand.value(r.id)) {
            m_lastCommand.remove(r.id);
        }

        int target = rep.brightness;
        if (r.mode == "auto") {
            // 每个区域只计算一次最终生效的策略参数
            if (!zoneRules.contains(r.zoneId)) {
                zoneRules.insert(r.zoneId, buildRule(r.zoneId));
            }
            const ZoneRule rule = zoneRules.value(r.zoneId);
            const ZoneState zs = m_zones.value(r.zoneId);
            target = 0;

            if (rule.scheduleActive) {
                target = rule.scheduleBrightness;
            }
            if (zs.occupied && rule.luxThreshold > 0.0) {
                // 光感加回滞：低于阈值开灯，高于阈值 15% 才熄灯，
                // 否则光照在临界点附近轻微波动就会让灯反复开关
                const bool keeping = m_luxLatch.contains(r.zoneId);
                const double offThreshold = rule.luxThreshold * 1.15;
                const bool needLight = zs.lux < (keeping ? offThreshold : rule.luxThreshold);
                if (needLight) {
                    m_luxLatch.insert(r.zoneId);
                    const double deficit =
                        (rule.luxThreshold - qMin(zs.lux, rule.luxThreshold)) / rule.luxThreshold;
                    target = qMax(target, int(40.0 + deficit * 60.0));
                    target = qMin(target, rule.luxCap);
                } else {
                    m_luxLatch.remove(r.zoneId);
                }
            }
            if (zs.occupied) {
                m_lastOccupied[r.zoneId] = QDateTime::currentDateTime();
            } else if (!rule.scheduleActive) {
                m_luxLatch.remove(r.zoneId);   // 人走了就不再保持补光状态
                const QDateTime last = m_lastOccupied.value(r.zoneId);
                if (!last.isValid()
                    || last.secsTo(QDateTime::currentDateTime()) >= rule.delaySec) {
                    target = 0;
                } else {
                    target = m_lastBrightness.value(r.id, target);
                }
            }
            if (!r.dimmable) {
                target = (target > 0) ? 100 : 0;
            }
            // 按 5% 量化：光照缓慢漂移时不会每两秒微调一次，灯看起来更稳定
            target = (target / 5) * 5;
            target = qBound(0, target, 100);
            m_lastBrightness[r.id] = target;
        }

        PlannedLamp plan;
        plan.id = r.id;
        plan.zoneId = r.zoneId;
        plan.dimmable = r.dimmable;
        plan.autoMode = (r.mode == QStringLiteral("auto"));
        plan.occupied = m_zones.value(r.zoneId).occupied;
        plan.lux = m_zones.value(r.zoneId).lux;
        plan.target = target;
        plans.append(plan);
    }

    // 保底照明：任何时段至少保持 10 盏灯亮着，避免白天"整层全灭"的失真画面
    const int minOnLamps = 10;
    int onCount = 0;
    for (const PlannedLamp &p : plans) {
        if (p.target > 0) {
            ++onCount;
        }
    }
    if (onCount < minOnLamps) {
        QVector<int> candidates;
        for (int i = 0; i < plans.size(); ++i) {
            if (plans.at(i).target == 0 && plans.at(i).autoMode) {
                candidates.append(i);
            }
        }
        // 先照有人的区域，同等情况先照最暗的区域
        std::sort(candidates.begin(), candidates.end(), [&plans](int a, int b) {
            const PlannedLamp &pa = plans.at(a);
            const PlannedLamp &pb = plans.at(b);
            if (pa.occupied != pb.occupied) {
                return pa.occupied;
            }
            return pa.lux < pb.lux;
        });
        for (int index : candidates) {
            if (onCount >= minOnLamps) {
                break;
            }
            plans[index].target = plans[index].dimmable ? 60 : 100;
            m_lastBrightness[plans.at(index).id] = plans.at(index).target;
            ++onCount;
        }
    }

    // 目标全部算完再统一下发，避免边算边发
    for (const PlannedLamp &p : plans) {
        const int target = p.target;
        if (target == m_reported.value(p.id).brightness
            || m_lastCommand.value(p.id, -1) == target) {
            continue;   // 与当前状态一致或命令已在途，不重复下发
        }
        if (m_lastCommand.contains(p.id) && m_lastCommand.value(p.id) != target) {
            // 已有在途命令时，等它确认后再下发新目标，避免命令风暴
            continue;
        }
        if (m_client->sendCommand(p.id, QStringLiteral("set"), target,
                                  QStringLiteral("auto")) >= 0) {
            m_lastCommand[p.id] = target;
        }
    }
}

// 实际能耗按亮度比例累积，基准能耗按有人全开/无人 25% 估算，差值即节能量
void Simulator::accumulateEnergy(double seconds)
{
    const double hours = seconds / 3600.0;

    QSqlQuery q(Database::instance().db());
    q.exec("SELECT id, zone_id, rated_power FROM lamps");
    while (q.next()) {
        const int lampId = q.value(0).toInt();
        const int zoneId = q.value(1).toInt();
        const double power = q.value(2).toDouble();
        if (!m_reported.contains(lampId)) {
            continue;
        }
        const proto::LampState lamp = m_reported.value(lampId);
        if (!lamp.online) {
            continue;
        }
        const double actual = power * lamp.brightness / 100.0 / 1000.0 * hours;
        const bool occupied = m_zones.value(zoneId).occupied;
        const double baseline = power * (occupied ? 1.0 : 0.25) / 1000.0 * hours;

        m_zoneEnergy[zoneId] += actual;
        m_zoneBaseline[zoneId] += baseline;
        m_todayEnergy += actual;
        m_todayBaseline += baseline;
    }
}

// 每 5 秒落盘一次，减少 SQLite 写入频率
void Simulator::flushEnergy()
{
    const QString day = m_energyDay.toString("yyyy-MM-dd");
    QSqlQuery update(Database::instance().db());
    update.prepare("UPDATE energy_daily SET energy=?, baseline=? WHERE zone_id=? AND day=?");
    QSqlQuery insert(Database::instance().db());
    insert.prepare("INSERT INTO energy_daily(zone_id, day, energy, baseline) VALUES(?,?,?,?)");

    for (auto it = m_zoneEnergy.begin(); it != m_zoneEnergy.end(); ++it) {
        update.bindValue(0, it.value());
        update.bindValue(1, m_zoneBaseline.value(it.key()));
        update.bindValue(2, it.key());
        update.bindValue(3, day);
        update.exec();
        if (update.numRowsAffected() == 0) {
            insert.bindValue(0, it.key());
            insert.bindValue(1, day);
            insert.bindValue(2, it.value());
            insert.bindValue(3, m_zoneBaseline.value(it.key()));
            insert.exec();
        }
    }
}

void Simulator::setLampManual(int lampId, bool on, int brightness)
{
    if (!on) {
        brightness = 0;
    }
    brightness = qBound(0, brightness, 100);

    QSqlQuery q(Database::instance().db());
    q.prepare("UPDATE lamps SET mode='manual' WHERE id=?");
    q.addBindValue(lampId);
    q.exec();

    m_lastCommand[lampId] = brightness;
    if (m_client->sendCommand(lampId, QStringLiteral("set"), brightness,
                              QStringLiteral("manual")) < 0) {
        m_lastCommand.remove(lampId);
        emit commandRejected(lampId, QStringLiteral("LINK_DOWN"));
    }
    emit dataChanged();
}

void Simulator::setLampAuto(int lampId)
{
    QSqlQuery q(Database::instance().db());
    q.prepare("UPDATE lamps SET mode='auto' WHERE id=?");
    q.addBindValue(lampId);
    q.exec();
    m_lastCommand.remove(lampId);
    emit dataChanged();
}

void Simulator::setZoneManual(int zoneId, bool on)
{
    applyZoneCommand(zoneId, on, on ? 100 : 0);
}

void Simulator::setZoneBrightness(int zoneId, int brightness)
{
    brightness = qBound(0, brightness, 100);
    applyZoneCommand(zoneId, brightness > 0, brightness);
}

void Simulator::applyZoneCommand(int zoneId, bool on, int brightness)
{
    QSqlQuery lamps(Database::instance().db());
    lamps.prepare("SELECT id, dimmable FROM lamps WHERE zone_id=?");
    lamps.addBindValue(zoneId);
    lamps.exec();

    QVector<QPair<int, int> > targets;
    while (lamps.next()) {
        const bool dimmable = lamps.value(1).toInt() == 1;
        int value = on ? brightness : 0;
        if (!dimmable) {
            value = value > 0 ? 100 : 0;
        }
        targets.append(qMakePair(lamps.value(0).toInt(), value));
    }

    // 目标值先乐观写库，界面立即响应；节点上报的状态帧随后会覆盖为真实值
    QSqlQuery update(Database::instance().db());
    update.prepare("UPDATE lamps SET mode='manual', is_on=?, brightness=? WHERE id=?");
    for (int i = 0; i < targets.size(); ++i) {
        update.bindValue(0, targets[i].second > 0 ? 1 : 0);
        update.bindValue(1, targets[i].second);
        update.bindValue(2, targets[i].first);
        update.exec();
        m_lastCommand[targets[i].first] = targets[i].second;
        if (m_client->sendCommand(targets[i].first, QStringLiteral("set"),
                                  targets[i].second, QStringLiteral("manual")) < 0) {
            m_lastCommand.remove(targets[i].first);
            emit commandRejected(targets[i].first, QStringLiteral("LINK_DOWN"));
        }
    }
    emit dataChanged();
}

void Simulator::setZoneAuto(int zoneId)
{
    QSqlQuery q(Database::instance().db());
    q.prepare("UPDATE lamps SET mode='auto' WHERE zone_id=?");
    q.addBindValue(zoneId);
    q.exec();
    m_lastCommand.clear();
    emit dataChanged();
}

// 故障注入：命令下发 -> 节点离线 -> 节点回 ack 并主动上报故障事件
void Simulator::simulateFault(int lampId)
{
    if (m_client->sendCommand(lampId, QStringLiteral("inject_fault"), 0,
                              QStringLiteral("manual")) < 0) {
        emit commandRejected(lampId, QStringLiteral("LINK_DOWN"));
    }
}

void Simulator::repairLamp(int lampId)
{
    if (m_client->sendCommand(lampId, QStringLiteral("repair"), 0,
                              QStringLiteral("manual")) < 0) {
        emit commandRejected(lampId, QStringLiteral("LINK_DOWN"));
    }
}