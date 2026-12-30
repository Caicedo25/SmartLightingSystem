#ifndef DASHBOARD_H
#define DASHBOARD_H

#include <QVector>
#include <QWidget>

class Simulator;
class LightingMapWidget;
class QComboBox;
class QLabel;
class QSlider;
class QTableWidget;
class QPushButton;
class QTimer;

// 实时监控首页：统计卡片 + 平面图 + 区域控制 + 最新告警
class DashboardPage : public QWidget
{
    Q_OBJECT
public:
    explicit DashboardPage(Simulator *simulator, QWidget *parent = nullptr);

    void setUser(const QString &user) { m_user = user; }
    void refresh();

protected:
    // 让亮度滑块"点哪到哪"，而不是每次只翻一页
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void onZoneChanged(int index);
    void onRoomClicked(int zoneId);
    void applyOn();
    void applyOff();
    void applyAuto();
    void applyBrightness();
    void onBrightnessChanged(int value);

private:
    int currentZoneId() const;
    void reloadZoneCombo();
    void pushBrightness(bool writeLog);

    Simulator *m_sim = nullptr;
    QString m_user;
    QVector<int> m_zoneIds;   // 已加载的区域 id 集合，用于发现区域增删

    QLabel *m_onlineValue = nullptr;
    QLabel *m_onValue = nullptr;
    QLabel *m_powerValue = nullptr;
    QLabel *m_energyValue = nullptr;
    QLabel *m_savingValue = nullptr;

    LightingMapWidget *m_map = nullptr;
    QComboBox *m_zoneCombo = nullptr;
    QLabel *m_zoneName = nullptr;
    QLabel *m_luxLabel = nullptr;
    QLabel *m_occLabel = nullptr;
    QLabel *m_modeLabel = nullptr;
    QSlider *m_brightness = nullptr;
    QLabel *m_brightnessValue = nullptr;
    QPushButton *m_onButton = nullptr;
    QPushButton *m_offButton = nullptr;
    QPushButton *m_autoButton = nullptr;
    QTableWidget *m_alarmTable = nullptr;
    QTimer *m_dragTimer = nullptr;      // 拖动过程中的合并下发定时器
    bool m_syncingSlider = false;       // 刷新回填滑块时屏蔽用户输入回调
};

#endif // DASHBOARD_H