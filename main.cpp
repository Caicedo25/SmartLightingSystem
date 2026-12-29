#include "core/database.h"
#include "ui/login.h"
#include "ui/mainwindow.h"

#include <QApplication>
#include <QDebug>
#include <QDir>
#include <QMessageBox>
#include <QTimer>

// 入口：打开 SQLite -> 登录 -> 主窗口 -> 事件循环
int main(int argc, char *argv[])
{
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication app(argc, argv);
    app.setStyle("Fusion");
    app.setApplicationName(QStringLiteral("SmartLighting"));

    // 数据库固定在 exe 同级 data/ 下，打包后随程序一起携带
    const QString dbPath = QDir(QCoreApplication::applicationDirPath())
                               .filePath(QStringLiteral("data/lighting.db"));
    if (!Database::instance().open(dbPath)) {
        QMessageBox::critical(nullptr, QStringLiteral("数据库错误"),
                              QStringLiteral("无法打开数据库：%1").arg(Database::instance().lastError()));
        return 1;
    }

    // --capture：自动遍历各页面截图，供报告配图使用
    const QStringList args = app.arguments();
    if (args.contains("--capture")) {
        qputenv("SMARTLIGHT_DEMO", "1");
        QString outDir = QCoreApplication::applicationDirPath();
        const int index = args.indexOf("--out");
        if (index >= 0 && index + 1 < args.size()) {
            outDir = args.at(index + 1);
        }
        QDir().mkpath(outDir);

        LoginDialog *login = new LoginDialog;
        login->show();
        QTimer::singleShot(500, [login, outDir]() {
            login->grab().save(outDir + "/01-login.png");
            login->hide();
            login->deleteLater();

            MainWindow *window = new MainWindow(QStringLiteral("admin"),
                                                QStringLiteral("管理员"));
            window->resize(1280, 800);
            window->show();

            QTimer *shot = new QTimer(window);
            shot->setInterval(900);
            static int page = 0;
            const QStringList names = {
                "02-dashboard", "03-devices", "04-policies", "05-energy",
                "06-alarms", "07-comm", "08-logs", "09-users"
            };
            QObject::connect(shot, &QTimer::timeout, window, [window, shot, outDir, names]() {
                if (page >= window->pageCount()) {
                    shot->stop();
                    window->close();
                    qApp->quit();
                    return;
                }
                window->setPage(page);
                QApplication::processEvents();
                window->grab().save(QStringLiteral("%1/%2.png")
                                        .arg(outDir, names.value(page)));
                ++page;
            });
            QTimer::singleShot(2200, shot, [shot]() { shot->start(); });
        });
        return app.exec();
    }

    // 登录成功后把用户名和角色交给主窗口
    LoginDialog login;
    if (login.exec() != QDialog::Accepted) {
        return 0;
    }

    MainWindow window(login.userName(), login.role());
    window.show();
    return app.exec();
}