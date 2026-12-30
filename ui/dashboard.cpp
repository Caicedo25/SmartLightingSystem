#include "dashboard.h"

#include "../core/database.h"
#include "../core/simulator.h"
#include "lightingmap.h"

#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollBar>
#include <QSlider>
#include <QSqlQuery>
#include <QStyle>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QVariant>

static QFrame *makeCard(const QString &title, QLabel **valueLabel, const QString &color)
{
    QFrame *card = new QFrame;
    card->setObjectName("statCard");
    QVBoxLayout *layout = new QVBoxLayout(card);
    layout->setContentsMargins(14, 10, 14, 10);
    layout->setSpacing(4);

    QLabel *titleLabel = new QLabel(title, card);
    titleLabel->setStyleSheet("color: #7b8896; font-size: 10px;");
    layout->addWidget(titleLabel);

    QLabel *value = new QLabel("0", card);
    value->setStyleSheet(QStringLiteral("color: %1; font-size: 20px; font-weight: bold;")
                             .arg(color));
    layout->addWidget(value);
    *valueLabel = value;
    return card;
}

DashboardPage::DashboardPage(Simulator *simulator, QWidget *parent)
    : QWidget(parent)
    , m_sim(simulator)
{
    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 12);
    root->setSpacing(10);

    // 顶部统计卡片
    QHBoxLayout *cards = new QHBoxLayout;
    cards->setSpacing(10);
    cards->addWidget(makeCard(QStringLiteral("在线灯具"), &m_onlineValue, "#2f9e8f"));
    cards->addWidget(makeCard(QStringLiteral("开启中"), &m_onValue, "#e9a23b"));
    cards->addWidget(makeCard(QStringLiteral("当前功率"), &m_powerValue, "#3d7edb"));
    cards->addWidget(makeCard(QStringLiteral("今日能耗"), &m_energyValue, "#7a5af8"));
    cards->addWidget(makeCard(QStringLiteral("今日节能率"), &m_savingValue, "#1f8a70"));
    root->addLayout(cards);

    QHBoxLayout *middle = new QHBoxLayout;
    middle->setSpacing(10);

    m_map = new LightingMapWidget(this);
    middle->addWidget(m_map, 3);

    QFrame *panel = new QFrame(this);
    panel->setObjectName("controlPanel");
    panel->setMinimumWidth(300);
    panel->setMaximumWidth(360);
    QVBoxLayout *panelLayout = new QVBoxLayout(panel);
    panelLayout->setContentsMargins(16, 16, 16, 16);
    panelLayout->setSpacing(10);

    QLabel *panelTitle = new QLabel(QStringLiteral("区域控制"), panel);
    panelTitle->setStyleSheet("font-size: 13px; font-weight: bold; color: #22313f;");
    panelLayout->addWidget(panelTitle);

    m_zoneCombo = new QComboBox(panel);
    m_zoneCombo->setMinimumHeight(32);
    panelLayout->addWidget(m_zoneCombo);

    m_zoneName = new QLabel(panel);
    m_zoneName->setStyleSheet("font-size: 11px; color: #5b6b7b;");
    panelLayout->addWidget(m_zoneName);

    QFrame *infoBox = new QFrame(panel);
    infoBox->setObjectName("infoBox");
    QGridLayout *infoLayout = new QGridLayout(infoBox);
    infoLayout->setContentsMargins(10, 8, 10, 8);
    infoLayout->setHorizontalSpacing(10);
    infoLayout->setVerticalSpacing(6);
    QLabel *luxTitle = new QLabel(QStringLiteral("光照度"), infoBox);
    m_luxLabel = new QLabel(infoBox);
    QLabel *occTitle = new QLabel(QStringLiteral("人员状态"), infoBox);
    m_occLabel = new QLabel(infoBox);
    QLabel *modeTitle = new QLabel(QStringLiteral("控制模式"), infoBox);
    m_modeLabel = new QLabel(infoBox);
    for (QLabel *label : {luxTitle, occTitle, modeTitle}) {
        label->setStyleSheet("color: #7b8896; font-size: 10px;");
    }
    for (QLabel *label : {m_luxLabel, m_occLabel, m_modeLabel}) {
        label->setStyleSheet("color: #22313f; font-size: 11px; font-weight: bold;");
    }
    infoLayout->addWidget(luxTitle, 0, 0);
    infoLayout->addWidget(m_luxLabel, 0, 1);
    infoLayout->addWidget(occTitle, 1, 0);
    infoLayout->addWidget(m_occLabel, 1, 1);
    infoLayout->addWidget(modeTitle, 2, 0);
    infoLayout->addWidget(m_modeLabel, 2, 1);
    panelLayout->addWidget(infoBox);

    QHBoxLayout *brightnessRow = new QHBoxLayout;
    QLabel *brightnessTitle = new QLabel(QStringLiteral("目标亮度"), panel);
    brightnessTitle->setStyleSheet("color: #5b6b7b; font-size: 10px;");
    m_brightnessValue = new QLabel(QStringLiteral("0%"), panel);
    m_brightnessValue->setStyleSheet("color: #2f9e8f; font-size: 11px; font-weight: bold;");
    brightnessRow->addWidget(brightnessTitle);
    brightnessRow->addStretch();
    brightnessRow->addWidget(m_brightnessValue);
    panelLayout->addLayout(brightnessRow);

    m_brightness = new QSlider(Qt::Horizontal, panel);
    m_brightness->setRange(0, 100);
    m_brightness->setCursor(Qt::PointingHandCursor);
    m_brightness->installEventFilter(this);
    panelLayout->addWidget(m_brightness);

    QGridLayout *buttons = new QGridLayout;
    buttons->setSpacing(8);
    m_onButton = new QPushButton(QStringLiteral("开灯"), panel);
    m_offButton = new QPushButton(QStringLiteral("关灯"), panel);
    m_autoButton = new QPushButton(QStringLiteral("恢复自动"), panel);
    m_onButton->setObjectName("primaryButton");
    m_offButton->setObjectName("ghostButton");
    m_autoButton->setObjectName("ghostButton");
    for (QPushButton *button : {m_onButton, m_offButton, m_autoButton}) {
        button->setMinimumHeight(34);
        button->setCursor(Qt::PointingHandCursor);
    }
    buttons->addWidget(m_onButton, 0, 0);
    buttons->addWidget(m_offButton, 0, 1);
    buttons->addWidget(m_autoButton, 1, 0, 1, 2);
    panelLayout->addLayout(buttons);

    QLabel *tip = new QLabel(
        QStringLiteral("提示：拖动或点击滑块即可手动调光；开灯/关灯相当于 100%/0%。\n"
                       "走廊等开关型灯具不支持调光，滑块会自动置灰。\n"
                       "点击“恢复自动”后由光感与人体感应策略接管。"), panel);
    tip->setStyleSheet("color: #9aa7b4; font-size: 9px; line-height: 16px;");
    tip->setWordWrap(true);
    panelLayout->addWidget(tip);
    panelLayout->addStretch();

    middle->addWidget(panel, 1);
    root->addLayout(middle, 1);

    // 最新告警
    QFrame *alarmBox = new QFrame(this);
    QVBoxLayout *alarmLayout = new QVBoxLayout(alarmBox);
    alarmLayout->setContentsMargins(0, 0, 0, 0);
    alarmLayout->setSpacing(6);
    QLabel *alarmTitle = new QLabel(QStringLiteral("最新告警"), alarmBox);
    alarmTitle->setStyleSheet("font-size: 12px; font-weight: bold; color: #22313f;");
    alarmLayout->addWidget(alarmTitle);

    m_alarmTable = new QTableWidget(0, 4, alarmBox);
    m_alarmTable->setHorizontalHeaderLabels(
        {QStringLiteral("时间"), QStringLiteral("级别"), QStringLiteral("区域"),
         QStringLiteral("内容")});
    m_alarmTable->verticalHeader()->setVisible(false);
    m_alarmTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_alarmTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_alarmTable->horizontalHeader()->setStretchLastSection(true);
    m_alarmTable->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_alarmTable->setColumnWidth(0, 130);
    m_alarmTable->setColumnWidth(1, 60);
    m_alarmTable->setColumnWidth(2, 110);
    m_alarmTable->setFixedHeight(120);
    alarmLayout->addWidget(m_alarmTable);
    root->addWidget(alarmBox);

    connect(m_zoneCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &DashboardPage::onZoneChanged);
    connect(m_map, &LightingMapWidget::roomClicked, this, &DashboardPage::onRoomClicked);
    m_dragTimer = new QTimer(this);
    m_dragTimer->setSingleShot(true);
    m_dragTimer->setInterval(200);
    connect(m_dragTimer, &QTimer::timeout, this, [this]() { pushBrightness(false); });

    connect(m_onButton, &QPushButton::clicked, this, &DashboardPage::applyOn);
    connect(m_offButton, &QPushButton::clicked, this, &DashboardPage::applyOff);
    connect(m_autoButton, &QPushButton::clicked, this, &DashboardPage::applyAuto);
    // 拖动过程中数字实时跟随，并按 200ms 合并下发，让灯的亮度跟着手指走
    connect(m_brightness, &QSlider::valueChanged, this, &DashboardPage::onBrightnessChanged);
    connect(m_brightness, &QSlider::sliderReleased, this, &DashboardPage::applyBrightness);
    // 点击滑槽/按方向键不会触发 sliderReleased，这里补一条下发通道
    connect(m_brightness, &QAbstractSlider::actionTriggered, this, [this](int) {
        if (m_brightness->isSliderDown()) {
            return;   // 拖动过程中的中间动作由 sliderReleased 统一处理
        }
        QTimer::singleShot(0, this, &DashboardPage::applyBrightness);
    });

    refresh();
}

void DashboardPage::reloadZoneCombo()
{
    const int keep = currentZoneId();
    // 重建下拉项时屏蔽信号，防止递归触发 onZoneChanged
    m_zoneCombo->blockSignals(true);
    m_zoneCombo->clear();
    QSqlQuery q(Database::instance().db());
    q.exec("SELECT id, name FROM zones ORDER BY floor, id");
    while (q.next()) {
        m_zoneCombo->addItem(q.value(1).toString(), q.value(0).toInt());
    }
    m_zoneCombo->blockSignals(false);

    if (keep > 0) {
        const int index = m_zoneCombo->findData(keep);
        if (index >= 0) {
            m_zoneCombo->setCurrentIndex(index);
        }
    }
    if (m_zoneCombo->currentIndex() >= 0) {
        m_map->setSelectedZone(currentZoneId());
    }
}

int DashboardPage::currentZoneId() const
{
    return m_zoneCombo->currentData().toInt();
}

void DashboardPage::refresh()
{
    // 设备管理里增删区域后，下拉框与平面图要跟着更新
    QSqlQuery zoneIdQuery(Database::instance().db());
    zoneIdQuery.exec("SELECT id FROM zones ORDER BY floor, id");
    QVector<int> zoneIds;
    while (zoneIdQuery.next()) {
        zoneIds.append(zoneIdQuery.value(0).toInt());
    }
    if (zoneIds != m_zoneIds) {
        m_zoneIds = zoneIds;
        reloadZoneCombo();
    }

    m_onlineValue->setText(QStringLiteral("%1 / %2")
                               .arg(m_sim->onlineCount()).arg(m_sim->lampCount()));
    m_onValue->setText(QString::number(m_sim->onCount()));
    m_powerValue->setText(QStringLiteral("%1 W").arg(m_sim->currentPowerW(), 0, 'f', 1));
    m_energyValue->setText(QStringLiteral("%1 kWh").arg(m_sim->todayEnergyKwh(), 0, 'f', 3));
    m_savingValue->setText(QStringLiteral("%1%").arg(m_sim->savingRate(), 0, 'f', 1));

    QVector<RoomInfo> rooms;
    QSqlQuery q(Database::instance().db());
    q.exec("SELECT z.id, z.name, z.floor,"
           " (SELECT COUNT(*) FROM lamps WHERE zone_id=z.id),"
           " (SELECT COUNT(*) FROM lamps WHERE zone_id=z.id AND is_on=1),"
           " (SELECT COUNT(*) FROM lamps WHERE zone_id=z.id AND online=1),"
           " (SELECT IFNULL(AVG(brightness),0) FROM lamps WHERE zone_id=z.id)"
           " FROM zones z ORDER BY z.floor, z.id");
    while (q.next()) {
        RoomInfo room;
        room.id = q.value(0).toInt();
        room.name = q.value(1).toString();
        room.floor = q.value(2).toInt();
        room.lampCount = q.value(3).toInt();
        room.onCount = q.value(4).toInt();
        room.onlineCount = q.value(5).toInt();
        room.avgBrightness = qRound(q.value(6).toDouble());
        room.lux = m_sim->zoneLux(room.id);
        room.occupied = m_sim->zoneOccupied(room.id);
        rooms.append(room);
    }
    m_map->setRooms(rooms);

    const int zoneId = currentZoneId();
    if (zoneId > 0) {
        m_zoneName->setText(QStringLiteral("当前区域：%1")
                                .arg(m_zoneCombo->currentText()));
        m_luxLabel->setText(QStringLiteral("%1 lx")
                                .arg(m_sim->zoneLux(zoneId), 0, 'f', 0));
        m_occLabel->setText(m_sim->zoneOccupied(zoneId) ? QStringLiteral("有人")
                                                        : QStringLiteral("无人"));
        m_occLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 11px; font-weight: bold;")
                                      .arg(m_sim->zoneOccupied(zoneId) ? "#1f8a70"
                                                                       : "#8b98a5"));

        QSqlQuery modeQuery(Database::instance().db());
        modeQuery.prepare("SELECT mode, IFNULL(AVG(brightness),0) FROM lamps"
                          " WHERE zone_id=? GROUP BY mode");
        modeQuery.addBindValue(zoneId);
        modeQuery.exec();
        QString modeText = QStringLiteral("自动");
        int brightness = 0;
        if (modeQuery.next()) {
            modeText = modeQuery.value(0).toString() == "manual"
                           ? QStringLiteral("手动") : QStringLiteral("自动");
            brightness = qRound(modeQuery.value(1).toDouble());
        }
        m_modeLabel->setText(modeText);

        // 走廊等开关型灯具只能全开/全关，滑块置灰并说明原因，避免"拖了又跳回去"的错觉
        QSqlQuery dimQuery(Database::instance().db());
        dimQuery.prepare("SELECT COUNT(*) FROM lamps"
                         " WHERE zone_id=? AND dimmable=1 AND online=1");
        dimQuery.addBindValue(zoneId);
        dimQuery.exec();
        const bool canDim = dimQuery.next() && dimQuery.value(0).toInt() > 0;

        m_brightness->setEnabled(canDim);
        m_brightness->setToolTip(canDim
                                     ? QStringLiteral("拖动或点击滑块调整该区域亮度")
                                     : QStringLiteral("该区域为开关型灯具，只能全开或全关"));
        if (!m_brightness->isSliderDown()) {
            m_syncingSlider = true;
            m_brightness->setValue(brightness);
            m_syncingSlider = false;
            if (canDim) {
                m_brightnessValue->setText(QStringLiteral("%1%").arg(brightness));
            } else {
                m_brightnessValue->setText(brightness > 0 ? QStringLiteral("全亮（不可调光）")
                                                          : QStringLiteral("关闭（不可调光）"));
            }
        }
    }

    // 最新 5 条未确认告警
    QSqlQuery alarms(Database::instance().db());
    alarms.exec("SELECT a.created_at, a.level, z.name, a.message FROM alarms a"
                " LEFT JOIN zones z ON z.id=a.zone_id"
                " WHERE a.acknowledged=0 ORDER BY a.id DESC LIMIT 5");
    m_alarmTable->setRowCount(0);
    while (alarms.next()) {
        const int row = m_alarmTable->rowCount();
        m_alarmTable->insertRow(row);
        m_alarmTable->setItem(row, 0, new QTableWidgetItem(alarms.value(0).toString()));
        QTableWidgetItem *level = new QTableWidgetItem(alarms.value(1).toString());
        const QString levelText = alarms.value(1).toString();
        level->setForeground(QColor(levelText == QStringLiteral("故障") ? "#e76f51"
                                     : levelText == QStringLiteral("警告") ? "#e9a23b"
                                                                           : "#3d7edb"));
        m_alarmTable->setItem(row, 1, level);
        m_alarmTable->setItem(row, 2, new QTableWidgetItem(alarms.value(2).toString()));
        m_alarmTable->setItem(row, 3, new QTableWidgetItem(alarms.value(3).toString()));
    }
}

void DashboardPage::onZoneChanged(int)
{
    const int zoneId = currentZoneId();
    m_map->setSelectedZone(zoneId);
    refresh();
}

void DashboardPage::onRoomClicked(int zoneId)
{
    const int index = m_zoneCombo->findData(zoneId);
    if (index >= 0 && index != m_zoneCombo->currentIndex()) {
        m_zoneCombo->setCurrentIndex(index);
    } else {
        refresh();
    }
}

// 手动控制：调引擎改库 -> 写日志 -> 立即刷新界面
void DashboardPage::applyOn()
{
    const int zoneId = currentZoneId();
    if (zoneId <= 0) return;
    m_sim->setZoneManual(zoneId, true);
    Database::writeLog(m_user, QStringLiteral("手动控制"),
                       QStringLiteral("开启区域：%1").arg(m_zoneCombo->currentText()));
    refresh();
}

void DashboardPage::applyOff()
{
    const int zoneId = currentZoneId();
    if (zoneId <= 0) return;
    m_sim->setZoneManual(zoneId, false);
    Database::writeLog(m_user, QStringLiteral("手动控制"),
                       QStringLiteral("关闭区域：%1").arg(m_zoneCombo->currentText()));
    refresh();
}

void DashboardPage::applyAuto()
{
    const int zoneId = currentZoneId();
    if (zoneId <= 0) return;
    m_sim->setZoneAuto(zoneId);
    Database::writeLog(m_user, QStringLiteral("控制策略"),
                       QStringLiteral("区域恢复自动：%1").arg(m_zoneCombo->currentText()));
    refresh();
}

void DashboardPage::onBrightnessChanged(int value)
{
    if (m_syncingSlider || !m_brightness->isEnabled()) {
        return;   // 刷新回填或不可调光区域，不当作人工操作
    }
    m_brightnessValue->setText(QStringLiteral("%1%").arg(value));
    if (m_brightness->isSliderDown() && !m_dragTimer->isActive()) {
        m_dragTimer->start();   // 拖动中每 200ms 合并下发一次，灯跟着手指走
    }
}

void DashboardPage::pushBrightness(bool writeLog)
{
    const int zoneId = currentZoneId();
    if (zoneId <= 0) {
        return;
    }
    const int value = m_brightness->value();
    m_sim->setZoneBrightness(zoneId, value);
    if (writeLog) {
        Database::writeLog(m_user, QStringLiteral("手动控制"),
                           QStringLiteral("调整区域 %1 亮度为 %2%")
                               .arg(m_zoneCombo->currentText()).arg(value));
    }
    refresh();
}

void DashboardPage::applyBrightness()
{
    m_dragTimer->stop();
    pushBrightness(true);   // 松手后补一条操作日志
}

// 默认的 QSlider 点击滑槽只翻一页（本页 pageStep=10），这里改成"点哪到哪"
bool DashboardPage::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_brightness && event->type() == QEvent::MouseButtonPress) {
        QMouseEvent *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() == Qt::LeftButton && m_brightness->isEnabled()) {
            const int handleLength = m_brightness->style()->pixelMetric(
                QStyle::PM_SliderLength, nullptr, m_brightness);
            const int span = qMax(1, m_brightness->width() - handleLength);
            // 手柄中心当前的横坐标，用来判断这次点击是落在手柄上还是滑槽上
            const int handleCenter = QStyle::sliderPositionFromValue(
                                         m_brightness->minimum(), m_brightness->maximum(),
                                         m_brightness->value(), span,
                                         m_brightness->invertedAppearance())
                                     + handleLength / 2;

            if (qAbs(mouse->pos().x() - handleCenter) > handleLength / 2) {
                const int value = QStyle::sliderValueFromPosition(
                    m_brightness->minimum(), m_brightness->maximum(),
                    mouse->pos().x() - handleLength / 2, span,
                    m_brightness->invertedAppearance());
                m_brightness->setValue(value);
                applyBrightness();
                return true;   // 已处理，拦截 QSlider 默认的翻页动作
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}