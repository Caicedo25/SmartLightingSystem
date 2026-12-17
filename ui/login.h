#ifndef LOGIN_H
#define LOGIN_H

#include <QDialog>

class QLineEdit;
class QLabel;

class LoginDialog : public QDialog
{
    Q_OBJECT
public:
    explicit LoginDialog(QWidget *parent = nullptr);

    QString userName() const { return m_userName; }
    QString role() const { return m_role; }

private slots:
    void tryLogin();

private:
    QLineEdit *m_userEdit = nullptr;
    QLineEdit *m_passEdit = nullptr;
    QLabel *m_errorLabel = nullptr;
    QString m_userName;
    QString m_role;
};

#endif // LOGIN_H