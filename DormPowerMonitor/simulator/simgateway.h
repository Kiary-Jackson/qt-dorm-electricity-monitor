#pragma once

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QStringList>
#include <random>
#include "protocol.h"

class QTcpSocket;
class QTimer;

// 独立运行的宿舍用电模拟器核心：作为 TCP 客户端连接 Qt 端，按协议上报
// register / heartbeat / telemetry，响应 command 并回复 ack，支持故障注入。
class SimGateway : public QObject
{
    Q_OBJECT
public:
    struct Options {
        QString host = QStringLiteral("127.0.0.1");
        quint16 port = protocol::kDefaultPort;
        QString gatewayId = QStringLiteral("GW-1");
        QString buildingPrefix = QStringLiteral("1");
        int floors = 3;
        int roomsPerFloor = 4;
        int intervalSec = 5;
        quint32 seed = 20261222;
    };

    explicit SimGateway(const Options &opt, QObject *parent = nullptr);

public slots:
    void start();
    void handleCliLine(const QString &line);

private slots:
    void onConnected();
    void onDisconnected();
    void onReadyRead();
    void onTick();

private:
    struct Node {
        QString id;
        double basePower = 250.0;
        double extraPower = 0.0;
        qint64 extraUntil = 0;
        bool switchOn = true;
        bool offline = false;
        qint64 offlineUntil = 0;
        double energyKwh = 0.0;
        double temperature = 28.0;
        double voltage = 220.0;
        double pf = 0.95;
        double power = 0.0;
        double current = 0.0;
        qint64 seq = 0;
        qint64 lastSentMs = 0;
        QJsonObject lastTelemetry;
    };

    void buildNodes();
    void connectToHost();
    void sendObject(const QJsonObject &obj);
    void sendRaw(const QByteArray &bytes);
    void handleCommand(const protocol::ParsedMessage &msg);
    void simulateAndSend(qint64 now);
    Node *findNode(const QString &id);
    double uni();

    Options m_opt;
    int m_intervalSec = 5;
    QTcpSocket *m_socket = nullptr;
    QTimer *m_tickTimer = nullptr;
    QTimer *m_reconnectTimer = nullptr;
    QByteArray m_buffer;
    QList<Node> m_nodes;
    QHash<QString, int> m_index;
    std::mt19937 m_rng;
    int m_elapsedSec = 0;
    int m_reconnectDelayMs = 3000;
    bool m_noAck = false;
};