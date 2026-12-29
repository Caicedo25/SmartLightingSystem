#ifndef DEVICESPAGE_H
#define DEVICESPAGE_H

#include <QWidget>

class Simulator;
class LampTableModel;
class QTableView;
class QTableWidget;

// 区域与灯具管理：增删改查、模拟故障、手动开关
class DevicesPage : public QWidget
{
    Q_OBJECT
public:
    explicit DevicesPage(Simulator *simulator, QWidget *parent = nullptr);
    void setUser(const QString &user) { m_user = user; }
    void refresh();

private slots:
    void addZone();
    void removeZone();
    void addLamp();
    void editLamp();
    void removeLamp();
    void simulateFault();
    void repairLamp();
    void toggleLamp();
    void showAllZones();
    void onZoneSelected();

private:
    int selectedZoneId() const;
    int selectedLampId() const;
    void refreshLamps();

    Simulator *m_sim = nullptr;
    QString m_user;
    QTableWidget *m_zoneTable = nullptr;
    QTableView *m_lampView = nullptr;
    LampTableModel *m_lampModel = nullptr;
    int m_filterZone = 0; // 0 表示全部区域
};

#endif // DEVICESPAGE_H