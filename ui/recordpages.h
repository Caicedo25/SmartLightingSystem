#ifndef RECORDPAGES_H
#define RECORDPAGES_H

#include <QWidget>

class QComboBox;
class QLineEdit;
class QTableWidget;

// 告警中心
class AlarmPage : public QWidget
{
    Q_OBJECT
public:
    explicit AlarmPage(QWidget *parent = nullptr);
    void setUser(const QString &user) { m_user = user; }
    void refresh();

private slots:
    void acknowledgeSelected();
    void acknowledgeAll();

private:
    QString m_user;
    QComboBox *m_filter = nullptr;
    QTableWidget *m_table = nullptr;
};

// 操作日志
class LogPage : public QWidget
{
    Q_OBJECT
public:
    explicit LogPage(QWidget *parent = nullptr);
    void refresh();

private:
    QLineEdit *m_search = nullptr;
    QTableWidget *m_table = nullptr;
};

// 用户管理（仅管理员）
class UserPage : public QWidget
{
    Q_OBJECT
public:
    explicit UserPage(QWidget *parent = nullptr);
    void setCurrentUser(const QString &user) { m_currentUser = user; }
    void refresh();

private slots:
    void addUser();
    void resetPassword();
    void removeUser();
    void toggleEnabled();

private:
    int selectedUserId() const;

    QString m_currentUser;
    QTableWidget *m_table = nullptr;
};

#endif // RECORDPAGES_H