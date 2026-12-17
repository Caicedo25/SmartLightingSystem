#ifndef LIGHTINGMAP_H
#define LIGHTINGMAP_H

#include <QVector>
#include <QWidget>

struct RoomInfo {
    int id = 0;
    QString name;
    int floor = 1;
    double lux = 0;
    bool occupied = false;
    int lampCount = 0;
    int onCount = 0;
    int onlineCount = 0;
    int avgBrightness = 0;
};

// 自绘楼层平面图：房间、光照、人体状态与灯具发光效果
class LightingMapWidget : public QWidget
{
    Q_OBJECT
public:
    explicit LightingMapWidget(QWidget *parent = nullptr);

    void setRooms(const QVector<RoomInfo> &rooms);
    void setSelectedZone(int zoneId);
    int selectedZone() const { return m_selectedZone; }

signals:
    void roomClicked(int zoneId);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    QRect roomRect(int index) const;
    int roomIndexAt(const QPoint &pos) const;

    QVector<RoomInfo> m_rooms;
    int m_selectedZone = -1;
};

#endif // LIGHTINGMAP_H