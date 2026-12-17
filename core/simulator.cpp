#include "simulator.h"

#include "database.h"

#include <QDate>
#include <QRandomGenerator>
#include <QSqlQuery>
#include <QTime>
#include <QTimer>
#include <QVariant>
#include <QtMath>

static const double PI = 3.14159265358979323846;

Simulator::Simulator(QObject *parent)
    : QObject(parent)
{
    m_demoMode = qEnvironmentVariableIsSet("SMARTLIGHT_DEMO");
    m_energyDay = QDate::currentDate();
    m_timer = new QTimer(this);
    m_timer->setInterval(1000);
    connect(m_timer, &QTimer::timeout, this, &Simulator::onTick);
}

void Simulator::start()
{
    loadTodayEnergy();
    m_timer->start();
}

void Simulator::stop()
{
    m_timer->stop();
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

void Simulator::onTick()
{
    ++m_tickCount;

    if (m_energyDay != QDate::currentDate()) {
        flushEnergy();
        loadTodayEnergy();
    }

    if (m_zones.isEmpty()) {
        QSqlQuery q(Database::instance().db());
        q.exec("SELECT id FROM zones");
        while (q.next()) {
            m_zones.insert(q.value(0).toInt(), ZoneState());
        }
    }

    updateEnvironment();
    applyControl();
    accumulateEnergy(1.0);
    triggerRandomFault();

    if (m_tickCount % 5 == 0) {
        flushEnergy();
    }

    emit tick();
    emit dataChanged();
}

void Simulator::updateEnvironment()
{
    const QTime now = QTime::currentTime();
    const double hour = now.hour() + now.minute() / 60.0;

    // 日光曲线：6 点后逐渐增强，18 点后衰减，夜间仅有微弱环境光
    double daylight = 20.0;
    if (hour >= 6.0 && hour <= 18.0) {
        daylight = 60.0 + 640.0 * qSin(PI * (hour - 6.0) / 12.0);
    }

    // 天气系数每 60 秒缓慢变化一次，模拟阴晴变化
    static double weather = 0.75;
    static int weatherTick = 0;
    if (++weatherTick % 60 == 0) {
        weather = 0.35 + QRandomGenerator::global()->bounded(65) / 100.0;
    }
    if (m_demoMode) {
        daylight = 210.0;
        weather = 0.85;
    }

    const bool officeHour = (now.hour() >= 8 && now.hour() < 18);
    for (auto it = m_zones.begin(); it != m_zones.end(); ++it) {
        const int zoneId = it.key();
        const double noise = QRandomGenerator::global()->bounded(41) - 20.0;
        const bool corridor = (zoneId == 2 || zoneId == 6 || zoneId == 9);
        it->lux = qMax(5.0, daylight * weather + noise + (corridor ? 20.0 : 0.0));

        // 人员活动：办公时段办公区更易有人，走廊随机通过
        int enterPercent = officeHour ? 18 : 5;
        if (corridor) {
            enterPercent = 30;
        }
        if (m_demoMode) {
            enterPercent = 90;
        }
        if (QRandomGenerator::global()->bounded(100) < enterPercent) {
            it->occupied = !it->occupied;
        }
        if (m_demoMode && zoneId != 2 && zoneId != 6 && zoneId != 9) {
            it->occupied = true;
        }
    }
}

void Simulator::applyControl()
{
    QSqlQuery pol(Database::instance().db());
    pol.exec("SELECT type, threshold, start_time, end_time, brightness, delay_sec"
             " FROM policies WHERE enabled=1");
    double luxThreshold = 0.0;
    double luxCap = 100.0;
    int delaySec = 120;
    bool scheduleActive = false;
    int scheduleBrightness = 0;

    const QTime now = QTime::currentTime();
    while (pol.next()) {
        const QString type = pol.value(0).toString();
        if (type == "lux") {
            luxThreshold = pol.value(1).toDouble();
            luxCap = pol.value(4).toInt();
        } else if (type == "delay") {
            delaySec = pol.value(5).toInt();
        } else if (type == "schedule") {
            const QTime start = QTime::fromString(pol.value(2).toString(), "HH:mm");
            const QTime end = QTime::fromString(pol.value(3).toString(), "HH:mm");
            bool active = false;
            if (start <= end) {
                active = (now >= start && now < end);
            } else {
                active = (now >= start || now < end); // 跨零点
            }
            if (active) {
                scheduleActive = true;
                scheduleBrightness = qMax(scheduleBrightness, pol.value(4).toInt());
            }
        }
    }

    QSqlQuery lamps(Database::instance().db());
    lamps.exec("SELECT id, zone_id, rated_power, dimmable, online, is_on,"
               " brightness, mode FROM lamps");

    struct LampRow {
        int id; int zoneId; double power; bool dimmable; bool online;
        int isOn; int brightness; QString mode;
    };
    QVector<LampRow> rows;
    while (lamps.next()) {
        LampRow r;
        r.id = lamps.value(0).toInt();
        r.zoneId = lamps.value(1).toInt();
        r.power = lamps.value(2).toDouble();
        r.dimmable = lamps.value(3).toInt() == 1;
        r.online = lamps.value(4).toInt() == 1;
        r.isOn = lamps.value(5).toInt();
        r.brightness = lamps.value(6).toInt();
        r.mode = lamps.value(7).toString();
        rows.append(r);
    }

    QSqlQuery update(Database::instance().db());
    update.prepare("UPDATE lamps SET is_on=?, brightness=? WHERE id=?");

    m_currentPowerW = 0.0;
    m_onlineCount = 0;
    m_onCount = 0;
    m_lampCount = rows.size();

    for (const LampRow &r : rows) {
        if (!r.online) {
            if (r.isOn) {
                update.bindValue(0, 0);
                update.bindValue(1, 0);
                update.bindValue(2, r.id);
                update.exec();
            }
            continue;
        }
        ++m_onlineCount;

        int brightness = r.brightness;
        if (r.mode == "auto") {
            const ZoneState zs = m_zones.value(r.zoneId);
            int target = 0;

            if (scheduleActive) {
                target = scheduleBrightness;
            }
            if (zs.occupied && luxThreshold > 0.0 && zs.lux < luxThreshold) {
                const double deficit = (luxThreshold - zs.lux) / luxThreshold;
                target = qMax(target, int(35.0 + deficit * 65.0));
                target = qMin(target, int(luxCap));
            }
            if (zs.occupied) {
                m_lastOccupied[r.zoneId] = QDateTime::currentDateTime();
            } else if (!scheduleActive) {
                const QDateTime last = m_lastOccupied.value(r.zoneId);
                if (!last.isValid()
                    || last.secsTo(QDateTime::currentDateTime()) >= delaySec) {
                    target = 0;
                } else {
                    target = m_lastBrightness.value(r.id, target);
                }
            }
            if (!r.dimmable) {
                target = (target > 0) ? 100 : 0;
            }
            target = qBound(0, target, 100);
            m_lastBrightness[r.id] = target;

            if (target != r.brightness) {
                update.bindValue(0, target > 0 ? 1 : 0);
                update.bindValue(1, target);
                update.bindValue(2, r.id);
                update.exec();
                brightness = target;
            }
        }

        if (brightness > 0) {
            ++m_onCount;
            m_currentPowerW += r.power * brightness / 100.0;
        }
    }
}

void Simulator::accumulateEnergy(double seconds)
{
    const double hours = seconds / 3600.0;

    QSqlQuery q(Database::instance().db());
    q.exec("SELECT id, zone_id, rated_power, brightness, online FROM lamps");
    while (q.next()) {
        const int zoneId = q.value(1).toInt();
        const double power = q.value(2).toDouble();
        const int brightness = q.value(3).toInt();
        const bool online = q.value(4).toInt() == 1;
        if (!online) {
            continue;
        }
        const double actual = power * brightness / 100.0 / 1000.0 * hours;
        const bool occupied = m_zones.value(zoneId).occupied;
        const double baseline = power * (occupied ? 1.0 : 0.25) / 1000.0 * hours;

        m_zoneEnergy[zoneId] += actual;
        m_zoneBaseline[zoneId] += baseline;
        m_todayEnergy += actual;
        m_todayBaseline += baseline;
    }
}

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

void Simulator::triggerRandomFault()
{
    if (m_demoMode) {
        return; // 演示模式不随机制造故障，避免截图时状态跳变
    }
    if (QRandomGenerator::global()->bounded(100000) >= 3) {
        return;
    }
    QSqlQuery q(Database::instance().db());
    q.exec("SELECT id FROM lamps WHERE online=1 ORDER BY RANDOM() LIMIT 1");
    if (q.next()) {
        simulateFault(q.value(0).toInt());
    }
}

void Simulator::simulateFault(int lampId)
{
    QSqlQuery info(Database::instance().db());
    info.prepare("SELECT l.name, z.name, z.id FROM lamps l JOIN zones z ON z.id=l.zone_id"
                 " WHERE l.id=?");
    info.addBindValue(lampId);
    info.exec();
    if (!info.next()) {
        return;
    }
    const QString lampName = info.value(0).toString();
    const QString zoneName = info.value(1).toString();
    const int zoneId = info.value(2).toInt();

    QSqlQuery update(Database::instance().db());
    update.prepare("UPDATE lamps SET online=0, is_on=0, brightness=0 WHERE id=?");
    update.addBindValue(lampId);
    update.exec();

    const QString message = QStringLiteral("%1 %2 通讯中断，请检查驱动电源")
                                .arg(zoneName, lampName);
    QSqlQuery alarm(Database::instance().db());
    alarm.prepare("INSERT INTO alarms(zone_id, level, message, created_at, acknowledged)"
                  " VALUES(?,?,?,?,0)");
    alarm.addBindValue(zoneId);
    alarm.addBindValue(QStringLiteral("故障"));
    alarm.addBindValue(message);
    alarm.addBindValue(Database::nowText());
    alarm.exec();

    Database::writeLog(QStringLiteral("system"), QStringLiteral("设备告警"), message);
    emit alarmRaised(message);
}

void Simulator::setLampManual(int lampId, bool on, int brightness)
{
    if (!on) {
        brightness = 0;
    }
    QSqlQuery q(Database::instance().db());
    q.prepare("UPDATE lamps SET mode='manual', is_on=?, brightness=? WHERE id=?");
    q.addBindValue(brightness > 0 ? 1 : 0);
    q.addBindValue(brightness);
    q.addBindValue(lampId);
    q.exec();
    emit dataChanged();
}

void Simulator::setLampAuto(int lampId)
{
    QSqlQuery q(Database::instance().db());
    q.prepare("UPDATE lamps SET mode='auto' WHERE id=?");
    q.addBindValue(lampId);
    q.exec();
    emit dataChanged();
}

void Simulator::setZoneManual(int zoneId, bool on)
{
    QSqlQuery q(Database::instance().db());
    q.prepare("UPDATE lamps SET mode='manual', is_on=?, brightness=?"
              " WHERE zone_id=? AND online=1");
    q.addBindValue(on ? 1 : 0);
    q.addBindValue(on ? 100 : 0);
    q.addBindValue(zoneId);
    q.exec();
    emit dataChanged();
}

void Simulator::setZoneBrightness(int zoneId, int brightness)
{
    brightness = qBound(0, brightness, 100);

    QSqlQuery lamps(Database::instance().db());
    lamps.prepare("SELECT id, dimmable FROM lamps WHERE zone_id=? AND online=1");
    lamps.addBindValue(zoneId);
    lamps.exec();

    QSqlQuery update(Database::instance().db());
    update.prepare("UPDATE lamps SET mode='manual', is_on=?, brightness=? WHERE id=?");
    while (lamps.next()) {
        const bool dimmable = lamps.value(1).toInt() == 1;
        const int value = dimmable ? brightness : (brightness > 0 ? 100 : 0);
        update.bindValue(0, value > 0 ? 1 : 0);
        update.bindValue(1, value);
        update.bindValue(2, lamps.value(0).toInt());
        update.exec();
    }
    emit dataChanged();
}

void Simulator::setZoneAuto(int zoneId)
{
    QSqlQuery q(Database::instance().db());
    q.prepare("UPDATE lamps SET mode='auto' WHERE zone_id=?");
    q.addBindValue(zoneId);
    q.exec();
    emit dataChanged();
}