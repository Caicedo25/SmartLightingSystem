#include "policypage.h"

#include "../core/database.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QSqlQuery>
#include <QTableWidget>
#include <QTime>
#include <QTimeEdit>
#include <QVBoxLayout>
#include <QVariant>

PolicyPage::PolicyPage(QWidget *parent)
    : QWidget(parent)
{
    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    QLabel *title = new QLabel(QStringLiteral("控制策略"), this);
    title->setStyleSheet("font-size: 16px; font-weight: bold; color: #22313f;");
    root->addWidget(title);
    QLabel *sub = new QLabel(
        QStringLiteral("策略由模拟引擎每秒执行：光感按照度差值调光，定时策略优先，"
                       "无人后按延时关闭。"), this);
    sub->setStyleSheet("color: #8b98a5; font-size: 10px;");
    root->addWidget(sub);

    QHBoxLayout *body = new QHBoxLayout;
    body->setSpacing(12);

    m_table = new QTableWidget(0, 5, this);
    m_table->setHorizontalHeaderLabels(
        {QStringLiteral("名称"), QStringLiteral("类型"), QStringLiteral("适用范围"),
         QStringLiteral("参数"), QStringLiteral("状态")});
    m_table->verticalHeader()->setVisible(false);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setAlternatingRowColors(true);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_table->setColumnWidth(0, 150);
    m_table->setColumnWidth(1, 90);
    m_table->setColumnWidth(2, 100);
    m_table->setColumnWidth(3, 200);
    body->addWidget(m_table, 3);

    QGroupBox *form = new QGroupBox(QStringLiteral("策略配置"), this);
    form->setMinimumWidth(330);
    form->setMaximumWidth(370);
    QVBoxLayout *formRoot = new QVBoxLayout(form);
    QFormLayout *layout = new QFormLayout;
    layout->setLabelAlignment(Qt::AlignRight);

    m_name = new QLineEdit(form);
    m_type = new QComboBox(form);
    m_type->addItem(QStringLiteral("光感调光"), "lux");
    m_type->addItem(QStringLiteral("定时策略"), "schedule");
    m_type->addItem(QStringLiteral("人体感应延时"), "delay");
    m_zone = new QComboBox(form);
    m_threshold = new QDoubleSpinBox(form);
    m_threshold->setRange(0, 2000);
    m_threshold->setValue(450);
    m_threshold->setSuffix(QStringLiteral(" lx"));
    m_start = new QTimeEdit(QTime(8, 0), form);
    m_start->setDisplayFormat("HH:mm");
    m_end = new QTimeEdit(QTime(18, 0), form);
    m_end->setDisplayFormat("HH:mm");
    m_brightness = new QSpinBox(form);
    m_brightness->setRange(0, 100);
    m_brightness->setValue(80);
    m_brightness->setSuffix(QStringLiteral(" %"));
    m_delay = new QSpinBox(form);
    m_delay->setRange(0, 3600);
    m_delay->setValue(180);
    m_delay->setSuffix(QStringLiteral(" s"));
    m_enabled = new QCheckBox(QStringLiteral("启用该策略"), form);
    m_enabled->setChecked(true);
    m_description = new QLineEdit(form);

    layout->addRow(QStringLiteral("策略名称"), m_name);
    layout->addRow(QStringLiteral("策略类型"), m_type);
    layout->addRow(QStringLiteral("适用区域"), m_zone);
    layout->addRow(QStringLiteral("光照阈值"), m_threshold);
    layout->addRow(QStringLiteral("开始时间"), m_start);
    layout->addRow(QStringLiteral("结束时间"), m_end);
    layout->addRow(QStringLiteral("目标亮度"), m_brightness);
    layout->addRow(QStringLiteral("关闭延时"), m_delay);
    layout->addRow(QStringLiteral("说明"), m_description);
    layout->addRow(QString(), m_enabled);
    formRoot->addLayout(layout);

    QHBoxLayout *buttons = new QHBoxLayout;
    QPushButton *newButton = new QPushButton(QStringLiteral("新建"), form);
    QPushButton *saveButton = new QPushButton(QStringLiteral("保存"), form);
    QPushButton *deleteButton = new QPushButton(QStringLiteral("删除"), form);
    QPushButton *toggleButton = new QPushButton(QStringLiteral("启用/停用"), form);
    newButton->setObjectName("ghostButton");
    saveButton->setObjectName("primaryButton");
    deleteButton->setObjectName("ghostButton");
    toggleButton->setObjectName("ghostButton");
    buttons->addWidget(newButton);
    buttons->addWidget(saveButton);
    buttons->addWidget(deleteButton);
    buttons->addWidget(toggleButton);
    formRoot->addLayout(buttons);
    formRoot->addStretch();
    body->addWidget(form, 2);

    root->addLayout(body, 1);

    connect(m_type, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &PolicyPage::onTypeChanged);
    connect(m_table, &QTableWidget::itemSelectionChanged,
            this, &PolicyPage::onTableSelected);
    connect(saveButton, &QPushButton::clicked, this, &PolicyPage::savePolicy);
    connect(newButton, &QPushButton::clicked, this, &PolicyPage::newPolicy);
    connect(deleteButton, &QPushButton::clicked, this, &PolicyPage::deletePolicy);
    connect(toggleButton, &QPushButton::clicked, this, &PolicyPage::togglePolicy);

    loadZones();
    refresh();
    setFormEnabled();
}

void PolicyPage::loadZones()
{
    const int keep = m_zone->currentData().toInt();

    m_zone->blockSignals(true);
    m_zone->clear();
    m_zone->addItem(QStringLiteral("全部区域"), 0);
    QSqlQuery q(Database::instance().db());
    q.exec("SELECT id, name FROM zones ORDER BY floor, id");
    while (q.next()) {
        m_zone->addItem(q.value(1).toString(), q.value(0).toInt());
    }
    m_zone->blockSignals(false);

    // 重建后尽量恢复原选择
    const int index = m_zone->findData(keep);
    if (index >= 0) {
        m_zone->setCurrentIndex(index);
    }
}

void PolicyPage::refresh()
{
    // 区域可能在设备管理里被增删或改名，每次刷新都按最新区域重建下拉框（保留原选择）
    loadZones();

    QSqlQuery q(Database::instance().db());
    q.exec("SELECT p.id, p.name, p.type, p.zone_id, IFNULL(z.name,'全部区域'),"
           " p.threshold, p.start_time, p.end_time, p.brightness, p.delay_sec,"
           " p.enabled, p.description FROM policies p"
           " LEFT JOIN zones z ON z.id=p.zone_id ORDER BY p.id");
    m_table->setRowCount(0);
    while (q.next()) {
        const int row = m_table->rowCount();
        m_table->insertRow(row);
        QTableWidgetItem *name = new QTableWidgetItem(q.value(1).toString());
        name->setData(Qt::UserRole, q.value(0).toInt());
        m_table->setItem(row, 0, name);

        const QString type = q.value(2).toString();
        QString typeText;
        QString param;
        if (type == "lux") {
            typeText = QStringLiteral("光感调光");
            param = QStringLiteral("阈值 %1 lx，上限 %2%")
                        .arg(q.value(5).toDouble(), 0, 'f', 0).arg(q.value(8).toInt());
        } else if (type == "schedule") {
            typeText = QStringLiteral("定时策略");
            param = QStringLiteral("%1-%2，亮度 %3%")
                        .arg(q.value(6).toString(), q.value(7).toString())
                        .arg(q.value(8).toInt());
        } else {
            typeText = QStringLiteral("人体感应");
            param = QStringLiteral("无人后 %1 秒关灯").arg(q.value(9).toInt());
        }
        m_table->setItem(row, 1, new QTableWidgetItem(typeText));
        m_table->setItem(row, 2, new QTableWidgetItem(q.value(4).toString()));
        m_table->setItem(row, 3, new QTableWidgetItem(param));
        QTableWidgetItem *enabled = new QTableWidgetItem(
            q.value(10).toInt() ? QStringLiteral("已启用") : QStringLiteral("已停用"));
        enabled->setForeground(QColor(q.value(10).toInt() ? "#1f8a70" : "#8b98a5"));
        m_table->setItem(row, 4, enabled);
        m_table->item(row, 0)->setToolTip(q.value(11).toString());
    }
}

void PolicyPage::onTypeChanged()
{
    setFormEnabled();
}

// 按策略类型只启用相关参数输入框
void PolicyPage::setFormEnabled()
{
    const QString type = m_type->currentData().toString();
    m_threshold->setEnabled(type == "lux");
    m_start->setEnabled(type == "schedule");
    m_end->setEnabled(type == "schedule");
    m_brightness->setEnabled(type == "lux" || type == "schedule");
    m_delay->setEnabled(type == "delay");
}

void PolicyPage::onTableSelected()
{
    const int row = m_table->currentRow();
    if (row < 0) return;
    const int id = m_table->item(row, 0)->data(Qt::UserRole).toInt();

    QSqlQuery q(Database::instance().db());
    q.prepare("SELECT name, type, zone_id, threshold, start_time, end_time,"
              " brightness, delay_sec, enabled, description FROM policies WHERE id=?");
    q.addBindValue(id);
    q.exec();
    if (!q.next()) return;

    m_editId = id;
    m_name->setText(q.value(0).toString());
    const int typeIndex = m_type->findData(q.value(1).toString());
    if (typeIndex >= 0) m_type->setCurrentIndex(typeIndex);
    const int zoneIndex = m_zone->findData(q.value(2).toInt());
    if (zoneIndex >= 0) m_zone->setCurrentIndex(zoneIndex);
    m_threshold->setValue(q.value(3).toDouble());
    m_start->setTime(QTime::fromString(q.value(4).toString(), "HH:mm"));
    m_end->setTime(QTime::fromString(q.value(5).toString(), "HH:mm"));
    m_brightness->setValue(q.value(6).toInt());
    m_delay->setValue(q.value(7).toInt());
    m_enabled->setChecked(q.value(8).toInt() == 1);
    m_description->setText(q.value(9).toString());
    setFormEnabled();
}

void PolicyPage::clearForm()
{
    m_editId = 0;
    m_name->clear();
    m_type->setCurrentIndex(0);
    m_zone->setCurrentIndex(0);
    m_threshold->setValue(450);
    m_start->setTime(QTime(8, 0));
    m_end->setTime(QTime(18, 0));
    m_brightness->setValue(80);
    m_delay->setValue(180);
    m_enabled->setChecked(true);
    m_description->clear();
    m_table->clearSelection();
    setFormEnabled();
}

void PolicyPage::newPolicy()
{
    clearForm();
    m_name->setFocus();
}

// 由 m_editId 决定 INSERT 还是 UPDATE
void PolicyPage::savePolicy()
{
    const QString name = m_name->text().trimmed();
    if (name.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("提示"), QStringLiteral("请输入策略名称"));
        return;
    }

    const QString type = m_type->currentData().toString();
    const int zoneId = m_zone->currentData().toInt();
    const QString start = m_start->time().toString("HH:mm");
    const QString end = m_end->time().toString("HH:mm");

    QSqlQuery q(Database::instance().db());
    if (m_editId > 0) {
        q.prepare("UPDATE policies SET name=?, type=?, zone_id=?, threshold=?,"
                  " start_time=?, end_time=?, brightness=?, delay_sec=?, enabled=?,"
                  " description=? WHERE id=?");
    } else {
        q.prepare("INSERT INTO policies(name, type, zone_id, threshold, start_time,"
                  " end_time, brightness, delay_sec, enabled, description)"
                  " VALUES(?,?,?,?,?,?,?,?,?,?)");
    }
    q.addBindValue(name);
    q.addBindValue(type);
    q.addBindValue(zoneId);
    q.addBindValue(m_threshold->value());
    q.addBindValue(start);
    q.addBindValue(end);
    q.addBindValue(m_brightness->value());
    q.addBindValue(m_delay->value());
    q.addBindValue(m_enabled->isChecked() ? 1 : 0);
    q.addBindValue(m_description->text().trimmed());
    if (m_editId > 0) {
        q.addBindValue(m_editId);
    }
    q.exec();

    Database::writeLog(m_user, QStringLiteral("控制策略"),
                       QStringLiteral("%1策略：%2")
                           .arg(m_editId > 0 ? QStringLiteral("更新") : QStringLiteral("新增"), name));
    refresh();
    clearForm();
}

void PolicyPage::deletePolicy()
{
    if (m_editId <= 0) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先在表格中选择策略"));
        return;
    }
    if (QMessageBox::question(this, QStringLiteral("删除策略"),
                              QStringLiteral("确定删除该控制策略？")) != QMessageBox::Yes) {
        return;
    }
    QSqlQuery q(Database::instance().db());
    q.prepare("DELETE FROM policies WHERE id=?");
    q.addBindValue(m_editId);
    q.exec();
    Database::writeLog(m_user, QStringLiteral("控制策略"),
                       QStringLiteral("删除策略 ID=%1").arg(m_editId));
    clearForm();
    refresh();
}

// 启停策略只改 enabled 标志，下一心跳周期由引擎读取生效
void PolicyPage::togglePolicy()
{
    if (m_editId <= 0) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先在表格中选择策略"));
        return;
    }
    QSqlQuery q(Database::instance().db());
    q.prepare("UPDATE policies SET enabled = 1 - enabled WHERE id=?");
    q.addBindValue(m_editId);
    q.exec();
    Database::writeLog(m_user, QStringLiteral("控制策略"),
                       QStringLiteral("切换策略启停 ID=%1").arg(m_editId));
    refresh();
    clearForm();
}