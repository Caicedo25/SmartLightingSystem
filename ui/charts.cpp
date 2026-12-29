#include "charts.h"

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>

// 将最大值向上凑为 1/2/5 x 10^n，使 Y 轴刻度整齐
static double niceMaximum(double value)
{
    if (value <= 0.0) {
        return 1.0;
    }
    const double exponent = qPow(10.0, qFloor(qLn(value) / qLn(10.0)));
    const double fraction = value / exponent;
    double nice = 1.0;
    if (fraction <= 1.0) nice = 1.0;
    else if (fraction <= 2.0) nice = 2.0;
    else if (fraction <= 5.0) nice = 5.0;
    else nice = 10.0;
    return nice * exponent;
}

BarChartWidget::BarChartWidget(QWidget *parent)
    : QWidget(parent)
{
    setMinimumHeight(220);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

// 仅缓存数据并申请重绘，实际绘制在 paintEvent 中完成
void BarChartWidget::setData(const QStringList &labels, const QVector<double> &values,
                             const QString &unit)
{
    m_labels = labels;
    m_values = values;
    m_unit = unit;
    update();
}

void BarChartWidget::setTitle(const QString &title)
{
    m_title = title;
    update();
}

void BarChartWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), Qt::white);

    const int left = 54;
    const int right = 18;
    const int top = 38;
    const int bottom = 42;
    const QRect plot(left, top, width() - left - right, height() - top - bottom);

    p.setPen(QColor("#22313f"));
    QFont titleFont = font();
    titleFont.setPointSize(10);
    titleFont.setBold(true);
    p.setFont(titleFont);
    p.drawText(QRect(18, 8, width() - 36, 24), Qt::AlignLeft | Qt::AlignVCenter, m_title);

    if (m_values.isEmpty()) {
        p.setPen(QColor("#9aa7b4"));
        p.drawText(plot, Qt::AlignCenter, QStringLiteral("暂无数据"));
        return;
    }

    double maxValue = 0.0;
    for (double v : m_values) {
        maxValue = qMax(maxValue, v);
    }
    maxValue = niceMaximum(maxValue * 1.15);

    p.setFont(QFont(font().family(), 8));
    for (int i = 0; i <= 4; ++i) {
        const int y = plot.bottom() - plot.height() * i / 4;
        p.setPen(QColor("#eef1f5"));
        p.drawLine(plot.left(), y, plot.right(), y);
        p.setPen(QColor("#8b98a5"));
        const double tick = maxValue * i / 4.0;
        const int decimals = maxValue < 1.0 ? 2 : (maxValue < 10.0 ? 1 : 0);
        p.drawText(QRect(4, y - 9, left - 10, 18), Qt::AlignRight | Qt::AlignVCenter,
                   QString::number(tick, 'f', decimals));
    }

    const int count = m_values.size();
    const double slot = double(plot.width()) / count;
    const double barWidth = qMin(38.0, slot * 0.55);
    for (int i = 0; i < count; ++i) {
        const double h = m_values[i] / maxValue * plot.height();
        QRectF bar(plot.left() + slot * i + (slot - barWidth) / 2,
                   plot.bottom() - h, barWidth, h);
        QLinearGradient gradient(bar.topLeft(), bar.bottomLeft());
        gradient.setColorAt(0.0, QColor("#4cc9b0"));
        gradient.setColorAt(1.0, QColor("#2f9e8f"));
        p.setPen(Qt::NoPen);
        p.setBrush(gradient);
        p.drawRoundedRect(bar, 5, 5);

        p.setPen(QColor("#5b6b7b"));
        QString label = m_labels.value(i);
        if (label.size() > 6) {
            label = label.left(6);
        }
        p.drawText(QRectF(plot.left() + slot * i, plot.bottom() + 6, slot, 20),
                   Qt::AlignHCenter | Qt::AlignTop, label);
    }
}

LineChartWidget::LineChartWidget(QWidget *parent)
    : QWidget(parent)
{
    setMinimumHeight(220);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

// 同上：更新数据后触发重绘
void LineChartWidget::setData(const QStringList &labels, const QVector<double> &values,
                              const QString &unit)
{
    m_labels = labels;
    m_values = values;
    m_unit = unit;
    update();
}

void LineChartWidget::setTitle(const QString &title)
{
    m_title = title;
    update();
}

void LineChartWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), Qt::white);

    const int left = 54;
    const int right = 24;
    const int top = 38;
    const int bottom = 42;
    const QRect plot(left, top, width() - left - right, height() - top - bottom);

    QFont titleFont = font();
    titleFont.setPointSize(10);
    titleFont.setBold(true);
    p.setFont(titleFont);
    p.setPen(QColor("#22313f"));
    p.drawText(QRect(18, 8, width() - 36, 24), Qt::AlignLeft | Qt::AlignVCenter, m_title);

    if (m_values.size() < 2) {
        p.setPen(QColor("#9aa7b4"));
        p.drawText(plot, Qt::AlignCenter, QStringLiteral("暂无数据"));
        return;
    }

    double maxValue = 0.0;
    for (double v : m_values) {
        maxValue = qMax(maxValue, v);
    }
    maxValue = niceMaximum(maxValue * 1.15);

    p.setFont(QFont(font().family(), 8));
    for (int i = 0; i <= 4; ++i) {
        const int y = plot.bottom() - plot.height() * i / 4;
        p.setPen(QColor("#eef1f5"));
        p.drawLine(plot.left(), y, plot.right(), y);
        p.setPen(QColor("#8b98a5"));
        const double tick = maxValue * i / 4.0;
        const int decimals = maxValue < 1.0 ? 2 : (maxValue < 10.0 ? 1 : 0);
        p.drawText(QRect(4, y - 9, left - 10, 18), Qt::AlignRight | Qt::AlignVCenter,
                   QString::number(tick, 'f', decimals));
    }

    const int count = m_values.size();
    QVector<QPointF> points;
    for (int i = 0; i < count; ++i) {
        const double x = plot.left() + plot.width() * i / double(count - 1);
        const double y = plot.bottom() - m_values[i] / maxValue * plot.height();
        points.append(QPointF(x, y));
    }

    QPainterPath area;
    area.moveTo(points.first().x(), plot.bottom());
    for (const QPointF &pt : points) {
        area.lineTo(pt);
    }
    area.lineTo(points.last().x(), plot.bottom());
    area.closeSubpath();
    QLinearGradient fill(0, plot.top(), 0, plot.bottom());
    fill.setColorAt(0.0, QColor(76, 201, 176, 90));
    fill.setColorAt(1.0, QColor(76, 201, 176, 10));
    p.setPen(Qt::NoPen);
    p.setBrush(fill);
    p.drawPath(area);

    QPainterPath line;
    line.moveTo(points.first());
    for (int i = 1; i < points.size(); ++i) {
        line.lineTo(points[i]);
    }
    p.setPen(QPen(QColor("#2f9e8f"), 2.2));
    p.setBrush(Qt::NoBrush);
    p.drawPath(line);

    p.setBrush(Qt::white);
    for (const QPointF &pt : points) {
        p.setPen(QPen(QColor("#2f9e8f"), 2));
        p.drawEllipse(pt, 3.2, 3.2);
    }

    p.setPen(QColor("#5b6b7b"));
    const int step = qMax(1, count / 7);
    for (int i = 0; i < count; i += step) {
        p.drawText(QRectF(points[i].x() - 28, plot.bottom() + 6, 56, 18),
                   Qt::AlignHCenter | Qt::AlignTop, m_labels.value(i));
    }
}