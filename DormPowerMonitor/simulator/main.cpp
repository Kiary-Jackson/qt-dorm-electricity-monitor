#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QMetaObject>
#include <iostream>
#include <string>
#include <thread>

#include "simgateway.h"

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("ElectricSim"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("智慧宿舍用电模拟器：独立进程，通过 TCP 向 Qt 端上报模拟节点数据。"));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption hostOpt(QStringLiteral("host"), QStringLiteral("Qt 端地址"), QStringLiteral("host"), QStringLiteral("127.0.0.1"));
    QCommandLineOption portOpt(QStringLiteral("port"), QStringLiteral("Qt 端监听端口"), QStringLiteral("port"), QString::number(protocol::kDefaultPort));
    QCommandLineOption gwOpt(QStringLiteral("gateway"), QStringLiteral("网关标识"), QStringLiteral("id"), QStringLiteral("GW-1"));
    QCommandLineOption bldOpt(QStringLiteral("building"), QStringLiteral("楼栋前缀，如 1 对应 1号楼"), QStringLiteral("prefix"), QStringLiteral("1"));
    QCommandLineOption floorsOpt(QStringLiteral("floors"), QStringLiteral("楼层数"), QStringLiteral("n"), QStringLiteral("3"));
    QCommandLineOption roomsOpt(QStringLiteral("rooms"), QStringLiteral("每层房间数"), QStringLiteral("n"), QStringLiteral("4"));
    QCommandLineOption intervalOpt(QStringLiteral("interval"), QStringLiteral("遥测上报周期（秒，1-60）"), QStringLiteral("s"), QStringLiteral("5"));
    QCommandLineOption seedOpt(QStringLiteral("seed"), QStringLiteral("随机种子"), QStringLiteral("n"), QStringLiteral("20261222"));
    parser.addOptions({hostOpt, portOpt, gwOpt, bldOpt, floorsOpt, roomsOpt, intervalOpt, seedOpt});
    parser.process(app);

    SimGateway::Options opt;
    opt.host = parser.value(hostOpt);
    opt.port = static_cast<quint16>(parser.value(portOpt).toUInt());
    opt.gatewayId = parser.value(gwOpt);
    opt.buildingPrefix = parser.value(bldOpt);
    opt.floors = parser.value(floorsOpt).toInt();
    opt.roomsPerFloor = parser.value(roomsOpt).toInt();
    opt.intervalSec = parser.value(intervalOpt).toInt();
    opt.seed = parser.value(seedOpt).toUInt();

    SimGateway gateway(opt);
    gateway.start();

    qInfo().noquote() << QStringLiteral("输入 help 查看可用注入命令。");
    // 后台线程读取标准输入，转成队列调用交给主线程处理，避免阻塞定时器。
    std::thread inputThread([&gateway]() {
        std::string line;
        while (std::getline(std::cin, line)) {
            const QString text = QString::fromUtf8(line.c_str());
            QMetaObject::invokeMethod(&gateway, [&gateway, text]() { gateway.handleCliLine(text); }, Qt::QueuedConnection);
        }
    });
    inputThread.detach();

    return app.exec();
}