#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>

class Simulator;
class QLabel;
class QPushButton;
class QStackedWidget;
class QTimer;
class DashboardPage;
class DevicesPage;
class PolicyPage;
class EnergyPage;
class AlarmPage;
class LogPage;
class UserPage;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(const QString &userName, const QString &role,
                        QWidget *parent = nullptr);

    void setPage(int index);
    int pageCount() const;
    QStackedWidget *stack() const { return m_stack; }

private slots:
    void updateClock();
    void onTick();
    void onNavClicked(int index);
    void refreshCurrentPage();

private:
    void buildUi();
    void applyStyle();

    QString m_userName;
    QString m_role;
    Simulator *m_sim = nullptr;
    int m_tickSeq = 0;
    QStackedWidget *m_stack = nullptr;
    QLabel *m_clockLabel = nullptr;
    QLabel *m_userLabel = nullptr;
    QTimer *m_clockTimer = nullptr;
    QList<QPushButton *> m_navButtons;

    DashboardPage *m_dashboard = nullptr;
    DevicesPage *m_devices = nullptr;
    PolicyPage *m_policies = nullptr;
    EnergyPage *m_energy = nullptr;
    AlarmPage *m_alarms = nullptr;
    LogPage *m_logs = nullptr;
    UserPage *m_users = nullptr;
};

#endif // MAINWINDOW_H