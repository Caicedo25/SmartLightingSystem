#ifndef LAMPTABLEMODEL_H
#define LAMPTABLEMODEL_H

#include <QAbstractTableModel>
#include <QString>
#include <QVector>

// 灯具台账的 Model/View 数据模型：
// 直接对应 lamps 表，只对发生变化的行发 dataChanged，
// 视图的选中行与滚动位置不会因为每秒刷新而丢失。
class LampTableModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Column {
        ColName = 0,
        ColZone,
        ColPower,
        ColDimmable,
        ColOnline,
        ColState,
        ColBrightness,
        ColMode,
        ColCount
    };

    explicit LampTableModel(QObject *parent = nullptr);

    void setZoneFilter(int zoneId);   // 0 表示全部区域
    void reload();

    int lampIdAt(int row) const;
    int rowOfLamp(int lampId) const;
    int zoneIdAt(int row) const;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;

private:
    struct Row {
        int id = 0;
        int zoneId = 0;
        QString name;
        QString zone;
        double power = 0.0;
        bool dimmable = true;
        bool online = false;
        bool on = false;
        int brightness = 0;
        QString mode;
    };

    QVector<Row> fetchRows() const;
    static bool sameColumns(const Row &a, const Row &b);

    QVector<Row> m_rows;
    int m_zoneFilter = 0;
};

#endif // LAMPTABLEMODEL_H