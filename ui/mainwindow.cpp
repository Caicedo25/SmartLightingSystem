#include "mainwindow.h"

#include "../core/database.h"
#include "../core/simulator.h"
#include "alarmpage.h"
#include "dashboard.h"
#include "devicespage.h"
#include "energypage.h"
#include "logpage.h"
#include "policypage.h"
#include "userpage.h"

#include <QDateTime>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTimer>
#include <QVBoxLayout>

MainWindow::MainWindow(const QString &userName, const QString &role, QWidget *parent)
    : QMainWindow(parent)
    , m_userName(userName)
    , m_role(role)
{
    setWindowTitle(QStringLiteral("智能照明与节能控制系统"));
    resize(1280, 800);
    setMinimumSize(1160, 720);

    m_sim = new Simulator(this);
    buildUi();
    applyStyle();
    m_sim->start();
    updateClock();

    m_clockTimer = new QTimer(this);
    m_clockTimer->setInterval(1000);
    connect(m_clockTimer, &QTimer::timeout, this, &MainWindow::updateClock);
    m_clockTimer->start();

    connect(m_sim, &Simulator::tick, this, &MainWindow::onTick);
    connect(m_sim, &Simulator::alarmRaised, this, [this](const QString &message) {
        statusBar()->showMessage(QStringLiteral("新告警：%1").arg(message), 6000);
        if (m_stack->currentIndex() == 4) {
            m_alarms->refresh();
        }
    });

    setPage(0);
}

void MainWindow::buildUi()
{
    QWidget *central = new QWidget(this);
    QHBoxLayout *root = new QHBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // 左侧导航
    QFrame *sidebar = new QFrame(central);
    sidebar->setObjectName("sidebar");
    sidebar->setFixedWidth(196);
    QVBoxLayout *sideLayout = new QVBoxLayout(sidebar);
    sideLayout->setContentsMargins(14, 20, 14, 16);
    sideLayout->setSpacing(6);

    QLabel *logo = new QLabel(QStringLiteral("智慧照明"), sidebar);
    logo->setStyleSheet("color: white; font-size: 19px; font-weight: bold;");
    sideLayout->addWidget(logo);
    QLabel *slogan = new QLabel(QStringLiteral("SMART LIGHTING"), sidebar);
    slogan->setStyleSheet("color: rgba(255,255,255,0.45); font-size: 8px; letter-spacing: 2px;");
    sideLayout->addWidget(slogan);
    sideLayout->addSpacing(22);

    const QStringList names = {
        QStringLiteral("实时监控"), QStringLiteral("设备管理"), QStringLiteral("控制策略"),
        QStringLiteral("能耗分析"), QStringLiteral("告警中心"), QStringLiteral("操作日志"),
        QStringLiteral("用户管理")
    };
    for (int i = 0; i < names.size(); ++i) {
        QPushButton *button = new QPushButton(names[i], sidebar);
        button->setObjectName("navButton");
        button->setCheckable(true);
        button->setCursor(Qt::PointingHandCursor);
        button->setMinimumHeight(40);
        connect(button, &QPushButton::clicked, this, [this, i]() { onNavClicked(i); });
        sideLayout->addWidget(button);
        m_navButtons.append(button);
    }
    sideLayout->addStretch();

    QLabel *version = new QLabel(QStringLiteral("版本 1.0  ·  Qt 5.12"), sidebar);
    version->setStyleSheet("color: rgba(255,255,255,0.35); font-size: 9px;");
    sideLayout->addWidget(version);
    root->addWidget(sidebar);

    // 右侧主区域
    QWidget *mainArea = new QWidget(central);
    QVBoxLayout *mainLayout = new QVBoxLayout(mainArea);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    QFrame *header = new QFrame(mainArea);
    header->setObjectName("headerBar");
    header->setFixedHeight(58);
    QHBoxLayout *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(20, 0, 20, 0);

    QLabel *title = new QLabel(QStringLiteral("智能照明与节能控制系统"), header);
    title->setObjectName("headerTitle");
    headerLayout->addWidget(title);
    QLabel *building = new QLabel(QStringLiteral("实训楼A"), header);
    building->setStyleSheet("color: #8b98a5; font-size: 10px; margin-left: 12px;");
    headerLayout->addWidget(building);
    headerLayout->addStretch();

    m_clockLabel = new QLabel(header);
    m_clockLabel->setStyleSheet("color: #5b6b7b; font-size: 11px;");
    headerLayout->addWidget(m_clockLabel);
    headerLayout->addSpacing(16);

    m_userLabel = new QLabel(header);
    m_userLabel->setText(QStringLiteral("%1  ·  %2").arg(m_userName, m_role));
    m_userLabel->setStyleSheet("color: #22313f; font-size: 11px; font-weight: bold;");
    headerLayout->addWidget(m_userLabel);
    headerLayout->addSpacing(12);

    QPushButton *logout = new QPushButton(QStringLiteral("退出"), header);
    logout->setObjectName("ghostButton");
    logout->setFixedSize(58, 30);
    logout->setCursor(Qt::PointingHandCursor);
    headerLayout->addWidget(logout);
    connect(logout, &QPushButton::clicked, this, &QWidget::close);

    mainLayout->addWidget(header);

    m_stack = new QStackedWidget(mainArea);
    // 各页面共享同一个 Simulator，数据始终一致
    m_dashboard = new DashboardPage(m_sim, m_stack);
    m_devices = new DevicesPage(m_sim, m_stack);
    m_policies = new PolicyPage(m_stack);
    m_energy = new EnergyPage(m_sim, m_stack);
    m_alarms = new AlarmPage(m_stack);
    m_logs = new LogPage(m_stack);
    m_users = new UserPage(m_stack);

    m_dashboard->setUser(m_userName);
    m_devices->setUser(m_userName);
    m_policies->setUser(m_userName);
    m_alarms->setUser(m_userName);
    m_users->setCurrentUser(m_userName);

    m_stack->addWidget(m_dashboard);
    m_stack->addWidget(m_devices);
    m_stack->addWidget(m_policies);
    m_stack->addWidget(m_energy);
    m_stack->addWidget(m_alarms);
    m_stack->addWidget(m_logs);
    m_stack->addWidget(m_users);
    mainLayout->addWidget(m_stack, 1);

    root->addWidget(mainArea, 1);
    setCentralWidget(central);

    statusBar()->setSizeGripEnabled(false);
    statusBar()->showMessage(QStringLiteral("系统运行中：传感器模拟与策略引擎每秒刷新"));
}

void MainWindow::applyStyle()
{
    setStyleSheet(R"(
        QWidget { font-family: "Microsoft YaHei"; font-size: 11px; color: #22313f; }
        QMainWindow, QWidget#central { background: #f5f7fa; }
        QFrame#sidebar { background: #17293c; }
        QFrame#headerBar { background: white; border-bottom: 1px solid #e6ebf1; }
        QLabel#headerTitle { font-size: 16px; font-weight: bold; }
        QLabel#headerTag { background: #eaf7f4; color: #1f8a70; border-radius: 9px;
                           padding: 3px 10px; font-size: 9px; margin-left: 10px; }
        QPushButton#navButton { background: transparent; color: rgba(255,255,255,0.72);
                                border: none; border-radius: 8px; text-align: left;
                                padding-left: 16px; font-size: 12px; }
        QPushButton#navButton:hover { background: rgba(255,255,255,0.08); color: white; }
        QPushButton#navButton:checked { background: #2f9e8f; color: white; font-weight: bold; }
        QFrame#statCard { background: white; border: 1px solid #e6ebf1; border-radius: 10px; }
        QFrame#controlPanel { background: white; border: 1px solid #e6ebf1; border-radius: 10px; }
        QFrame#infoBox { background: #f7fafc; border-radius: 8px; }
        QTableWidget { background: white; border: 1px solid #e6ebf1; border-radius: 8px;
                       gridline-color: #eef2f6; alternate-background-color: #fafcfd; }
        QHeaderView::section { background: #f3f6f9; color: #5b6b7b; border: none;
                               border-bottom: 1px solid #e6ebf1; padding: 6px; font-weight: bold; }
        QTableWidget::item { padding: 4px; }
        QTableWidget::item:selected { background: #e6f7f2; color: #22313f; }
        QComboBox, QLineEdit {
            background: white; border: 1px solid #dbe3ec; border-radius: 6px;
            padding: 5px 8px; min-height: 20px; }
        QComboBox:focus, QLineEdit:focus {
            border-color: #2f9e8f; }
        QPushButton { border-radius: 6px; padding: 6px 14px; }
        QPushButton#primaryButton { background: #2f9e8f; color: white; border: none; font-weight: bold; }
        QPushButton#primaryButton:hover { background: #268a7d; }
        QPushButton#ghostButton { background: white; color: #4a5a6a; border: 1px solid #dbe3ec; }
        QPushButton#ghostButton:hover { border-color: #2f9e8f; color: #1f8a70; }
        QGroupBox { background: white; border: 1px solid #e6ebf1; border-radius: 10px;
                    margin-top: 12px; padding: 12px 8px 8px 8px; font-weight: bold; }
        QGroupBox::title { subcontrol-origin: margin; left: 12px; padding: 0 4px; }
        QSlider::groove:horizontal { height: 6px; background: #e3e9f0; border-radius: 3px; }
        QSlider::sub-page:horizontal { background: #2f9e8f; border-radius: 3px; }
        QSlider::handle:horizontal { width: 14px; margin: -5px 0; border-radius: 7px;
                                     background: white; border: 2px solid #2f9e8f; }
        QStatusBar { background: white; color: #8b98a5; border-top: 1px solid #e6ebf1; }
        QCheckBox { spacing: 6px; }
    )");
}

// 心跳刷新：首页每秒更新；其余页面每 3 秒同步一次，
// 避免每秒重建表格导致选中态丢失与画面闪烁
void MainWindow::onTick()
{
    ++m_tickSeq;
    const int index = m_stack->currentIndex();
    if (index == 0) {
        m_dashboard->refresh();
        return;
    }
    if (index == 3 || index == 4 || index == 5) {
        if (m_tickSeq % 3 == 0) {
            refreshCurrentPage();
        }
    }
}

void MainWindow::updateClock()
{
    m_clockLabel->setText(QDateTime::currentDateTime().toString(
        QStringLiteral("yyyy-MM-dd  HH:mm:ss")));
}

void MainWindow::onNavClicked(int index)
{
    setPage(index);
}

// 切页并校验角色：非管理员禁止进入"用户管理"
void MainWindow::setPage(int index)
{
    if (index < 0 || index >= m_stack->count()) {
        return;
    }
    if (m_role != QStringLiteral("管理员") && index == 6) {
        return;
    }
    m_stack->setCurrentIndex(index);
    for (int i = 0; i < m_navButtons.size(); ++i) {
        m_navButtons[i]->setChecked(i == index);
        if (i == 6) {
            m_navButtons[i]->setVisible(m_role == QStringLiteral("管理员"));
        }
    }
    refreshCurrentPage();
}

int MainWindow::pageCount() const
{
    return m_stack->count();
}

// 只刷新当前可见页面
void MainWindow::refreshCurrentPage()
{
    switch (m_stack->currentIndex()) {
    case 0: m_dashboard->refresh(); break;
    case 1: m_devices->refresh(); break;
    case 2: m_policies->refresh(); break;
    case 3: m_energy->refresh(); break;
    case 4: m_alarms->refresh(); break;
    case 5: m_logs->refresh(); break;
    case 6: m_users->refresh(); break;
    default: break;
    }
}