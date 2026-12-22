#include <QApplication>
#include <QDir>
#include <QMessageBox>

#include "core/appcontroller.h"
#include "ui/mainwindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("DormPowerMonitor"));
    QApplication::setOrganizationName(QStringLiteral("dgut-qt-course"));

    AppController controller;
    const QString dbPath = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("electric_monitor.db"));
    if (!controller.start(dbPath)) {
        QMessageBox::critical(nullptr, QStringLiteral("启动失败"),
                              QStringLiteral("数据库初始化失败，请检查程序目录是否可写。"));
        return 1;
    }

    MainWindow window(&controller);
    window.show();
    return app.exec();
}