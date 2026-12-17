#ifndef CHARTS_H
#define CHARTS_H

#include <QVector>
#include <QWidget>

// 轻量自绘柱状图，避免依赖 QtCharts
class BarChartWidget : public QWidget
{
    Q_OBJECT
public:
    explicit BarChartWidget(QWidget *parent = nullptr);
    void setData(const QStringList &labels, const QVector<double> &values,
                 const QString &unit = QStringLiteral("kWh"));
    void setTitle(const QString &title);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QStringList m_labels;
    QVector<double> m_values;
    QString m_unit;
    QString m_title;
};

// 折线面积图
class LineChartWidget : public QWidget
{
    Q_OBJECT
public:
    explicit LineChartWidget(QWidget *parent = nullptr);
    void setData(const QStringList &labels, const QVector<double> &values,
                 const QString &unit = QStringLiteral("kWh"));
    void setTitle(const QString &title);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QStringList m_labels;
    QVector<double> m_values;
    QString m_unit;
    QString m_title;
};

#endif // CHARTS_H