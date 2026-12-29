#include "commpage.h"

#include "../core/simulator.h"
#include "../net/lampclient.h"

#include <QColor>
#include <QDateTime>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QTableView>
#include <QTimer>
#include <QVBoxLayout>
#include <QVariant>

// ---------------------------- CommFrameModel ----------------------------

CommFrameModel::CommFrameModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

void CommFrameModel::append(const proto::FrameRecord &record)
{
    if (m_frames.size() >= m_limit) {
        beginRemoveRows(QModelIndex(), 0, 0);
        m_frames.removeFirst();
        endRemoveRows();
    }
    const int row = m_frames.size();
    beginInsertRows(QModelIndex(), row, row);
    m_frames.append(record);
    endInsertRows();
}

void CommFrameModel::clear()
{
    beginResetModel();
    m_frames.clear();
    endResetModel();
}

QString CommFrameModel::rawAt(int row) const
{
    if (row < 0 || row >= m_frames.size()) {
        return QString();
    }
    return m_frames.at(row).raw;
}

int CommFrameModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_frames.size();
}

int CommFrameModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColCount;
}

QVariant CommFrameModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_frames.size()) {
        return QVariant();
    }
    const proto::FrameRecord &frame = m_frames.at(index.row());

    if (role == Qt::ToolTipRole) {
        return frame.raw;
    }
    if (role == Qt::ForegroundRole) {
        if (index.column() == ColDir) {
            return frame.dir == proto::Up ? QColor("#1f8a70") : QColor("#2f6fa8");
        }
        if (index.column() == ColType) {
            if (frame.type == QStringLiteral("event")) {
                return QColor("#e76f51");
            }
            if (frame.type == QStringLiteral("ack")) {
                return QColor("#8b5cf6");
            }
        }
    }
    if (role == Qt::TextAlignmentRole) {
        return QVariant(int(Qt::AlignLeft | Qt::AlignVCenter));
    }
    if (role != Qt::DisplayRole) {
        return QVariant();
    }

    switch (index.column()) {
    case ColTime:    return frame.time;
    case ColDir:     return proto::dirLabel(frame.dir);
    case ColType:    return proto::typeLabel(frame.type);
    case ColSummary: return frame.summary;
    case ColRaw:     return frame.raw;
    default:         return QVariant();
    }
}

QVariant CommFrameModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole) {
        return QVariant();
    }
    if (orientation == Qt::Vertical) {
        return section + 1;
    }
    static const char *titles[ColCount] = {"时间", "方向", "报文类型", "关键字段摘要", "原始帧"};
    if (section < 0 || section >= ColCount) {
        return QVariant();
    }
    return QString::fromUtf8(titles[section]);
}

// ------------------------------ CommPage ------------------------------

namespace {

QLabel *makeCaption(const QString &text, QWidget *parent)
{
    QLabel *label = new QLabel(text, parent);
    label->setStyleSheet("color: #8b98a5; font-size: 9px;");
    return label;
}

QLabel *makeValue(QWidget *parent)
{
    QLabel *label = new QLabel(QStringLiteral("-"), parent);
    label->setStyleSheet("color: #22313f; font-size: 15px; font-weight: bold;");
    return label;
}

QFrame *makeCard(const QString &caption, QLabel **value, QWidget *parent)
{
    QFrame *card = new QFrame(parent);
    card->setObjectName("statCard");
    QVBoxLayout *layout = new QVBoxLayout(card);
    layout->setContentsMargins(12, 9, 12, 9);
    layout->setSpacing(3);
    layout->addWidget(makeCaption(caption, card));
    *value = makeValue(card);
    layout->addWidget(*value);
    return card;
}

} // namespace

CommPage::CommPage(Simulator *simulator, QWidget *parent)
    : QWidget(parent)
    , m_sim(simulator)
{
    buildUi();

    connect(m_sim, &Simulator::frameLogged, this, &CommPage::onFrame);
    connect(m_sim, &Simulator::linkStateChanged, this, &CommPage::onLinkChanged);
    updateStatus();
}

void CommPage::buildUi()
{
    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    QHBoxLayout *titleRow = new QHBoxLayout;
    QLabel *title = new QLabel(QStringLiteral("设备通信链路"), this);
    title->setStyleSheet("font-size: 16px; font-weight: bold; color: #22313f;");
    titleRow->addWidget(title);

    m_badge = new QLabel(QStringLiteral("监测中"), this);
    m_badge->setObjectName("headerTag");
    m_badge->setStyleSheet("background: #eaf7f4; color: #1f8a70; border-radius: 9px;"
                           "padding: 3px 10px; font-size: 9px;");
    titleRow->addSpacing(10);
    titleRow->addWidget(m_badge);
    titleRow->addStretch();
    root->addLayout(titleRow);

    QLabel *sub = new QLabel(
        QStringLiteral("灯具节点通过本地 TCP（JSON 帧）上报光照、人体感应与灯具状态；"
                       "控制命令下发后由节点应答，下方记录全部收发报文。"),
        this);
    sub->setStyleSheet("color: #8b98a5; font-size: 10px;");
    root->addWidget(sub);

    // 链路状态卡片
    QHBoxLayout *cards = new QHBoxLayout;
    cards->setSpacing(10);
    cards->addWidget(makeCard(QStringLiteral("链路状态"), &m_linkValue, this));
    cards->addWidget(makeCard(QStringLiteral("节点标识"), &m_nodeValue, this));
    cards->addWidget(makeCard(QStringLiteral("心跳往返"), &m_rttValue, this));
    cards->addWidget(makeCard(QStringLiteral("收 / 发帧数"), &m_frameValue, this));
    cards->addWidget(makeCard(QStringLiteral("待确认命令"), &m_pendingValue, this));
    cards->addWidget(makeCard(QStringLiteral("最后上报"), &m_lastRxValue, this));
    root->addLayout(cards);

    // 操作栏
    QHBoxLayout *toolbar = new QHBoxLayout;
    toolbar->setSpacing(8);
    toolbar->addWidget(new QLabel(QStringLiteral("灯具编号"), this));
    m_lampId = new QSpinBox(this);
    m_lampId->setRange(1, 999);
    m_lampId->setValue(1);
    m_lampId->setFixedWidth(74);
    toolbar->addWidget(m_lampId);

    QPushButton *queryButton = new QPushButton(QStringLiteral("查询状态"), this);
    queryButton->setObjectName("ghostButton");
    QPushButton *rebootButton = new QPushButton(QStringLiteral("模拟节点重启"), this);
    rebootButton->setObjectName("ghostButton");
    QPushButton *reconnectButton = new QPushButton(QStringLiteral("断开并重连"), this);
    reconnectButton->setObjectName("ghostButton");
    QPushButton *clearButton = new QPushButton(QStringLiteral("清空报文"), this);
    clearButton->setObjectName("ghostButton");
    toolbar->addWidget(queryButton);
    toolbar->addWidget(rebootButton);
    toolbar->addWidget(reconnectButton);
    toolbar->addWidget(clearButton);
    toolbar->addStretch();
    root->addLayout(toolbar);

    connect(queryButton, &QPushButton::clicked, this, &CommPage::queryLamp);
    connect(rebootButton, &QPushButton::clicked, this, &CommPage::rebootNode);
    connect(reconnectButton, &QPushButton::clicked, this, &CommPage::reconnectLink);
    connect(clearButton, &QPushButton::clicked, this, &CommPage::clearFrames);

    QSplitter *splitter = new QSplitter(Qt::Vertical, this);

    m_model = new CommFrameModel(this);
    m_view = new QTableView(splitter);
    m_view->setModel(m_model);
    m_view->verticalHeader()->setVisible(false);
    m_view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_view->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_view->setSelectionMode(QAbstractItemView::SingleSelection);
    m_view->setAlternatingRowColors(true);
    m_view->setWordWrap(false);
    m_view->horizontalHeader()->setStretchLastSection(true);
    m_view->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_view->setColumnWidth(CommFrameModel::ColTime, 96);
    m_view->setColumnWidth(CommFrameModel::ColDir, 68);
    m_view->setColumnWidth(CommFrameModel::ColType, 76);
    m_view->setColumnWidth(CommFrameModel::ColSummary, 330);
    splitter->addWidget(m_view);

    m_raw = new QPlainTextEdit(splitter);
    m_raw->setReadOnly(true);
    m_raw->setPlaceholderText(QStringLiteral("选中一条报文查看完整 JSON 帧"));
    m_raw->setStyleSheet("background: #fbfcfd; border: 1px solid #e6ebf1; border-radius: 8px;"
                         "font-family: Consolas, monospace; font-size: 10px; color: #3b4b5b;");
    splitter->addWidget(m_raw);
    splitter->setStretchFactor(0, 4);
    splitter->setStretchFactor(1, 1);
    root->addWidget(splitter, 1);

    connect(m_view->selectionModel(), &QItemSelectionModel::currentRowChanged,
            this, &CommPage::showRawSelection);
    connect(m_model, &QAbstractItemModel::rowsInserted, this, [this]() {
        // 自动滚动到最新一帧，模拟实时抓包
        m_view->scrollToBottom();
    });
}

void CommPage::onFrame(const proto::FrameRecord &record)
{
    m_model->append(record);
}

void CommPage::onLinkChanged(bool connected, const QString &detail)
{
    m_stateText = detail;
    m_badge->setText(connected ? QStringLiteral("链路正常") : QStringLiteral("链路异常"));
    m_badge->setStyleSheet(connected
                               ? QStringLiteral("background: #eaf7f4; color: #1f8a70;"
                                                "border-radius: 9px; padding: 3px 10px;"
                                                "font-size: 9px;")
                               : QStringLiteral("background: #fdeceb; color: #c0392b;"
                                                "border-radius: 9px; padding: 3px 10px;"
                                                "font-size: 9px;"));
    updateStatus();
}

void CommPage::updateStatus()
{
    LampClient *client = m_sim->client();
    const bool online = client->isConnected();
    m_linkValue->setText(online ? QStringLiteral("已连接") : QStringLiteral("未连接"));
    m_linkValue->setStyleSheet(online
                                   ? QStringLiteral("color: #1f8a70; font-size: 15px;"
                                                    "font-weight: bold;")
                                   : QStringLiteral("color: #c0392b; font-size: 15px;"
                                                    "font-weight: bold;"));
    m_linkValue->setToolTip(m_stateText);

    m_nodeValue->setText(client->nodeId().isEmpty() ? QStringLiteral("-") : client->nodeId());
    m_rttValue->setText(client->rttMs() > 0 ? QStringLiteral("%1 ms").arg(client->rttMs())
                                            : QStringLiteral("-"));
    m_frameValue->setText(QStringLiteral("%1 / %2").arg(client->rxCount()).arg(client->txCount()));
    m_pendingValue->setText(QString::number(client->pendingCount()));

    const QDateTime last = client->lastRxTime();
    m_lastRxValue->setText(last.isValid() ? last.toString("HH:mm:ss") : QStringLiteral("-"));
}

void CommPage::refresh()
{
    updateStatus();
}

void CommPage::showRawSelection()
{
    const QModelIndex index = m_view->currentIndex();
    if (!index.isValid()) {
        return;
    }
    m_raw->setPlainText(m_model->rawAt(index.row()));
}

void CommPage::clearFrames()
{
    m_model->clear();
    m_raw->clear();
}

void CommPage::queryLamp()
{
    LampClient *client = m_sim->client();
    if (!client->isConnected()) {
        m_stateText = QStringLiteral("链路未连接，命令无法下发");
        updateStatus();
        return;
    }
    client->sendCommand(m_lampId->value(), QStringLiteral("query"), 0,
                        QStringLiteral("manual"));
}

void CommPage::rebootNode()
{
    m_sim->client()->sendCommand(0, QStringLiteral("reboot"), 0, QStringLiteral("manual"));
}

void CommPage::reconnectLink()
{
    LampClient *client = m_sim->client();
    const QString host = client->host();
    const quint16 port = client->port();
    client->disconnectFromNode();
    // 略等节点释放旧连接后再重连，观察重连握手与全量状态同步
    QTimer::singleShot(800, this, [client, host, port]() {
        client->connectToNode(host, port);
    });
}