#include "devicespage.h"

#include "../core/database.h"
#include "../core/simulator.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollBar>
#include <QSqlQuery>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QVariant>

namespace {

class ZoneDialog : public QDialog
{
public:
    explicit ZoneDialog(QWidget *parent = nullptr) : QDialog(parent)
    {
        setWindowTitle(QStringLiteral("新增区域"));
        setFixedWidth(360);
        QFormLayout *layout = new QFormLayout(this);
        m_name = new QLineEdit(this);
        m_building = new QLineEdit(QStringLiteral("实训楼A"), this);
        m_floor = new QSpinBox(this);
        m_floor->setRange(-2, 20);
        m_floor->setValue(1);
        m_area = new QDoubleSpinBox(this);
        m_area->setRange(5, 2000);
        m_area->setValue(80);
        m_area->setSuffix(QStringLiteral(" m²"));
        m_desc = new QLineEdit(this);
        layout->addRow(QStringLiteral("区域名称"), m_name);
        layout->addRow(QStringLiteral("所属楼栋"), m_building);
        layout->addRow(QStringLiteral("楼层"), m_floor);
        layout->addRow(QStringLiteral("面积"), m_area);
        layout->addRow(QStringLiteral("备注"), m_desc);
        QDialogButtonBox *box = new QDialogButtonBox(
            QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        box->button(QDialogButtonBox::Ok)->setText(QStringLiteral("保存"));
        box->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
        connect(box, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
        layout->addRow(box);
    }

    QString name() const { return m_name->text().trimmed(); }
    QString building() const { return m_building->text().trimmed(); }
    int floor() const { return m_floor->value(); }
    double area() const { return m_area->value(); }
    QString description() const { return m_desc->text().trimmed(); }

private:
    QLineEdit *m_name = nullptr;
    QLineEdit *m_building = nullptr;
    QSpinBox *m_floor = nullptr;
    QDoubleSpinBox *m_area = nullptr;
    QLineEdit *m_desc = nullptr;
};

class LampDialog : public QDialog
{
public:
    explicit LampDialog(QWidget *parent = nullptr) : QDialog(parent)
    {
        setWindowTitle(QStringLiteral("灯具信息"));
        setFixedWidth(360);
        QFormLayout *layout = new QFormLayout(this);
        m_name = new QLineEdit(this);
        m_zone = new QComboBox(this);
        QSqlQuery q(Database::instance().db());
        q.exec("SELECT id, name FROM zones ORDER BY floor, id");
        while (q.next()) {
            m_zone->addItem(q.value(1).toString(), q.value(0).toInt());
        }
        m_power = new QDoubleSpinBox(this);
        m_power->setRange(3, 500);
        m_power->setValue(36);
        m_power->setSuffix(QStringLiteral(" W"));
        m_dimmable = new QCheckBox(QStringLiteral("支持 0-100% 调光"), this);
        m_dimmable->setChecked(true);

        layout->addRow(QStringLiteral("灯具名称"), m_name);
        layout->addRow(QStringLiteral("所属区域"), m_zone);
        layout->addRow(QStringLiteral("额定功率"), m_power);
        layout->addRow(QString(), m_dimmable);

        QDialogButtonBox *box = new QDialogButtonBox(
            QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        box->button(QDialogButtonBox::Ok)->setText(QStringLiteral("保存"));
        box->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
        connect(box, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
        layout->addRow(box);
    }

    void setValues(const QString &name, int zoneId, double power, bool dimmable)
    {
        m_name->setText(name);
        const int index = m_zone->findData(zoneId);
        if (index >= 0) m_zone->setCurrentIndex(index);
        m_power->setValue(power);
        m_dimmable->setChecked(dimmable);
    }

    QString name() const { return m_name->text().trimmed(); }
    int zoneId() const { return m_zone->currentData().toInt(); }
    double power() const { return m_power->value(); }
    bool dimmable() const { return m_dimmable->isChecked(); }

private:
    QLineEdit *m_name = nullptr;
    QComboBox *m_zone = nullptr;
    QDoubleSpinBox *m_power = nullptr;
    QCheckBox *m_dimmable = nullptr;
};

QTableWidget *createTable(const QStringList &headers)
{
    QTableWidget *table = new QTableWidget(0, headers.size());
    table->setHorizontalHeaderLabels(headers);
    table->verticalHeader()->setVisible(false);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setAlternatingRowColors(true);
    table->horizontalHeader()->setStretchLastSection(true);
    // 表头与单元格统一左对齐；默认表头居中，会和左对齐的内容错开一截
    table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    return table;
}

} // namespace

DevicesPage::DevicesPage(Simulator *simulator, QWidget *parent)
    : QWidget(parent)
    , m_sim(simulator)
{
    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    QLabel *title = new QLabel(QStringLiteral("设备管理"), this);
    title->setStyleSheet("font-size: 16px; font-weight: bold; color: #22313f;");
    root->addWidget(title);

    QLabel *sub = new QLabel(
        QStringLiteral("维护楼层区域与灯具台账，支持模拟故障和手动开关，修改会实时同步到监控页。"),
        this);
    sub->setStyleSheet("color: #8b98a5; font-size: 10px;");
    root->addWidget(sub);

    QHBoxLayout *body = new QHBoxLayout;
    body->setSpacing(12);

    // 左侧区域
    QVBoxLayout *zoneLayout = new QVBoxLayout;
    zoneLayout->setSpacing(6);
    QLabel *zoneTitle = new QLabel(QStringLiteral("楼层区域"), this);
    zoneTitle->setStyleSheet("font-weight: bold; color: #22313f;");
    zoneLayout->addWidget(zoneTitle);

    m_zoneTable = createTable({QStringLiteral("区域"), QStringLiteral("楼层"),
                               QStringLiteral("面积"), QStringLiteral("备注")});
    m_zoneTable->setColumnWidth(0, 120);
    m_zoneTable->setColumnWidth(1, 58);
    m_zoneTable->setColumnWidth(2, 80);
    zoneLayout->addWidget(m_zoneTable, 1);

    QHBoxLayout *zoneButtons = new QHBoxLayout;
    QPushButton *addZoneButton = new QPushButton(QStringLiteral("新增区域"), this);
    QPushButton *removeZoneButton = new QPushButton(QStringLiteral("删除区域"), this);
    QPushButton *allZoneButton = new QPushButton(QStringLiteral("显示全部灯具"), this);
    addZoneButton->setObjectName("primaryButton");
    removeZoneButton->setObjectName("ghostButton");
    allZoneButton->setObjectName("ghostButton");
    zoneButtons->addWidget(addZoneButton);
    zoneButtons->addWidget(removeZoneButton);
    zoneButtons->addWidget(allZoneButton);
    zoneLayout->addLayout(zoneButtons);
    body->addLayout(zoneLayout, 3);

    // 右侧灯具
    QVBoxLayout *lampLayout = new QVBoxLayout;
    lampLayout->setSpacing(6);
    QLabel *lampTitle = new QLabel(QStringLiteral("灯具台账"), this);
    lampTitle->setStyleSheet("font-weight: bold; color: #22313f;");
    lampLayout->addWidget(lampTitle);

    m_lampTable = createTable({QStringLiteral("名称"), QStringLiteral("区域"),
                               QStringLiteral("功率"), QStringLiteral("调光"),
                               QStringLiteral("在线"), QStringLiteral("状态"),
                               QStringLiteral("亮度"), QStringLiteral("模式")});
    m_lampTable->setColumnWidth(0, 110);
    m_lampTable->setColumnWidth(1, 100);
    m_lampTable->setColumnWidth(2, 66);
    m_lampTable->setColumnWidth(3, 58);
    m_lampTable->setColumnWidth(4, 58);
    m_lampTable->setColumnWidth(5, 60);
    m_lampTable->setColumnWidth(6, 62);
    lampLayout->addWidget(m_lampTable, 1);

    QHBoxLayout *lampButtons = new QHBoxLayout;
    QPushButton *addLampButton = new QPushButton(QStringLiteral("新增灯具"), this);
    QPushButton *editLampButton = new QPushButton(QStringLiteral("编辑"), this);
    QPushButton *removeLampButton = new QPushButton(QStringLiteral("删除"), this);
    QPushButton *toggleButton = new QPushButton(QStringLiteral("开/关"), this);
    QPushButton *faultButton = new QPushButton(QStringLiteral("模拟故障"), this);
    QPushButton *repairButton = new QPushButton(QStringLiteral("恢复在线"), this);
    addLampButton->setObjectName("primaryButton");
    for (QPushButton *b : {editLampButton, removeLampButton, toggleButton,
                           faultButton, repairButton}) {
        b->setObjectName("ghostButton");
    }
    lampButtons->addWidget(addLampButton);
    lampButtons->addWidget(editLampButton);
    lampButtons->addWidget(removeLampButton);
    lampButtons->addWidget(toggleButton);
    lampButtons->addStretch();
    lampButtons->addWidget(faultButton);
    lampButtons->addWidget(repairButton);
    lampLayout->addLayout(lampButtons);
    body->addLayout(lampLayout, 5);

    root->addLayout(body, 1);

    connect(addZoneButton, &QPushButton::clicked, this, &DevicesPage::addZone);
    connect(removeZoneButton, &QPushButton::clicked, this, &DevicesPage::removeZone);
    connect(allZoneButton, &QPushButton::clicked, this, &DevicesPage::showAllZones);
    connect(addLampButton, &QPushButton::clicked, this, &DevicesPage::addLamp);
    connect(editLampButton, &QPushButton::clicked, this, &DevicesPage::editLamp);
    connect(removeLampButton, &QPushButton::clicked, this, &DevicesPage::removeLamp);
    connect(toggleButton, &QPushButton::clicked, this, &DevicesPage::toggleLamp);
    connect(faultButton, &QPushButton::clicked, this, &DevicesPage::simulateFault);
    connect(repairButton, &QPushButton::clicked, this, &DevicesPage::repairLamp);
    connect(m_zoneTable, &QTableWidget::itemSelectionChanged,
            this, &DevicesPage::onZoneSelected);
    connect(m_sim, &Simulator::dataChanged, this, [this]() { refreshLamps(); });

    refresh();
}

void DevicesPage::refresh()
{
    const int keepZone = m_filterZone;

    QSqlQuery zones(Database::instance().db());
    zones.exec("SELECT id, name, floor, area, description FROM zones ORDER BY floor, id");
    m_zoneTable->setRowCount(0);
    while (zones.next()) {
        const int row = m_zoneTable->rowCount();
        m_zoneTable->insertRow(row);
        QTableWidgetItem *name = new QTableWidgetItem(zones.value(1).toString());
        // 单元格隐藏保存数据库主键，显示文本仍为区域名
        name->setData(Qt::UserRole, zones.value(0).toInt());
        m_zoneTable->setItem(row, 0, name);
        m_zoneTable->setItem(row, 1, new QTableWidgetItem(
                                 QStringLiteral("%1F").arg(zones.value(2).toInt())));
        m_zoneTable->setItem(row, 2, new QTableWidgetItem(
                                 QStringLiteral("%1 m²").arg(zones.value(3).toDouble(), 0, 'f', 0)));
        m_zoneTable->setItem(row, 3, new QTableWidgetItem(zones.value(4).toString()));
    }

    // 重建后恢复区域选中，区域已被删除则回到“全部灯具”
    m_filterZone = 0;
    if (keepZone > 0) {
        for (int row = 0; row < m_zoneTable->rowCount(); ++row) {
            if (m_zoneTable->item(row, 0)->data(Qt::UserRole).toInt() == keepZone) {
                m_zoneTable->blockSignals(true);
                m_zoneTable->selectRow(row);
                m_zoneTable->blockSignals(false);
                m_filterZone = keepZone;
                break;
            }
        }
    }
    refreshLamps();
}

void DevicesPage::refreshLamps()
{
    // 记住选中灯具与滚动位置，重建后还原，避免每秒刷新把用户的选择冲掉
    const int keepLamp = selectedLampId();
    const int keepScroll = m_lampTable->verticalScrollBar()->value();

    QString sql = "SELECT l.id, l.name, z.name, l.rated_power, l.dimmable,"
                  " l.online, l.is_on, l.brightness, l.mode FROM lamps l"
                  " JOIN zones z ON z.id=l.zone_id";
    // 0 表示全部区域，否则只查选中区域的灯具
    if (m_filterZone > 0) {
        sql += QStringLiteral(" WHERE l.zone_id=%1").arg(m_filterZone);
    }
    sql += " ORDER BY z.floor, z.id, l.id";

    QSqlQuery lamps(Database::instance().db());
    lamps.exec(sql);
    m_lampTable->setRowCount(0);
    while (lamps.next()) {
        const int row = m_lampTable->rowCount();
        m_lampTable->insertRow(row);
        QTableWidgetItem *name = new QTableWidgetItem(lamps.value(1).toString());
        name->setData(Qt::UserRole, lamps.value(0).toInt());
        m_lampTable->setItem(row, 0, name);
        m_lampTable->setItem(row, 1, new QTableWidgetItem(lamps.value(2).toString()));
        m_lampTable->setItem(row, 2, new QTableWidgetItem(
                                 QStringLiteral("%1 W").arg(lamps.value(3).toDouble())));
        m_lampTable->setItem(row, 3, new QTableWidgetItem(
                                 lamps.value(4).toInt() ? QStringLiteral("支持")
                                                        : QStringLiteral("否")));

        const bool online = lamps.value(5).toInt() == 1;
        QTableWidgetItem *onlineItem = new QTableWidgetItem(
            online ? QStringLiteral("在线") : QStringLiteral("离线"));
        onlineItem->setForeground(QColor(online ? "#1f8a70" : "#e76f51"));
        m_lampTable->setItem(row, 4, onlineItem);

        const bool on = lamps.value(6).toInt() == 1;
        QTableWidgetItem *stateItem = new QTableWidgetItem(
            on ? QStringLiteral("开启") : QStringLiteral("关闭"));
        stateItem->setForeground(QColor(on ? "#e9a23b" : "#8b98a5"));
        m_lampTable->setItem(row, 5, stateItem);

        m_lampTable->setItem(row, 6, new QTableWidgetItem(
                                 QStringLiteral("%1%").arg(lamps.value(7).toInt())));
        m_lampTable->setItem(row, 7, new QTableWidgetItem(
                                 lamps.value(8).toString() == "manual"
                                     ? QStringLiteral("手动") : QStringLiteral("自动")));
    }

    if (keepLamp > 0) {
        for (int row = 0; row < m_lampTable->rowCount(); ++row) {
            if (m_lampTable->item(row, 0)->data(Qt::UserRole).toInt() == keepLamp) {
                m_lampTable->blockSignals(true);
                m_lampTable->selectRow(row);
                m_lampTable->blockSignals(false);
                break;
            }
        }
    }
    m_lampTable->verticalScrollBar()->setValue(keepScroll);
}

int DevicesPage::selectedZoneId() const
{
    const int row = m_zoneTable->currentRow();
    if (row < 0) return 0;
    return m_zoneTable->item(row, 0)->data(Qt::UserRole).toInt();
}

int DevicesPage::selectedLampId() const
{
    const int row = m_lampTable->currentRow();
    if (row < 0) return 0;
    return m_lampTable->item(row, 0)->data(Qt::UserRole).toInt();
}

void DevicesPage::onZoneSelected()
{
    if (m_zoneTable->currentRow() < 0) {
        return;
    }
    m_filterZone = selectedZoneId();
    refreshLamps();
}

void DevicesPage::showAllZones()
{
    m_filterZone = 0;
    m_zoneTable->clearSelection();
    refreshLamps();
}

void DevicesPage::addZone()
{
    ZoneDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    if (dialog.name().isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("提示"), QStringLiteral("区域名称不能为空"));
        return;
    }
    QSqlQuery q(Database::instance().db());
    q.prepare("INSERT INTO zones(name, building, floor, area, description) VALUES(?,?,?,?,?)");
    q.addBindValue(dialog.name());
    q.addBindValue(dialog.building());
    q.addBindValue(dialog.floor());
    q.addBindValue(dialog.area());
    q.addBindValue(dialog.description());
    q.exec();
    Database::writeLog(m_user, QStringLiteral("区域管理"),
                       QStringLiteral("新增区域：%1").arg(dialog.name()));
    refresh();
}

void DevicesPage::removeZone()
{
    const int zoneId = selectedZoneId();
    if (zoneId <= 0) {
        QMessageBox::information(this, QStringLiteral("提示"), QStringLiteral("请先选择区域"));
        return;
    }
    if (QMessageBox::question(this, QStringLiteral("删除区域"),
                              QStringLiteral("删除区域会同时删除其下灯具与能耗记录，确定继续？"))
        != QMessageBox::Yes) {
        return;
    }
    // 区域专属策略随区域一起删除，避免留下指向已删区域的“孤儿策略”
    QSqlQuery policyClean(Database::instance().db());
    policyClean.prepare("DELETE FROM policies WHERE zone_id=?");
    policyClean.addBindValue(zoneId);
    policyClean.exec();

    QSqlQuery q(Database::instance().db());
    q.prepare("DELETE FROM zones WHERE id=?");
    q.addBindValue(zoneId);
    q.exec();
    Database::writeLog(m_user, QStringLiteral("区域管理"),
                       QStringLiteral("删除区域 ID=%1").arg(zoneId));
    m_filterZone = 0;
    refresh();
}

void DevicesPage::addLamp()
{
    LampDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    if (dialog.name().isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("提示"), QStringLiteral("灯具名称不能为空"));
        return;
    }
    if (dialog.zoneId() <= 0) {
        QMessageBox::warning(this, QStringLiteral("提示"),
                             QStringLiteral("请先在左侧新增区域，再添加灯具"));
        return;
    }
    QSqlQuery q(Database::instance().db());
    q.prepare("INSERT INTO lamps(zone_id, name, rated_power, dimmable) VALUES(?,?,?,?)");
    q.addBindValue(dialog.zoneId());
    q.addBindValue(dialog.name());
    q.addBindValue(dialog.power());
    q.addBindValue(dialog.dimmable() ? 1 : 0);
    q.exec();
    Database::writeLog(m_user, QStringLiteral("设备管理"),
                       QStringLiteral("新增灯具：%1").arg(dialog.name()));
    refreshLamps();
}

void DevicesPage::editLamp()
{
    const int lampId = selectedLampId();
    if (lampId <= 0) {
        QMessageBox::information(this, QStringLiteral("提示"), QStringLiteral("请先选择灯具"));
        return;
    }
    QSqlQuery info(Database::instance().db());
    info.prepare("SELECT name, zone_id, rated_power, dimmable FROM lamps WHERE id=?");
    info.addBindValue(lampId);
    info.exec();
    if (!info.next()) return;

    LampDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("编辑灯具"));
    dialog.setValues(info.value(0).toString(), info.value(1).toInt(),
                     info.value(2).toDouble(), info.value(3).toInt() == 1);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    QSqlQuery q(Database::instance().db());
    q.prepare("UPDATE lamps SET name=?, zone_id=?, rated_power=?, dimmable=? WHERE id=?");
    q.addBindValue(dialog.name());
    q.addBindValue(dialog.zoneId());
    q.addBindValue(dialog.power());
    q.addBindValue(dialog.dimmable() ? 1 : 0);
    q.addBindValue(lampId);
    q.exec();
    Database::writeLog(m_user, QStringLiteral("设备管理"),
                       QStringLiteral("编辑灯具：%1").arg(dialog.name()));
    refreshLamps();
}

void DevicesPage::removeLamp()
{
    const int lampId = selectedLampId();
    if (lampId <= 0) {
        QMessageBox::information(this, QStringLiteral("提示"), QStringLiteral("请先选择灯具"));
        return;
    }
    if (QMessageBox::question(this, QStringLiteral("删除灯具"),
                              QStringLiteral("确定删除选中的灯具？")) != QMessageBox::Yes) {
        return;
    }
    QSqlQuery q(Database::instance().db());
    q.prepare("DELETE FROM lamps WHERE id=?");
    q.addBindValue(lampId);
    q.exec();
    Database::writeLog(m_user, QStringLiteral("设备管理"),
                       QStringLiteral("删除灯具 ID=%1").arg(lampId));
    refreshLamps();
}

void DevicesPage::simulateFault()
{
    const int lampId = selectedLampId();
    if (lampId <= 0) {
        QMessageBox::information(this, QStringLiteral("提示"), QStringLiteral("请先选择灯具"));
        return;
    }
    m_sim->simulateFault(lampId);
    Database::writeLog(m_user, QStringLiteral("设备管理"),
                       QStringLiteral("模拟灯具故障 ID=%1").arg(lampId));
    refreshLamps();
}

void DevicesPage::repairLamp()
{
    const int lampId = selectedLampId();
    if (lampId <= 0) {
        QMessageBox::information(this, QStringLiteral("提示"), QStringLiteral("请先选择灯具"));
        return;
    }
    QSqlQuery q(Database::instance().db());
    q.prepare("UPDATE lamps SET online=1, mode='auto' WHERE id=?");
    q.addBindValue(lampId);
    q.exec();
    Database::writeLog(m_user, QStringLiteral("设备管理"),
                       QStringLiteral("恢复灯具在线 ID=%1").arg(lampId));
    refreshLamps();
}

void DevicesPage::toggleLamp()
{
    const int lampId = selectedLampId();
    if (lampId <= 0) {
        QMessageBox::information(this, QStringLiteral("提示"), QStringLiteral("请先选择灯具"));
        return;
    }
    QSqlQuery info(Database::instance().db());
    info.prepare("SELECT is_on, brightness, name FROM lamps WHERE id=?");
    info.addBindValue(lampId);
    info.exec();
    if (!info.next()) return;
    const bool turnOn = info.value(0).toInt() == 0;
    const QString name = info.value(2).toString();
    m_sim->setLampManual(lampId, turnOn, turnOn ? 100 : 0);
    Database::writeLog(m_user, QStringLiteral("手动控制"),
                       QStringLiteral("%1灯具：%2")
                           .arg(turnOn ? QStringLiteral("开启") : QStringLiteral("关闭"), name));
    refreshLamps();
}