#ifndef DATABASE_H
#define DATABASE_H

#include <QSqlDatabase>
#include <QString>

// SQLite 数据访问单例：负责建库、建表、初始数据与操作日志
class Database
{
public:
    static Database &instance();

    bool open(const QString &filePath);
    QSqlDatabase db() const { return m_db; }
    QString lastError() const { return m_lastError; }

    static QString hashPassword(const QString &plain);
    static QString nowText();

    // 写入一条操作日志（用户名、动作、详情）
    static void writeLog(const QString &user, const QString &action, const QString &detail);

private:
    Database() = default;
    void createSchema();
    void seedIfEmpty();

    QSqlDatabase m_db;
    QString m_lastError;
};

#endif // DATABASE_H