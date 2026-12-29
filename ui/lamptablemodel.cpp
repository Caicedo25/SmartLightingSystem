#include "lamptablemodel.h"

#include "../core/database.h"

#include <QColor>
#include <QSqlQuery>
#include <QVariant>

LampTableModel::LampTableModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

void LampTableModel::setZoneFilter(int zoneId)
{
    if (m_zoneFilter == zoneId) {
        return;
    }
    m_zoneFilter = zoneId;
    beginResetModel();
    m_rows = fetchRows();
    endResetModel();
}

QVector<LampTableModel::Row> LampTableModel::fetchRows() const
{
    QString sql = "SELECT l.id, l.zone_id, l.name, z.name, l.rated_power, l.dimmable,"
                  " l.online, l.is_on, l.brightness, l.mode FROM lamps l"
                  " JOIN zones z ON z.id=l.zone_id";
    // 0 表示全部区域，否则只查选中区域的灯具
    if (m_zoneFilter > 0) {
        sql += QStringLiteral(" WHERE l.zone_id=%1").arg(m_zoneFilter);
    }
    sql += " ORDER BY z.floor, z.id, l.id";

    QVector<Row> rows;
    QSqlQuery q(Database::instance().db());
    q.exec(sql);
    while (q.next()) {
        Row row;
        row.id = q.value(0).toInt();
        row.zoneId = q.value(1).toInt();
        row.name = q.value(2).toString();
        row.zone = q.value(3).toString();
        row.power = q.value(4).toDouble();
        row.dimmable = q.value(5).toInt() == 1;
        row.online = q.value(6).toInt() == 1;
        row.on = q.value(7).toInt() == 1;
        row.brightness = q.value(8).toInt();
        row.mode = q.value(9).toString();
        rows.append(row);
    }
    return rows;
}

bool LampTableModel::sameColumns(const Row &a, const Row &b)
{
    return a.id == b.id && a.zoneId == b.zoneId && a.name == b.name && a.zone == b.zone
           && qFuzzyCompare(a.power + 1.0, b.power + 1.0) && a.dimmable == b.dimmable
           && a.online == b.online && a.on == b.on && a.brightness == b.brightness
           && a.mode == b.mode;
}

void LampTableModel::reload()
{
    const QVector<Row> rows = fetchRows();

    // 行集合一致时只刷新变化的单元格，保留选中行和滚动位置
    bool sameIds = rows.size() == m_rows.size();
    if (sameIds) {
        for (int i = 0; i < rows.size(); ++i) {
            if (rows.at(i).id != m_rows.at(i).id) {
                sameIds = false;
                break;
            }
        }
    }

    if (!sameIds) {
        beginResetModel();
        m_rows = rows;
        endResetModel();
        return;
    }

    for (int row = 0; row < rows.size(); ++row) {
        if (sameColumns(rows.at(row), m_rows.at(row))) {
            continue;
        }
        m_rows[row] = rows.at(row);
        emit dataChanged(index(row, 0), index(row, ColCount - 1));
    }
}

int LampTableModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

int LampTableModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColCount;
}

int LampTableModel::lampIdAt(int row) const
{
    if (row < 0 || row >= m_rows.size()) {
        return 0;
    }
    return m_rows.at(row).id;
}

int LampTableModel::zoneIdAt(int row) const
{
    if (row < 0 || row >= m_rows.size()) {
        return 0;
    }
    return m_rows.at(row).zoneId;
}

int LampTableModel::rowOfLamp(int lampId) const
{
    for (int row = 0; row < m_rows.size(); ++row) {
        if (m_rows.at(row).id == lampId) {
            return row;
        }
    }
    return -1;
}

QVariant LampTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size()) {
        return QVariant();
    }
    const Row &row = m_rows.at(index.row());

    if (role == Qt::TextAlignmentRole) {
        return QVariant(int(Qt::AlignLeft | Qt::AlignVCenter));
    }

    if (role == Qt::UserRole) {
        return row.id;
    }

    if (role == Qt::ForegroundRole) {
        switch (index.column()) {
        case ColOnline:
            return QColor(row.online ? "#1f8a70" : "#e76f51");
        case ColState:
            return QColor(row.on ? "#e9a23b" : "#8b98a5");
        default:
            break;
        }
    }

    if (role != Qt::DisplayRole) {
        return QVariant();
    }

    switch (index.column()) {
    case ColName:      return row.name;
    case ColZone:      return row.zone;
    case ColPower:     return QStringLiteral("%1 W").arg(row.power);
    case ColDimmable:  return row.dimmable ? QStringLiteral("支持") : QStringLiteral("否");
    case ColOnline:    return row.online ? QStringLiteral("在线") : QStringLiteral("离线");
    case ColState:     return row.on ? QStringLiteral("开启") : QStringLiteral("关闭");
    case ColBrightness:return QStringLiteral("%1%").arg(row.brightness);
    case ColMode:
        return row.mode == QStringLiteral("manual") ? QStringLiteral("手动")
                                                    : QStringLiteral("自动");
    default:
        return QVariant();
    }
}

QVariant LampTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole) {
        return QVariant();
    }
    if (orientation == Qt::Vertical) {
        return section + 1;
    }
    static const char *titles[ColCount] = {"名称", "区域", "功率", "调光",
                                           "在线", "状态", "亮度", "模式"};
    if (section < 0 || section >= ColCount) {
        return QVariant();
    }
    return QString::fromUtf8(titles[section]);
}