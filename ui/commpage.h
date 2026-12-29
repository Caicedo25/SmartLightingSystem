#ifndef COMMPAGE_H
#define COMMPAGE_H

#include "../net/protocol.h"

#include <QAbstractTableModel>
#include <QVector>
#include <QWidget>

class Simulator;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTableView;

// 通信报文的 Model/View 模型：环形保留最近若干帧，
// 新帧追加到末尾并通知视图刷新，选中行可查看完整 JSON。
class CommFrameModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Column {
        ColTime = 0,
        ColDir,
        ColType,
        ColSummary,
        ColRaw,
        ColCount
    };

    explicit CommFrameModel(QObject *parent = nullptr);

    void append(const proto::FrameRecord &record);
    void clear();
    QString rawAt(int row) const;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;

private:
    QVector<proto::FrameRecord> m_frames;
    int m_limit = 400;
};

// 设备通信链路页：连接状态、报文收发记录与链路异常验证入口
class CommPage : public QWidget
{
    Q_OBJECT
public:
    explicit CommPage(Simulator *simulator, QWidget *parent = nullptr);
    void refresh();

private slots:
    void onFrame(const proto::FrameRecord &record);
    void onLinkChanged(bool connected, const QString &detail);
    void reconnectLink();
    void rebootNode();
    void queryLamp();
    void showRawSelection();
    void clearFrames();

private:
    void buildUi();
    void updateStatus();

    Simulator *m_sim = nullptr;
    CommFrameModel *m_model = nullptr;
    QTableView *m_view = nullptr;
    QPlainTextEdit *m_raw = nullptr;
    QSpinBox *m_lampId = nullptr;

    QLabel *m_badge = nullptr;
    QLabel *m_linkValue = nullptr;
    QLabel *m_nodeValue = nullptr;
    QLabel *m_rttValue = nullptr;
    QLabel *m_frameValue = nullptr;
    QLabel *m_pendingValue = nullptr;
    QLabel *m_lastRxValue = nullptr;
    QString m_stateText = QStringLiteral("未连接");
};

#endif // COMMPAGE_H