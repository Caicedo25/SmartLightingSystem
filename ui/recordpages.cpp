#include "recordpages.h"

#include "../core/database.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollBar>
#include <QSqlQuery>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QVariant>

namespace {

void setupTable(QTableWidget *table, const QStringList &headers)
{
    table->setColumnCount(headers.size());
    table->setHorizontalHeaderLabels(headers);
    table->verticalHeader()->setVisible(false);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setAlternatingRowColors(true);
    table->horizontalHeader()->setStretchLastSection(true);
    // 表头与单元格统一左对齐，避免列头居中、内容左对齐的错位感
    table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
}

class UserDialog : public QDialog
{
public:
    explicit UserDialog(QWidget *parent = nullptr) : QDialog(parent)
    {
        setWindowTitle(QStringLiteral("新增用户"));
        setFixedWidth(340);
        QFormLayout *layout = new QFormLayout(this);
        m_user = new QLineEdit(this);
        m_password = new QLineEdit(this);
        m_password->setEchoMode(QLineEdit::Password);
        m_password->setText("123456");
        m_role = new QComboBox(this);
        m_role->addItem(QStringLiteral("操作员"));
        m_role->addItem(QStringLiteral("管理员"));
        layout->addRow(QStringLiteral("用户名"), m_user);
        layout->addRow(QStringLiteral("初始密码"), m_password);
        layout->addRow(QStringLiteral("角色"), m_role);
        QDialogButtonBox *box = new QDialogButtonBox(
            QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        box->button(QDialogButtonBox::Ok)->setText(QStringLiteral("保存"));
        box->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
        connect(box, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
        layout->addRow(box);
    }
    QString userName() const { return m_user->text().trimmed(); }
    QString password() const { return m_password->text(); }
    QString role() const { return m_role->currentText(); }

private:
    QLineEdit *m_user = nullptr;
    QLineEdit *m_password = nullptr;
    QComboBox *m_role = nullptr;
};

} // namespace

AlarmPage::AlarmPage(QWidget *parent)
    : QWidget(parent)
{
    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    QHBoxLayout *header = new QHBoxLayout;
    QLabel *title = new QLabel(QStringLiteral("告警中心"), this);
    title->setStyleSheet("font-size: 16px; font-weight: bold; color: #22313f;");
    header->addWidget(title);
    header->addStretch();
    m_filter = new QComboBox(this);
    m_filter->addItem(QStringLiteral("全部告警"), -1);
    m_filter->addItem(QStringLiteral("未确认"), 0);
    m_filter->addItem(QStringLiteral("已确认"), 1);
    m_filter->setMinimumWidth(110);
    header->addWidget(m_filter);
    QPushButton *ackSelected = new QPushButton(QStringLiteral("确认选中"), this);
    QPushButton *ackAll = new QPushButton(QStringLiteral("全部确认"), this);
    ackSelected->setObjectName("primaryButton");
    ackAll->setObjectName("ghostButton");
    header->addWidget(ackSelected);
    header->addWidget(ackAll);
    root->addLayout(header);

    m_table = new QTableWidget(this);
    setupTable(m_table, {QStringLiteral("时间"), QStringLiteral("级别"),
                         QStringLiteral("区域"), QStringLiteral("告警内容"),
                         QStringLiteral("状态")});
    m_table->setColumnWidth(0, 150);
    m_table->setColumnWidth(1, 60);
    m_table->setColumnWidth(2, 110);
    m_table->setColumnWidth(3, 420);
    root->addWidget(m_table, 1);

    connect(m_filter, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { refresh(); });
    connect(ackSelected, &QPushButton::clicked, this, &AlarmPage::acknowledgeSelected);
    connect(ackAll, &QPushButton::clicked, this, &AlarmPage::acknowledgeAll);

    refresh();
}

void AlarmPage::refresh()
{
    // 定时刷新时保留选中告警与滚动位置，否则「确认选中」会被刷掉
    const int row0 = m_table->currentRow();
    const int keepId = row0 >= 0
                           ? m_table->item(row0, 0)->data(Qt::UserRole).toInt() : 0;
    const int keepScroll = m_table->verticalScrollBar()->value();

    const int filter = m_filter->currentData().toInt();
    QString sql = "SELECT a.id, a.created_at, a.level, IFNULL(z.name,'系统'),"
                  " a.message, a.acknowledged FROM alarms a"
                  " LEFT JOIN zones z ON z.id=a.zone_id";
    if (filter >= 0) {
        sql += QStringLiteral(" WHERE a.acknowledged=%1").arg(filter);
    }
    sql += " ORDER BY a.id DESC";

    QSqlQuery q(Database::instance().db());
    q.exec(sql);
    m_table->setRowCount(0);
    while (q.next()) {
        const int row = m_table->rowCount();
        m_table->insertRow(row);
        QTableWidgetItem *timeItem = new QTableWidgetItem(q.value(1).toString());
        timeItem->setData(Qt::UserRole, q.value(0).toInt());
        m_table->setItem(row, 0, timeItem);

        const QString level = q.value(2).toString();
        QTableWidgetItem *levelItem = new QTableWidgetItem(level);
        levelItem->setForeground(QColor(level == QStringLiteral("故障") ? "#e76f51"
                                         : level == QStringLiteral("警告") ? "#e9a23b"
                                                                          : "#3d7edb"));
        m_table->setItem(row, 1, levelItem);
        m_table->setItem(row, 2, new QTableWidgetItem(q.value(3).toString()));
        m_table->setItem(row, 3, new QTableWidgetItem(q.value(4).toString()));
        const bool acked = q.value(5).toInt() == 1;
        QTableWidgetItem *status = new QTableWidgetItem(
            acked ? QStringLiteral("已确认") : QStringLiteral("未确认"));
        status->setForeground(QColor(acked ? "#8b98a5" : "#e76f51"));
        m_table->setItem(row, 4, status);
    }

    if (keepId > 0) {
        for (int row = 0; row < m_table->rowCount(); ++row) {
            if (m_table->item(row, 0)->data(Qt::UserRole).toInt() == keepId) {
                m_table->blockSignals(true);
                m_table->selectRow(row);
                m_table->blockSignals(false);
                break;
            }
        }
    }
    m_table->verticalScrollBar()->setValue(keepScroll);
}

// 确认选中告警并写操作日志；告警 id 藏在表格行的 Qt::UserRole 中
void AlarmPage::acknowledgeSelected()
{
    const int row = m_table->currentRow();
    if (row < 0) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先选择一条告警"));
        return;
    }
    const int id = m_table->item(row, 0)->data(Qt::UserRole).toInt();
    QSqlQuery q(Database::instance().db());
    q.prepare("UPDATE alarms SET acknowledged=1 WHERE id=?");
    q.addBindValue(id);
    q.exec();
    Database::writeLog(m_user, QStringLiteral("告警处理"),
                       QStringLiteral("确认告警 ID=%1").arg(id));
    refresh();
}

void AlarmPage::acknowledgeAll()
{
    QSqlQuery q(Database::instance().db());
    q.exec("UPDATE alarms SET acknowledged=1 WHERE acknowledged=0");
    Database::writeLog(m_user, QStringLiteral("告警处理"), QStringLiteral("批量确认全部告警"));
    refresh();
}

LogPage::LogPage(QWidget *parent)
    : QWidget(parent)
{
    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    QHBoxLayout *header = new QHBoxLayout;
    QLabel *title = new QLabel(QStringLiteral("操作日志"), this);
    title->setStyleSheet("font-size: 16px; font-weight: bold; color: #22313f;");
    header->addWidget(title);
    header->addStretch();
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(QStringLiteral("搜索用户、动作或详情"));
    m_search->setMinimumWidth(240);
    header->addWidget(m_search);
    QPushButton *searchButton = new QPushButton(QStringLiteral("查询"), this);
    QPushButton *refreshButton = new QPushButton(QStringLiteral("刷新"), this);
    searchButton->setObjectName("primaryButton");
    refreshButton->setObjectName("ghostButton");
    header->addWidget(searchButton);
    header->addWidget(refreshButton);
    root->addLayout(header);

    m_table = new QTableWidget(this);
    setupTable(m_table, {QStringLiteral("时间"), QStringLiteral("用户"),
                         QStringLiteral("动作"), QStringLiteral("详情")});
    m_table->setColumnWidth(0, 150);
    m_table->setColumnWidth(1, 100);
    m_table->setColumnWidth(2, 110);
    root->addWidget(m_table, 1);

    connect(searchButton, &QPushButton::clicked, this, &LogPage::refresh);
    connect(refreshButton, &QPushButton::clicked, this, &LogPage::refresh);
    connect(m_search, &QLineEdit::returnPressed, this, &LogPage::refresh);

    refresh();
}

// 按关键词对三列模糊匹配，最多 500 条
void LogPage::refresh()
{
    // 自动刷新时保持滚动位置，否则列表会每秒跳回顶部
    const int keepScroll = m_table->verticalScrollBar()->value();

    QSqlQuery q(Database::instance().db());
    q.prepare("SELECT created_at, username, action, detail FROM logs"
              " WHERE username LIKE ? OR action LIKE ? OR detail LIKE ?"
              " ORDER BY id DESC LIMIT 500");
    const QString keyword = QStringLiteral("%%1%").arg(m_search->text().trimmed());
    q.addBindValue(keyword);
    q.addBindValue(keyword);
    q.addBindValue(keyword);
    q.exec();

    m_table->setRowCount(0);
    while (q.next()) {
        const int row = m_table->rowCount();
        m_table->insertRow(row);
        m_table->setItem(row, 0, new QTableWidgetItem(q.value(0).toString()));
        m_table->setItem(row, 1, new QTableWidgetItem(q.value(1).toString()));
        m_table->setItem(row, 2, new QTableWidgetItem(q.value(2).toString()));
        m_table->setItem(row, 3, new QTableWidgetItem(q.value(3).toString()));
    }
    m_table->verticalScrollBar()->setValue(keepScroll);
}

UserPage::UserPage(QWidget *parent)
    : QWidget(parent)
{
    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    QHBoxLayout *header = new QHBoxLayout;
    QLabel *title = new QLabel(QStringLiteral("用户管理"), this);
    title->setStyleSheet("font-size: 16px; font-weight: bold; color: #22313f;");
    header->addWidget(title);
    header->addStretch();
    QPushButton *addButton = new QPushButton(QStringLiteral("新增用户"), this);
    QPushButton *resetButton = new QPushButton(QStringLiteral("重置密码"), this);
    QPushButton *toggleButton = new QPushButton(QStringLiteral("启用/禁用"), this);
    QPushButton *deleteButton = new QPushButton(QStringLiteral("删除"), this);
    addButton->setObjectName("primaryButton");
    resetButton->setObjectName("ghostButton");
    toggleButton->setObjectName("ghostButton");
    deleteButton->setObjectName("ghostButton");
    header->addWidget(addButton);
    header->addWidget(resetButton);
    header->addWidget(toggleButton);
    header->addWidget(deleteButton);
    root->addLayout(header);

    m_table = new QTableWidget(this);
    setupTable(m_table, {QStringLiteral("用户名"), QStringLiteral("角色"),
                         QStringLiteral("状态"), QStringLiteral("创建时间")});
    m_table->setColumnWidth(0, 160);
    m_table->setColumnWidth(1, 100);
    m_table->setColumnWidth(2, 80);
    root->addWidget(m_table, 1);

    connect(addButton, &QPushButton::clicked, this, &UserPage::addUser);
    connect(resetButton, &QPushButton::clicked, this, &UserPage::resetPassword);
    connect(toggleButton, &QPushButton::clicked, this, &UserPage::toggleEnabled);
    connect(deleteButton, &QPushButton::clicked, this, &UserPage::removeUser);

    refresh();
}

void UserPage::refresh()
{
    const int keepId = selectedUserId();

    QSqlQuery q(Database::instance().db());
    q.exec("SELECT id, username, role, enabled, created_at FROM users ORDER BY id");
    m_table->setRowCount(0);
    while (q.next()) {
        const int row = m_table->rowCount();
        m_table->insertRow(row);
        QTableWidgetItem *name = new QTableWidgetItem(q.value(1).toString());
        name->setData(Qt::UserRole, q.value(0).toInt());
        m_table->setItem(row, 0, name);
        m_table->setItem(row, 1, new QTableWidgetItem(q.value(2).toString()));
        const bool enabled = q.value(3).toInt() == 1;
        QTableWidgetItem *status = new QTableWidgetItem(
            enabled ? QStringLiteral("正常") : QStringLiteral("禁用"));
        status->setForeground(QColor(enabled ? "#1f8a70" : "#e76f51"));
        m_table->setItem(row, 2, status);
        m_table->setItem(row, 3, new QTableWidgetItem(q.value(4).toString()));
    }

    // 刷新后保留原选中用户，方便连续操作
    if (keepId > 0) {
        for (int row = 0; row < m_table->rowCount(); ++row) {
            if (m_table->item(row, 0)->data(Qt::UserRole).toInt() == keepId) {
                m_table->blockSignals(true);
                m_table->selectRow(row);
                m_table->blockSignals(false);
                break;
            }
        }
    }
}

int UserPage::selectedUserId() const
{
    const int row = m_table->currentRow();
    if (row < 0) return 0;
    return m_table->item(row, 0)->data(Qt::UserRole).toInt();
}

void UserPage::addUser()
{
    UserDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    if (dialog.userName().isEmpty() || dialog.password().isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("提示"),
                             QStringLiteral("用户名和密码不能为空"));
        return;
    }
    QSqlQuery q(Database::instance().db());
    q.prepare("INSERT INTO users(username, password, role, enabled, created_at)"
              " VALUES(?,?,?,1,?)");
    q.addBindValue(dialog.userName());
    q.addBindValue(Database::hashPassword(dialog.password()));
    q.addBindValue(dialog.role());
    q.addBindValue(Database::nowText());
    if (!q.exec()) {
        QMessageBox::warning(this, QStringLiteral("提示"),
                             QStringLiteral("用户名已存在或写入失败"));
        return;
    }
    Database::writeLog(m_currentUser, QStringLiteral("用户管理"),
                       QStringLiteral("新增用户：%1").arg(dialog.userName()));
    refresh();
}

void UserPage::resetPassword()
{
    const int id = selectedUserId();
    if (id <= 0) {
        QMessageBox::information(this, QStringLiteral("提示"), QStringLiteral("请先选择用户"));
        return;
    }
    if (QMessageBox::question(this, QStringLiteral("重置密码"),
                              QStringLiteral("将密码重置为 123456？")) != QMessageBox::Yes) {
        return;
    }
    QSqlQuery q(Database::instance().db());
    q.prepare("UPDATE users SET password=? WHERE id=?");
    q.addBindValue(Database::hashPassword("123456"));
    q.addBindValue(id);
    q.exec();
    Database::writeLog(m_currentUser, QStringLiteral("用户管理"),
                       QStringLiteral("重置密码 ID=%1").arg(id));
    QMessageBox::information(this, QStringLiteral("完成"),
                             QStringLiteral("密码已重置为 123456"));
}

void UserPage::removeUser()
{
    const int id = selectedUserId();
    if (id <= 0) {
        QMessageBox::information(this, QStringLiteral("提示"), QStringLiteral("请先选择用户"));
        return;
    }
    QSqlQuery info(Database::instance().db());
    info.prepare("SELECT username FROM users WHERE id=?");
    info.addBindValue(id);
    info.exec();
    if (info.next()) {
        const QString name = info.value(0).toString();
        // 保护内置 admin 与当前登录用户不被删除
        if (name == "admin" || name == m_currentUser) {
            QMessageBox::warning(this, QStringLiteral("提示"),
                                 QStringLiteral("不能删除管理员或当前登录用户"));
            return;
        }
    }
    if (QMessageBox::question(this, QStringLiteral("删除用户"),
                              QStringLiteral("确定删除该用户？")) != QMessageBox::Yes) {
        return;
    }
    QSqlQuery q(Database::instance().db());
    q.prepare("DELETE FROM users WHERE id=?");
    q.addBindValue(id);
    q.exec();
    Database::writeLog(m_currentUser, QStringLiteral("用户管理"),
                       QStringLiteral("删除用户 ID=%1").arg(id));
    refresh();
}

void UserPage::toggleEnabled()
{
    const int id = selectedUserId();
    if (id <= 0) {
        QMessageBox::information(this, QStringLiteral("提示"), QStringLiteral("请先选择用户"));
        return;
    }
    QSqlQuery info(Database::instance().db());
    info.prepare("SELECT username FROM users WHERE id=?");
    info.addBindValue(id);
    info.exec();
    if (info.next()) {
        const QString name = info.value(0).toString();
        // admin 与当前登录用户不能被禁用，否则会把自己锁在系统外
        if (name == "admin" || name == m_currentUser) {
            QMessageBox::warning(this, QStringLiteral("提示"),
                                 QStringLiteral("不能禁用管理员或当前登录用户"));
            return;
        }
    }
    QSqlQuery q(Database::instance().db());
    q.prepare("UPDATE users SET enabled=1-enabled WHERE id=?");
    q.addBindValue(id);
    q.exec();
    Database::writeLog(m_currentUser, QStringLiteral("用户管理"),
                       QStringLiteral("切换用户状态 ID=%1").arg(id));
    refresh();
}