#include "lightingmap.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>

LightingMapWidget::LightingMapWidget(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(620, 380);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setCursor(Qt::PointingHandCursor);
}

void LightingMapWidget::setRooms(const QVector<RoomInfo> &rooms)
{
    m_rooms = rooms;
    if (m_selectedZone < 0 && !rooms.isEmpty()) {
        m_selectedZone = rooms.first().id;
    }
    update();
}

void LightingMapWidget::setSelectedZone(int zoneId)
{
    m_selectedZone = zoneId;
    update();
}

// 按索引计算房间矩形：默认 3 列，区域超过 9 个时自动扩成 4 列，
// 否则新增的区域会被排到控件外面、点不到也看不见
QRect LightingMapWidget::roomRect(int index) const
{
    const int count = qMax(1, m_rooms.size());
    const int cols = (count <= 9) ? 3 : 4;
    const int rows = (count + cols - 1) / cols;
    const int margin = 14;
    const int header = 30;
    const int cellW = (width() - margin * (cols + 1)) / cols;
    const int cellH = (height() - header - margin * (rows + 1)) / rows;
    const int row = index / cols;
    const int col = index % cols;
    return QRect(margin + col * (cellW + margin),
                 header + margin + row * (cellH + margin), cellW, cellH);
}

int LightingMapWidget::roomIndexAt(const QPoint &pos) const
{
    for (int i = 0; i < m_rooms.size(); ++i) {
        if (roomRect(i).contains(pos)) {
            return i;
        }
    }
    return -1;
}

// 点中房间即更新选中并发 roomClicked(zoneId) 给首页控制区
void LightingMapWidget::mousePressEvent(QMouseEvent *event)
{
    const int index = roomIndexAt(event->pos());
    if (index >= 0) {
        m_selectedZone = m_rooms[index].id;
        emit roomClicked(m_selectedZone);
        update();
    }
    QWidget::mousePressEvent(event);
}

void LightingMapWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), QColor("#f4f7fb"));

    QFont headerFont = font();
    headerFont.setPointSize(10);
    headerFont.setBold(true);
    p.setFont(headerFont);
    p.setPen(QColor("#22313f"));
    p.drawText(QRect(16, 6, width() - 32, 22), Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("实训楼A · 照明与人员分布"));

    QFont small = font();
    small.setPointSize(8);
    p.setFont(small);

    for (int i = 0; i < m_rooms.size(); ++i) {
        const RoomInfo &room = m_rooms[i];
        const QRect r = roomRect(i);
        const bool selected = room.id == m_selectedZone;

        QPainterPath path;
        path.addRoundedRect(r, 10, 10);
        p.setPen(QPen(selected ? QColor("#2f9e8f") : QColor("#dfe6ee"), selected ? 2.2 : 1));
        p.setBrush(selected ? QColor("#eefbf8") : Qt::white);
        p.drawPath(path);

        QFont nameFont = font();
        nameFont.setPointSize(9);
        nameFont.setBold(true);
        p.setFont(nameFont);
        p.setPen(QColor("#22313f"));
        p.drawText(r.adjusted(12, 8, -90, -r.height() + 30),
                   Qt::AlignLeft | Qt::AlignVCenter, room.name);

        // 有人/无人状态
        const QRect pill(r.right() - 62, r.top() + 9, 50, 18);
        p.setPen(Qt::NoPen);
        p.setBrush(room.occupied ? QColor("#e6f7f2") : QColor("#f1f3f6"));
        p.drawRoundedRect(pill, 9, 9);
        p.setPen(room.occupied ? QColor("#1f8a70") : QColor("#8b98a5"));
        p.setFont(small);
        p.drawText(pill, Qt::AlignCenter, room.occupied ? QStringLiteral("有人")
                                                        : QStringLiteral("无人"));

        p.setPen(QColor("#7b8896"));
        p.drawText(r.adjusted(12, 30, -12, 0), Qt::AlignLeft | Qt::AlignTop,
                   QStringLiteral("%1 lx").arg(room.lux, 0, 'f', 0));

        // 灯具：最多绘制 4 个
        const int drawCount = qMin(4, room.lampCount);
        const int cy = r.bottom() - 30;
        const int spacing = 44;
        const int startX = r.center().x() - (drawCount - 1) * spacing / 2;
        for (int k = 0; k < drawCount; ++k) {
            const bool on = k < room.onCount;
            const bool offline = k >= room.onlineCount;
            const QPointF center(startX + k * spacing, cy);

            if (on) {
                QRadialGradient glow(center, 26);
                glow.setColorAt(0.0, QColor(255, 205, 92, 120));
                glow.setColorAt(1.0, QColor(255, 205, 92, 0));
                p.setPen(Qt::NoPen);
                p.setBrush(glow);
                p.drawEllipse(center, 26, 26);
            }

            p.setPen(QPen(offline ? QColor("#e76f51") : QColor("#c7d1dc"), 1.2));
            p.setBrush(offline ? QColor("#ffe8e2")
                               : (on ? QColor("#ffd166") : QColor("#e9edf2")));
            p.drawEllipse(center, 8, 8);
            if (!offline && !on) {
                p.setPen(QPen(QColor("#b7c2ce"), 1));
                p.drawLine(center + QPointF(-3, 0), center + QPointF(3, 0));
            }
        }

        p.setFont(small);
        p.setPen(QColor("#8b98a5"));
        p.drawText(r.adjusted(12, 0, -12, -8), Qt::AlignRight | Qt::AlignBottom,
                   QStringLiteral("%1/%2 开启").arg(room.onCount).arg(room.lampCount));
    }

    // 图例
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#ffd166"));
    p.drawEllipse(QPoint(20, height() - 12), 5, 5);
    p.setPen(QColor("#6b7a89"));
    p.drawText(QRect(30, height() - 22, 60, 20), Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("已开启"));
    p.setBrush(QColor("#e9edf2"));
    p.setPen(Qt::NoPen);
    p.drawEllipse(QPoint(96, height() - 12), 5, 5);
    p.setPen(QColor("#6b7a89"));
    p.drawText(QRect(106, height() - 22, 60, 20), Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("已关闭"));
    p.setBrush(QColor("#ffe8e2"));
    p.setPen(QPen(QColor("#e76f51"), 1));
    p.drawEllipse(QPoint(172, height() - 12), 5, 5);
    p.setPen(QColor("#6b7a89"));
    p.drawText(QRect(182, height() - 22, 80, 20), Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("离线"));
}