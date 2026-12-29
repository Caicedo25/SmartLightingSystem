#include "database.h"

#include <QCryptographicHash>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QSqlError>
#include <QSqlQuery>
#include <QTime>
#include <QVariant>

Database &Database::instance()
{
    static Database db;
    return db;
}

// 密码加固定盐后做 SHA-256，不存明文
QString Database::hashPassword(const QString &plain)
{
    return QString::fromLatin1(
        QCryptographicHash::hash(("smartlight:" + plain).toUtf8(),
                                 QCryptographicHash::Sha256).toHex());
}

QString Database::nowText()
{
    return QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");
}

// 打开 SQLite、开启外键约束，并自动建表与灌入演示数据
bool Database::open(const QString &filePath)
{
    QFileInfo info(filePath);
    QDir().mkpath(info.absolutePath());

    m_db = QSqlDatabase::addDatabase("QSQLITE");
    m_db.setDatabaseName(filePath);
    if (!m_db.open()) {
        m_lastError = m_db.lastError().text();
        return false;
    }

    QSqlQuery pragma(m_db);
    pragma.exec("PRAGMA foreign_keys = ON");

    createSchema();
    seedIfEmpty();
    return true;
}

// 建 7 张表：users / zones / lamps / policies / energy_daily / alarms / logs
void Database::createSchema()
{
    QSqlQuery q(m_db);
    q.exec("CREATE TABLE IF NOT EXISTS users ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "username TEXT UNIQUE NOT NULL,"
           "password TEXT NOT NULL,"
           "role TEXT NOT NULL,"
           "enabled INTEGER NOT NULL DEFAULT 1,"
           "created_at TEXT NOT NULL)");

    q.exec("CREATE TABLE IF NOT EXISTS zones ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "name TEXT NOT NULL,"
           "building TEXT NOT NULL,"
           "floor INTEGER NOT NULL,"
           "area REAL NOT NULL,"
           "description TEXT DEFAULT '')");

    q.exec("CREATE TABLE IF NOT EXISTS lamps ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "zone_id INTEGER NOT NULL,"
           "name TEXT NOT NULL,"
           "rated_power REAL NOT NULL,"
           "dimmable INTEGER NOT NULL DEFAULT 1,"
           "online INTEGER NOT NULL DEFAULT 1,"
           "is_on INTEGER NOT NULL DEFAULT 0,"
           "brightness INTEGER NOT NULL DEFAULT 0,"
           "mode TEXT NOT NULL DEFAULT 'auto',"
           "FOREIGN KEY(zone_id) REFERENCES zones(id) ON DELETE CASCADE)");

    q.exec("CREATE TABLE IF NOT EXISTS policies ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "name TEXT NOT NULL,"
           "type TEXT NOT NULL,"
           "zone_id INTEGER NOT NULL DEFAULT 0,"
           "threshold REAL NOT NULL DEFAULT 0,"
           "start_time TEXT NOT NULL DEFAULT '00:00',"
           "end_time TEXT NOT NULL DEFAULT '00:00',"
           "brightness INTEGER NOT NULL DEFAULT 100,"
           "delay_sec INTEGER NOT NULL DEFAULT 120,"
           "enabled INTEGER NOT NULL DEFAULT 1,"
           "description TEXT DEFAULT '')");

    q.exec("CREATE TABLE IF NOT EXISTS energy_daily ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "zone_id INTEGER NOT NULL,"
           "day TEXT NOT NULL,"
           "energy REAL NOT NULL DEFAULT 0,"
           "baseline REAL NOT NULL DEFAULT 0,"
           "UNIQUE(zone_id, day),"
           "FOREIGN KEY(zone_id) REFERENCES zones(id) ON DELETE CASCADE)");

    q.exec("CREATE TABLE IF NOT EXISTS alarms ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "zone_id INTEGER NOT NULL DEFAULT 0,"
           "level TEXT NOT NULL,"
           "message TEXT NOT NULL,"
           "created_at TEXT NOT NULL,"
           "acknowledged INTEGER NOT NULL DEFAULT 0)");

    q.exec("CREATE TABLE IF NOT EXISTS logs ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "username TEXT NOT NULL,"
           "action TEXT NOT NULL,"
           "detail TEXT NOT NULL,"
           "created_at TEXT NOT NULL)");
}

// 仅当 users 表为空时灌入演示数据，避免覆盖用户改动
void Database::seedIfEmpty()
{
    QSqlQuery check(m_db);
    check.exec("SELECT COUNT(*) FROM users");
    if (check.next() && check.value(0).toInt() > 0) {
        return;
    }

    // 事务：初始化要么全部成功，要么全部回滚
    m_db.transaction();

    QSqlQuery u(m_db);
    u.prepare("INSERT INTO users(username, password, role, enabled, created_at)"
              " VALUES(?,?,?,?,?)");
    u.bindValue(0, "admin");
    u.bindValue(1, hashPassword("123456"));
    u.bindValue(2, QStringLiteral("管理员"));
    u.bindValue(3, 1);
    u.bindValue(4, nowText());
    u.exec();

    u.bindValue(0, "operator");
    u.bindValue(1, hashPassword("123456"));
    u.bindValue(2, QStringLiteral("操作员"));
    u.bindValue(3, 1);
    u.bindValue(4, nowText());
    u.exec();

    struct ZoneSeed { const char *name; int floor; double area; const char *desc; };
    const ZoneSeed zones[] = {
        { "一层大厅", 1, 120, "主入口与接待区，人员流动大" },
        { "一层走廊", 1, 60, "连接大厅与办公区" },
        { "一层办公区", 1, 95, "行政与辅导员办公" },
        { "二层办公区", 2, 95, "软件教研室" },
        { "二层会议室", 2, 70, "项目评审与讨论" },
        { "二层走廊", 2, 60, "公共通道" },
        { "三层研发区", 3, 110, "学生创新实验室" },
        { "三层休息区", 3, 55, "茶水与休息" },
        { "三层走廊", 3, 60, "公共通道" }
    };

    QSqlQuery z(m_db);
    z.prepare("INSERT INTO zones(name, building, floor, area, description) VALUES(?,?,?,?,?)");
    for (const ZoneSeed &s : zones) {
        z.bindValue(0, QString::fromUtf8(s.name));
        z.bindValue(1, QStringLiteral("实训楼A"));
        z.bindValue(2, s.floor);
        z.bindValue(3, s.area);
        z.bindValue(4, QString::fromUtf8(s.desc));
        z.exec();
    }

    struct LampSeed { int zone; const char *name; double power; bool dimmable; };
    QList<LampSeed> lamps;
    lamps << LampSeed{1, "大厅吊灯 A", 48, true}
          << LampSeed{1, "大厅吊灯 B", 48, true}
          << LampSeed{1, "大厅射灯 C", 24, true}
          << LampSeed{2, "走廊灯 A", 18, false}
          << LampSeed{2, "走廊灯 B", 18, false}
          << LampSeed{2, "走廊灯 C", 18, false}
          << LampSeed{3, "办公灯 A", 36, true}
          << LampSeed{3, "办公灯 B", 36, true}
          << LampSeed{3, "办公灯 C", 36, true}
          << LampSeed{3, "办公灯 D", 36, true}
          << LampSeed{4, "办公灯 A", 36, true}
          << LampSeed{4, "办公灯 B", 36, true}
          << LampSeed{4, "办公灯 C", 36, true}
          << LampSeed{4, "办公灯 D", 36, true}
          << LampSeed{5, "会议灯 A", 36, true}
          << LampSeed{5, "会议灯 B", 36, true}
          << LampSeed{5, "投影补光", 24, true}
          << LampSeed{6, "走廊灯 A", 18, false}
          << LampSeed{6, "走廊灯 B", 18, false}
          << LampSeed{6, "走廊灯 C", 18, false}
          << LampSeed{7, "研发灯 A", 36, true}
          << LampSeed{7, "研发灯 B", 36, true}
          << LampSeed{7, "研发灯 C", 36, true}
          << LampSeed{7, "研发灯 D", 36, true}
          << LampSeed{8, "休息区灯 A", 24, true}
          << LampSeed{8, "休息区灯 B", 24, true}
          << LampSeed{9, "走廊灯 A", 18, false}
          << LampSeed{9, "走廊灯 B", 18, false}
          << LampSeed{9, "走廊灯 C", 18, false};

    QSqlQuery l(m_db);
    l.prepare("INSERT INTO lamps(zone_id, name, rated_power, dimmable) VALUES(?,?,?,?)");
    for (const LampSeed &s : lamps) {
        l.bindValue(0, s.zone);
        l.bindValue(1, QString::fromUtf8(s.name));
        l.bindValue(2, s.power);
        l.bindValue(3, s.dimmable ? 1 : 0);
        l.exec();
    }

    QSqlQuery p(m_db);
    p.prepare("INSERT INTO policies(name, type, zone_id, threshold, start_time, end_time,"
              " brightness, delay_sec, enabled, description) VALUES(?,?,?,?,?,?,?,?,?,?)");
    struct PolicySeed {
        const char *name; const char *type; int zone; double threshold;
        const char *start; const char *end; int brightness; int delay; bool enabled;
        const char *desc;
    };
    const PolicySeed policies[] = {
        { "光感自动调光", "lux", 0, 450, "00:00", "00:00", 80, 120, true,
          "自然光照度高于阈值时关灯，低于阈值时按差值调光" },
        { "走廊夜间值守", "schedule", 0, 0, "22:00", "06:00", 25, 0, true,
          "夜间保留 25% 亮度，保障监控与安全" },
        { "午休节能", "schedule", 0, 0, "12:00", "13:30", 20, 0, true,
          "午休时段统一降至 20% 亮度" },
        { "人体感应延时", "delay", 0, 0, "00:00", "00:00", 0, 180, true,
          "无人后延时 180 秒关灯，避免频繁开关" }
    };
    for (const PolicySeed &s : policies) {
        p.bindValue(0, QString::fromUtf8(s.name));
        p.bindValue(1, s.type);
        p.bindValue(2, s.zone);
        p.bindValue(3, s.threshold);
        p.bindValue(4, s.start);
        p.bindValue(5, s.end);
        p.bindValue(6, s.brightness);
        p.bindValue(7, s.delay);
        p.bindValue(8, s.enabled ? 1 : 0);
        p.bindValue(9, QString::fromUtf8(s.desc));
        p.exec();
    }

    // 生成近 14 天历史能耗，便于能耗分析页面直接展示趋势
    QSqlQuery zoneQuery(m_db);
    zoneQuery.exec("SELECT id, (SELECT SUM(rated_power) FROM lamps WHERE zone_id=zones.id)"
                   " FROM zones");
    QList<QPair<int, double>> zonePower;
    while (zoneQuery.next()) {
        zonePower.append(qMakePair(zoneQuery.value(0).toInt(),
                                   zoneQuery.value(1).toDouble()));
    }

    QSqlQuery e(m_db);
    e.prepare("INSERT INTO energy_daily(zone_id, day, energy, baseline) VALUES(?,?,?,?)");
    for (int d = 13; d >= 1; --d) {
        const QString day = QDate::currentDate().addDays(-d).toString("yyyy-MM-dd");
        for (const auto &zp : zonePower) {
            const double baseline = zp.second * 10.0 / 1000.0;
            const double ratio = 0.34 + QRandomGenerator::global()->bounded(20) / 100.0;
            e.bindValue(0, zp.first);
            e.bindValue(1, day);
            e.bindValue(2, baseline * ratio);
            e.bindValue(3, baseline);
            e.exec();
        }
    }

    // 今日凌晨至启动前的能耗，保证首次打开就有可分析的当日数据
    const QString today = QDate::currentDate().toString("yyyy-MM-dd");
    for (const auto &zp : zonePower) {
        const double baseline = zp.second * 10.0 / 1000.0;
        e.bindValue(0, zp.first);
        e.bindValue(1, today);
        e.bindValue(2, baseline * 0.46);
        e.bindValue(3, baseline * 0.55);
        e.exec();
    }

    QSqlQuery a(m_db);
    a.prepare("INSERT INTO alarms(zone_id, level, message, created_at, acknowledged)"
              " VALUES(?,?,?,?,?)");
    a.bindValue(0, 5);
    a.bindValue(1, QStringLiteral("警告"));
    a.bindValue(2, QStringLiteral("二层会议室 会议灯 B 驱动电流异常"));
    a.bindValue(3, QDateTime::currentDateTime().addSecs(-1800).toString("yyyy-MM-dd HH:mm:ss"));
    a.bindValue(4, 0);
    a.exec();
    a.bindValue(0, 2);
    a.bindValue(1, QStringLiteral("提示"));
    a.bindValue(2, QStringLiteral("一层走廊 光照传感器数据抖动，已自动滤波"));
    a.bindValue(3, QDateTime::currentDateTime().addSecs(-7200).toString("yyyy-MM-dd HH:mm:ss"));
    a.bindValue(4, 1);
    a.exec();

    writeLog("system", "初始化", "创建数据库并写入演示区域、灯具与策略");

    struct LogSeed { const char *user; const char *action; const char *detail; int ago; };
    const LogSeed demoLogs[] = {
        { "admin", "登录", "登录系统成功", 86400 },
        { "admin", "控制策略", "新增策略：光感自动调光", 76000 },
        { "operator", "手动控制", "开启区域：一层办公区", 70000 },
        { "admin", "设备管理", "编辑灯具：会议灯 B", 61000 },
        { "admin", "告警处理", "确认告警 ID=1", 50000 },
        { "operator", "手动控制", "关闭区域：二层走廊", 36000 },
        { "admin", "控制策略", "更新策略：午休节能", 20000 },
        { "admin", "用户管理", "重置密码 ID=2", 9000 }
    };
    QSqlQuery logQuery(m_db);
    logQuery.prepare("INSERT INTO logs(username, action, detail, created_at) VALUES(?,?,?,?)");
    for (const LogSeed &item : demoLogs) {
        logQuery.bindValue(0, QString::fromUtf8(item.user));
        logQuery.bindValue(1, QString::fromUtf8(item.action));
        logQuery.bindValue(2, QString::fromUtf8(item.detail));
        logQuery.bindValue(3, QDateTime::currentDateTime().addSecs(-item.ago)
                                    .toString("yyyy-MM-dd HH:mm:ss"));
        logQuery.exec();
    }

    m_db.commit();
}

void Database::writeLog(const QString &user, const QString &action, const QString &detail)
{
    QSqlQuery q(Database::instance().db());
    q.prepare("INSERT INTO logs(username, action, detail, created_at) VALUES(?,?,?,?)");
    q.addBindValue(user);
    q.addBindValue(action);
    q.addBindValue(detail);
    q.addBindValue(nowText());
    q.exec();
}