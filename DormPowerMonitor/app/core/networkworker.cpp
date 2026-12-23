#include "networkworker.h"

#include <QDateTime>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

namespace {
const QSet<QString> kKnownTypes = {
    QStringLiteral("register"), QStringLiteral("heartbeat"), QStringLiteral("telemetry"),
    QStringLiteral("event"), QStringLiteral("command"), QStringLiteral("ack")
};
qint64 nowMs()
{
    return QDateTime::currentMSecsSinceEpoch();
}
} // namespace

NetworkWorker::NetworkWorker(quint16 port, QObject *parent)
    : QObject(parent), m_port(port)
{
}

NetworkWorker::~NetworkWorker() = default;

void NetworkWorker::start()
{
    if (m_server)
        return;
    m_server = new QTcpServer(this);
    connect(m_server, &QTcpServer::newConnection, this, &NetworkWorker::onNewConnection);
    if (!m_server->listen(QHostAddress::LocalHost, m_port)) {
        const QString err = m_server->errorString();
        m_server->deleteLater();
        m_server = nullptr;
        emit listenFailed(err);
        return;
    }
    m_heartbeatTimer = new QTimer(this);
    m_heartbeatTimer->setInterval(1000);
    connect(m_heartbeatTimer, &QTimer::timeout, this, &NetworkWorker::onHeartbeatCheck);
    m_heartbeatTimer->start();
    emit listening(m_server->serverPort());
}

void NetworkWorker::stop()
{
    if (m_heartbeatTimer) {
        m_heartbeatTimer->stop();
    }
    const QList<QTcpSocket *> sockets = m_clients.keys();
    for (QTcpSocket *s : sockets) {
        s->disconnect(this);
        s->abort();
        s->deleteLater();
    }
    m_clients.clear();
    m_gatewaySockets.clear();
    m_deviceGateway.clear();
    m_lastSeen.clear();
    m_online.clear();
    if (m_server) {
        m_server->close();
        m_server->deleteLater();
        m_server = nullptr;
    }
}

void NetworkWorker::onNewConnection()
{
    while (m_server && m_server->hasPendingConnections()) {
        QTcpSocket *socket = m_server->nextPendingConnection();
        socket->setParent(this);
        m_clients.insert(socket, Client{});
        connect(socket, &QTcpSocket::readyRead, this, [this, socket]() { onReadyRead(socket); });
        connect(socket, &QTcpSocket::disconnected, this, [this, socket]() { onDisconnected(socket); });
    }
}

void NetworkWorker::onReadyRead(QTcpSocket *socket)
{
    auto it = m_clients.find(socket);
    if (it == m_clients.end())
        return;
    it->buffer += socket->readAll();

    while (true) {
        const int idx = it->buffer.indexOf('\n');
        if (idx < 0) {
            if (it->buffer.size() > protocol::kMaxLineBytes) {
                const QString partial = QString::fromUtf8(it->buffer.left(200));
                it->buffer.clear();
                emit protocolError(QStringLiteral("line_too_long"), partial);
                emit rawMessage(QStringLiteral("RX"), QStringLiteral("-"), QStringLiteral("-"), -1, false,
                                partial);
            }
            break;
        }
        QByteArray line = it->buffer.left(idx);
        it->buffer.remove(0, idx + 1);
        if (line.endsWith('\r'))
            line.chop(1);
        if (line.trimmed().isEmpty())
            continue;
        const QString text = QString::fromUtf8(line);
        processLine(socket, line, text);
        // processLine 可能触发断开连接并从 m_clients 移除 socket
        if (!m_clients.contains(socket))
            break;
        it = m_clients.find(socket);
    }
}

void NetworkWorker::processLine(QTcpSocket *socket, const QByteArray &line, const QString &text)
{
    const protocol::ParsedMessage msg = protocol::parseLine(line);
    if (!msg.ok) {
        emit rawMessage(QStringLiteral("RX"), QStringLiteral("-"), QStringLiteral("-"), -1, false, text);
        emit protocolError(msg.error, text);
        return;
    }
    if (!kKnownTypes.contains(msg.msgType)) {
        emit rawMessage(QStringLiteral("RX"), msg.deviceId, msg.msgType, msg.seq, false, text);
        emit protocolError(QStringLiteral("unknown_msg_type"), text);
        return;
    }

    if (msg.msgType == QLatin1String("register")) {
        QStringList rooms;
        const QJsonArray arr = msg.payload.value(QStringLiteral("rooms")).toArray();
        for (const QJsonValue &v : arr) {
            const QString id = v.toString();
            if (!id.isEmpty() && !rooms.contains(id))
                rooms << id;
        }
        if (rooms.isEmpty()) {
            emit rawMessage(QStringLiteral("RX"), msg.deviceId, msg.msgType, msg.seq, false, text);
            emit protocolError(QStringLiteral("empty_register_rooms"), text);
            return;
        }
        const QString gatewayId = msg.deviceId;
        m_clients[socket].gatewayId = gatewayId;
        m_gatewaySockets.insert(gatewayId, socket);
        const qint64 now = nowMs();
        for (const QString &room : rooms) {
            m_deviceGateway.insert(room, gatewayId);
            m_lastSeen.insert(room, now);
            m_online.insert(room);
        }
        emit rawMessage(QStringLiteral("RX"), gatewayId, msg.msgType, msg.seq, true, text);
        emit registerReceived(gatewayId, rooms);
        sendJson(protocol::makeAck(gatewayId, msg.seq, now, true));
        return;
    }

    // 其余消息均要求设备已注册。
    if (!m_deviceGateway.contains(msg.deviceId)) {
        emit rawMessage(QStringLiteral("RX"), msg.deviceId, msg.msgType, msg.seq, false, text);
        emit protocolError(QStringLiteral("unknown_device"), text);
        return;
    }

    if (msg.msgType == QLatin1String("telemetry")) {
        protocol::Telemetry t;
        QString err;
        if (!protocol::decodeTelemetry(msg, &t, &err)) {
            emit rawMessage(QStringLiteral("RX"), msg.deviceId, msg.msgType, msg.seq, false, text);
            emit protocolError(err, text);
            return;
        }
        m_lastSeen.insert(msg.deviceId, nowMs());
        m_online.insert(msg.deviceId);
        emit rawMessage(QStringLiteral("RX"), msg.deviceId, msg.msgType, msg.seq, true, text);
        emit telemetryReceived(t);
        return;
    }

    if (msg.msgType == QLatin1String("heartbeat")) {
        m_lastSeen.insert(msg.deviceId, nowMs());
        m_online.insert(msg.deviceId);
        emit rawMessage(QStringLiteral("RX"), msg.deviceId, msg.msgType, msg.seq, true, text);
        emit heartbeatReceived(msg.deviceId, msg.timestamp, msg.seq);
        return;
    }

    if (msg.msgType == QLatin1String("event")) {
        const QString ev = msg.payload.value(QStringLiteral("event")).toString();
        const double value = msg.payload.value(QStringLiteral("value")).toDouble(0.0);
        if (ev.isEmpty()) {
            emit rawMessage(QStringLiteral("RX"), msg.deviceId, msg.msgType, msg.seq, false, text);
            emit protocolError(QStringLiteral("missing_event"), text);
            return;
        }
        emit rawMessage(QStringLiteral("RX"), msg.deviceId, msg.msgType, msg.seq, true, text);
        emit eventReceived(msg.deviceId, ev, value, msg.seq);
        return;
    }

    if (msg.msgType == QLatin1String("ack")) {
        // 协议约定 status/err 位于报文顶层；同时兼容放在 payload 内的写法。
        const QJsonObject ackObj = msg.raw.contains(QStringLiteral("status")) ? msg.raw : msg.payload;
        const QString status = ackObj.value(QStringLiteral("status")).toString();
        const QString err = ackObj.value(QStringLiteral("err")).toString();
        emit rawMessage(QStringLiteral("RX"), msg.deviceId, msg.msgType, msg.seq, true, text);
        emit ackReceived(msg.deviceId, msg.seq, status, err);
        return;
    }

    // Qt 端不应收到 command 类型（那是下行消息），按未知类型处理。
    emit rawMessage(QStringLiteral("RX"), msg.deviceId, msg.msgType, msg.seq, false, text);
    emit protocolError(QStringLiteral("unexpected_msg_type"), text);
}

void NetworkWorker::sendJson(const QJsonObject &obj)
{
    const QString deviceId = obj.value(QStringLiteral("device_id")).toString();
    const QString msgType = obj.value(QStringLiteral("msg_type")).toString();
    const qint64 seq = static_cast<qint64>(obj.value(QStringLiteral("seq")).toDouble(-1));
    const QString text = QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));

    QTcpSocket *socket = nullptr;
    const QString gatewayId = m_deviceGateway.value(deviceId);
    if (!gatewayId.isEmpty())
        socket = m_gatewaySockets.value(gatewayId, nullptr);

    if (!socket || socket->state() != QAbstractSocket::ConnectedState) {
        emit rawMessage(QStringLiteral("TX"), deviceId, msgType, seq, false, text);
        emit sendFailed(deviceId, seq, QStringLiteral("device_offline"));
        return;
    }
    socket->write(protocol::toLine(obj));
    emit rawMessage(QStringLiteral("TX"), deviceId, msgType, seq, true, text);
}

void NetworkWorker::onHeartbeatCheck()
{
    const qint64 now = nowMs();
    const QList<QString> devices = m_online.values();
    for (const QString &deviceId : devices) {
        const qint64 last = m_lastSeen.value(deviceId, 0);
        if (last > 0 && now - last > protocol::kOfflineTimeoutMs) {
            m_online.remove(deviceId);
            emit deviceTimedOut(deviceId);
        }
    }
}

void NetworkWorker::dropGateway(QTcpSocket *socket)
{
    const QString gatewayId = m_clients.value(socket).gatewayId;
    if (gatewayId.isEmpty())
        return;
    m_gatewaySockets.remove(gatewayId);
    const QList<QString> devices = m_deviceGateway.keys();
    for (const QString &dev : devices) {
        if (m_deviceGateway.value(dev) == gatewayId) {
            m_deviceGateway.remove(dev);
            m_lastSeen.remove(dev);
            m_online.remove(dev);
        }
    }
    emit gatewayDisconnected(gatewayId);
}

void NetworkWorker::onDisconnected(QTcpSocket *socket)
{
    dropGateway(socket);
    m_clients.remove(socket);
    socket->deleteLater();
}