#pragma once

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QStringList>
#include "protocol.h"

class QTcpServer;
class QTcpSocket;
class QTimer;

// 网络工作对象：运行在独立 QThread 中，负责 TCP 监听、按行拆包、
// JSON 解析校验、注册/心跳状态跟踪和命令发送。结果通过信号交给主线程。
class NetworkWorker : public QObject
{
    Q_OBJECT
public:
    explicit NetworkWorker(quint16 port, QObject *parent = nullptr);
    ~NetworkWorker() override;

public slots:
    void start();
    void stop();
    void sendJson(const QJsonObject &obj);

signals:
    void listening(quint16 port);
    void listenFailed(const QString &error);

    void rawMessage(const QString &direction, const QString &deviceId, const QString &msgType,
                    qint64 seq, bool ok, const QString &text);
    void registerReceived(const QString &gatewayId, const QStringList &rooms);
    void telemetryReceived(const protocol::Telemetry &telemetry);
    void heartbeatReceived(const QString &deviceId, qint64 timestamp, qint64 seq);
    void eventReceived(const QString &deviceId, const QString &event, double value, qint64 seq);
    void ackReceived(const QString &deviceId, qint64 seq, const QString &status, const QString &err);
    void protocolError(const QString &reason, const QString &text);
    void deviceTimedOut(const QString &deviceId);
    void gatewayDisconnected(const QString &gatewayId);
    void sendFailed(const QString &deviceId, qint64 seq, const QString &err);

private slots:
    void onNewConnection();
    void onHeartbeatCheck();

private:
    struct Client {
        QByteArray buffer;
        QString gatewayId;
    };

    void onReadyRead(QTcpSocket *socket);
    void onDisconnected(QTcpSocket *socket);
    void processLine(QTcpSocket *socket, const QByteArray &line, const QString &text);
    void dropGateway(QTcpSocket *socket);

    quint16 m_port = protocol::kDefaultPort;
    QTcpServer *m_server = nullptr;
    QTimer *m_heartbeatTimer = nullptr;

    QHash<QTcpSocket *, Client> m_clients;
    QHash<QString, QTcpSocket *> m_gatewaySockets;
    QHash<QString, QString> m_deviceGateway; // device_id -> gateway_id
    QHash<QString, qint64> m_lastSeen;       // device_id -> 最近一次收到报文的时间(ms)
    QSet<QString> m_online;
};