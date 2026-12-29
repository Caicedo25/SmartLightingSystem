#include "login.h"

#include "../core/database.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSqlQuery>
#include <QStringList>
#include <QVBoxLayout>

// 登录弹窗：exec() 模态阻塞，校验成功后 accept() 才放行主窗口
LoginDialog::LoginDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("登录 - 智能照明与节能控制系统"));
    setFixedSize(860, 500);

    QHBoxLayout *root = new QHBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    QFrame *brand = new QFrame(this);
    brand->setObjectName("brandPanel");
    brand->setStyleSheet(
        "#brandPanel { background: qlineargradient(x1:0, y1:0, x2:1, y2:1,"
        " stop:0 #16324f, stop:1 #2f9e8f); }");
    brand->setFixedWidth(370);

    QVBoxLayout *brandLayout = new QVBoxLayout(brand);
    brandLayout->setContentsMargins(38, 44, 38, 36);
    brandLayout->setSpacing(14);

    QLabel *logo = new QLabel(QStringLiteral("智"), brand);
    logo->setAlignment(Qt::AlignCenter);
    logo->setFixedSize(62, 62);
    logo->setStyleSheet("background: rgba(255,255,255,0.16); color: white;"
                        " border-radius: 16px; font-size: 30px; font-weight: bold;");
    brandLayout->addWidget(logo);

    QLabel *title = new QLabel(QStringLiteral("智能照明\n与节能控制系统"), brand);
    title->setStyleSheet("color: white; font-size: 25px; font-weight: bold; line-height: 34px;");
    brandLayout->addWidget(title);

    QLabel *sub = new QLabel(
        QStringLiteral("基于 Qt + SQLite 的楼宇照明监控平台\n"
                       "光感调光 · 人体感应 · 定时策略 · 能耗分析"), brand);
    sub->setStyleSheet("color: rgba(255,255,255,0.82); font-size: 11px; line-height: 20px;");
    brandLayout->addWidget(sub);
    brandLayout->addStretch();

    const QStringList features = {
        QStringLiteral("●  9 个区域 · 29 盏灯具实时监控"),
        QStringLiteral("●  自动策略与手动控制一键切换"),
        QStringLiteral("●  日/周能耗统计与节能率分析")
    };
    for (const QString &text : features) {
        QLabel *item = new QLabel(text, brand);
        item->setStyleSheet("color: rgba(255,255,255,0.72); font-size: 10px;");
        brandLayout->addWidget(item);
    }
    root->addWidget(brand);

    QWidget *formHost = new QWidget(this);
    formHost->setStyleSheet("background: white;");
    QVBoxLayout *formLayout = new QVBoxLayout(formHost);
    formLayout->setContentsMargins(64, 58, 64, 42);
    formLayout->setSpacing(10);

    QLabel *welcome = new QLabel(QStringLiteral("欢迎登录"), formHost);
    welcome->setStyleSheet("font-size: 22px; font-weight: bold; color: #22313f;");
    formLayout->addWidget(welcome);

    QLabel *tip = new QLabel(QStringLiteral("请使用系统账号进入照明监控平台"), formHost);
    tip->setStyleSheet("color: #8b98a5; font-size: 11px;");
    formLayout->addWidget(tip);
    formLayout->addSpacing(18);

    QLabel *userLabel = new QLabel(QStringLiteral("账号"), formHost);
    userLabel->setStyleSheet("color: #4a5a6a; font-size: 11px;");
    formLayout->addWidget(userLabel);

    m_userEdit = new QLineEdit(formHost);
    m_userEdit->setText("admin");
    m_userEdit->setPlaceholderText(QStringLiteral("请输入账号"));
    m_userEdit->setMinimumHeight(38);
    formLayout->addWidget(m_userEdit);

    QLabel *passLabel = new QLabel(QStringLiteral("密码"), formHost);
    passLabel->setStyleSheet("color: #4a5a6a; font-size: 11px;");
    formLayout->addWidget(passLabel);

    m_passEdit = new QLineEdit(formHost);
    m_passEdit->setEchoMode(QLineEdit::Password);
    m_passEdit->setText("123456");
    m_passEdit->setPlaceholderText(QStringLiteral("请输入密码"));
    m_passEdit->setMinimumHeight(38);
    formLayout->addWidget(m_passEdit);

    m_errorLabel = new QLabel(formHost);
    m_errorLabel->setStyleSheet("color: #e76f51; font-size: 10px;");
    m_errorLabel->setMinimumHeight(18);
    formLayout->addWidget(m_errorLabel);

    QPushButton *loginButton = new QPushButton(QStringLiteral("登 录"), formHost);
    loginButton->setDefault(true);
    loginButton->setMinimumHeight(42);
    loginButton->setCursor(Qt::PointingHandCursor);
    loginButton->setStyleSheet(
        "QPushButton { background: #2f9e8f; color: white; border: none;"
        " border-radius: 8px; font-size: 13px; font-weight: bold; }"
        "QPushButton:hover { background: #268a7d; }"
        "QPushButton:pressed { background: #1f7469; }");
    formLayout->addWidget(loginButton);
    formLayout->addStretch();

    QLabel *hint = new QLabel(
        QStringLiteral("演示账号：admin / 123456    操作员：operator / 123456"), formHost);
    hint->setStyleSheet("color: #9aa7b4; font-size: 9px;");
    formLayout->addWidget(hint);

    root->addWidget(formHost, 1);

    // 点击按钮或在账号、密码框回车都能触发登录校验
    connect(loginButton, &QPushButton::clicked, this, &LoginDialog::tryLogin);
    connect(m_passEdit, &QLineEdit::returnPressed, this, &LoginDialog::tryLogin);
    connect(m_userEdit, &QLineEdit::returnPressed, this, &LoginDialog::tryLogin);
}

// 查 users 表校验禁用状态与加盐 SHA-256 摘要，失败只提示不关闭窗口
void LoginDialog::tryLogin()
{
    const QString user = m_userEdit->text().trimmed();
    const QString pass = m_passEdit->text();
    if (user.isEmpty() || pass.isEmpty()) {
        m_errorLabel->setText(QStringLiteral("账号和密码不能为空"));
        return;
    }

    QSqlQuery q(Database::instance().db());
    q.prepare("SELECT username, password, role, enabled FROM users WHERE username=?");
    q.addBindValue(user);
    q.exec();
    if (!q.next()) {
        m_errorLabel->setText(QStringLiteral("账号不存在"));
        return;
    }
    if (q.value(3).toInt() != 1) {
        m_errorLabel->setText(QStringLiteral("该账号已被禁用，请联系管理员"));
        return;
    }
    if (q.value(1).toString() != Database::hashPassword(pass)) {
        m_errorLabel->setText(QStringLiteral("密码错误，请重新输入"));
        return;
    }

    m_userName = q.value(0).toString();
    m_role = q.value(2).toString();
    Database::writeLog(m_userName, QStringLiteral("登录"), QStringLiteral("登录系统成功"));
    accept();
}