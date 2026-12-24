#ifndef POLICYPAGE_H
#define POLICYPAGE_H

#include <QWidget>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLineEdit;
class QSpinBox;
class QTableWidget;
class QTimeEdit;

// 控制策略：光感阈值、定时开关、人体感应延时
class PolicyPage : public QWidget
{
    Q_OBJECT
public:
    explicit PolicyPage(QWidget *parent = nullptr);
    void setUser(const QString &user) { m_user = user; }
    void refresh();

private slots:
    void onTypeChanged();
    void onTableSelected();
    void savePolicy();
    void newPolicy();
    void deletePolicy();
    void togglePolicy();

private:
    void loadZones();
    void setFormEnabled();
    void clearForm();

    QString m_user;
    QTableWidget *m_table = nullptr;
    QLineEdit *m_name = nullptr;
    QComboBox *m_type = nullptr;
    QComboBox *m_zone = nullptr;
    QDoubleSpinBox *m_threshold = nullptr;
    QTimeEdit *m_start = nullptr;
    QTimeEdit *m_end = nullptr;
    QSpinBox *m_brightness = nullptr;
    QSpinBox *m_delay = nullptr;
    QCheckBox *m_enabled = nullptr;
    QLineEdit *m_description = nullptr;
    // 0=新建策略，>0=编辑已有策略
    int m_editId = 0;
};

#endif // POLICYPAGE_H