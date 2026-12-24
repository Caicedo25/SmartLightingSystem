#include "energypage.h"

#include "../core/database.h"
#include "../core/simulator.h"
#include "charts.h"

#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QScrollBar>
#include <QSqlQuery>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QVariant>

namespace {
QFrame *summaryCard(const QString &title, QLabel **value, const QString &color)
{
    QFrame *card = new QFrame;
    card->setObjectName("statCard");
    QVBoxLayout *layout = new QVBoxLayout(card);
    layout->setContentsMargins(14, 10, 14, 10);
    layout->setSpacing(3);
    QLabel *caption = new QLabel(title, card);
    caption->setStyleSheet("color: #7b8896; font-size: 10px;");
    layout->addWidget(caption);
    QLabel *number = new QLabel("0", card);
    number->setStyleSheet(QStringLiteral("color: %1; font-size: 19px; font-weight: bold;")
                              .arg(color));
    layout->addWidget(number);
    *value = number;
    return card;
}
}

EnergyPage::EnergyPage(Simulator *simulator, QWidget *parent)
    : QWidget(parent)
    , m_sim(simulator)
{
    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    QHBoxLayout *header = new QHBoxLayout;
    QLabel *title = new QLabel(QStringLiteral("能耗分析"), this);
    title->setStyleSheet("font-size: 16px; font-weight: bold; color: #22313f;");
    header->addWidget(title);
    header->addStretch();
    QLabel *rangeLabel = new QLabel(QStringLiteral("统计区间"), this);
    rangeLabel->setStyleSheet("color: #7b8896; font-size: 10px;");
    header->addWidget(rangeLabel);
    m_range = new QComboBox(this);
    m_range->addItem(QStringLiteral("近 7 天"), 7);
    m_range->addItem(QStringLiteral("近 14 天"), 14);
    m_range->addItem(QStringLiteral("近 30 天"), 30);
    m_range->setCurrentIndex(1);
    m_range->setMinimumWidth(110);
    header->addWidget(m_range);
    root->addLayout(header);

    QHBoxLayout *cards = new QHBoxLayout;
    cards->setSpacing(10);
    cards->addWidget(summaryCard(QStringLiteral("今日能耗"), &m_todayEnergy, "#7a5af8"));
    cards->addWidget(summaryCard(QStringLiteral("今日基准能耗"), &m_todayBaseline, "#8b98a5"));
    cards->addWidget(summaryCard(QStringLiteral("今日节能率"), &m_todaySaving, "#1f8a70"));
    cards->addWidget(summaryCard(QStringLiteral("区间平均节能率"), &m_rangeSaving, "#2f9e8f"));
    root->addLayout(cards);

    QHBoxLayout *charts = new QHBoxLayout;
    charts->setSpacing(10);
    m_barChart = new BarChartWidget(this);
    m_barChart->setTitle(QStringLiteral("今日各区域能耗"));
    m_lineChart = new LineChartWidget(this);
    m_lineChart->setTitle(QStringLiteral("每日总能耗趋势"));
    charts->addWidget(m_barChart, 1);
    charts->addWidget(m_lineChart, 1);
    root->addLayout(charts, 1);

    m_table = new QTableWidget(0, 5, this);
    m_table->setHorizontalHeaderLabels(
        {QStringLiteral("日期"), QStringLiteral("实际能耗(kWh)"),
         QStringLiteral("基准能耗(kWh)"), QStringLiteral("节约电量(kWh)"),
         QStringLiteral("节能率")});
    m_table->verticalHeader()->setVisible(false);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setAlternatingRowColors(true);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_table->setFixedHeight(170);
    root->addWidget(m_table);

    connect(m_range, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &EnergyPage::onRangeChanged);

    refresh();
}

void EnergyPage::onRangeChanged()
{
    refresh();
}

// 今日取内存实时数据，历史查 energy_daily 表
void EnergyPage::refresh()
{
    // 定时刷新时保留表格滚动位置
    const int keepScroll = m_table->verticalScrollBar()->value();

    const int days = m_range->currentData().toInt();
    const QDate today = QDate::currentDate();

    const double energy = m_sim->todayEnergyKwh();
    const double baseline = m_sim->todayBaselineKwh();
    m_todayEnergy->setText(QStringLiteral("%1 kWh").arg(energy, 0, 'f', 2));
    m_todayBaseline->setText(QStringLiteral("%1 kWh").arg(baseline, 0, 'f', 2));
    m_todaySaving->setText(QStringLiteral("%1%").arg(m_sim->savingRate(), 0, 'f', 1));

    // 今日各区域
    QStringList zoneLabels;
    QVector<double> zoneValues;
    QSqlQuery zoneQuery(Database::instance().db());
    zoneQuery.prepare("SELECT z.id, z.name FROM zones z ORDER BY z.floor, z.id");
    zoneQuery.exec();
    while (zoneQuery.next()) {
        zoneLabels.append(zoneQuery.value(1).toString());
        zoneValues.append(m_sim->todayZoneEnergy(zoneQuery.value(0).toInt()));
    }
    m_barChart->setData(zoneLabels, zoneValues);

    // 区间趋势
    QStringList dayLabels;
    QVector<double> dayValues;
    double rangeEnergy = 0.0;
    double rangeBaseline = 0.0;
    m_table->setRowCount(0);

    QSqlQuery dayQuery(Database::instance().db());
    dayQuery.prepare("SELECT day, SUM(energy), SUM(baseline) FROM energy_daily"
                     " WHERE day>=? GROUP BY day ORDER BY day");
    dayQuery.addBindValue(today.addDays(-(days - 1)).toString("yyyy-MM-dd"));
    dayQuery.exec();
    while (dayQuery.next()) {
        const QString day = dayQuery.value(0).toString();
        double e = dayQuery.value(1).toDouble();
        double b = dayQuery.value(2).toDouble();
        // 今日一行改用 Simulator 实时值，与首页保持一致
        if (day == today.toString("yyyy-MM-dd")) {
            e = m_sim->todayEnergyKwh();
            b = m_sim->todayBaselineKwh();
        }
        dayLabels.append(day.mid(5));
        dayValues.append(e);
        rangeEnergy += e;
        rangeBaseline += b;

        const int row = m_table->rowCount();
        m_table->insertRow(row);
        m_table->setItem(row, 0, new QTableWidgetItem(day));
        m_table->setItem(row, 1, new QTableWidgetItem(QString::number(e, 'f', 3)));
        m_table->setItem(row, 2, new QTableWidgetItem(QString::number(b, 'f', 3)));
        m_table->setItem(row, 3, new QTableWidgetItem(QString::number(qMax(0.0, b - e), 'f', 3)));
        const double rate = b > 0.0001 ? (b - e) / b * 100.0 : 0.0;
        QTableWidgetItem *rateItem = new QTableWidgetItem(
            QStringLiteral("%1%").arg(qBound(0.0, rate, 100.0), 0, 'f', 1));
        rateItem->setForeground(QColor("#1f8a70"));
        m_table->setItem(row, 4, rateItem);
    }
    m_lineChart->setData(dayLabels, dayValues);
    m_rangeSaving->setText(
        QStringLiteral("%1%").arg(rangeBaseline > 0.0001
                                      ? qBound(0.0, (rangeBaseline - rangeEnergy) / rangeBaseline * 100.0, 100.0)
                                      : 0.0, 0, 'f', 1));
    m_table->verticalScrollBar()->setValue(keepScroll);
}