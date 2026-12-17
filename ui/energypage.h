#ifndef ENERGYPAGE_H
#define ENERGYPAGE_H

#include <QWidget>

class Simulator;
class BarChartWidget;
class LineChartWidget;
class QComboBox;
class QLabel;
class QTableWidget;

// 能耗分析：今日/区间汇总、区域柱状图、趋势折线图与明细表
class EnergyPage : public QWidget
{
    Q_OBJECT
public:
    explicit EnergyPage(Simulator *simulator, QWidget *parent = nullptr);
    void refresh();

private slots:
    void onRangeChanged();

private:
    Simulator *m_sim = nullptr;
    QComboBox *m_range = nullptr;
    QLabel *m_todayEnergy = nullptr;
    QLabel *m_todayBaseline = nullptr;
    QLabel *m_todaySaving = nullptr;
    QLabel *m_rangeSaving = nullptr;
    BarChartWidget *m_barChart = nullptr;
    LineChartWidget *m_lineChart = nullptr;
    QTableWidget *m_table = nullptr;
};

#endif // ENERGYPAGE_H