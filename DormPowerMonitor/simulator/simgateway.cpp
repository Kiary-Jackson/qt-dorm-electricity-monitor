#include "simgateway.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTcpSocket>
#include <QTimer>

namespace {
qint64 nowMs()
{
    return QDateTime::currentMSecsSinceEpoch();
}
} // namespace

SimGateway::SimGateway(const Options &opt, QObject *parent)
    : QObject(parent), m_opt(opt), m_intervalSec(qBound(1, opt.intervalSec, 60)), m_rng(opt.seed)
{
    buildNodes();
}

double SimGateway::uni()
{
    std::uniform_real_distribution<double> dist(0.0, 1.0);
    return dist(m_rng);
}

void SimGateway::buildNodes()
{
    m_nodes.clear();
    m_index.clear();
    const int floors = qMax(1, m_opt.floors);
    const int perFloor = qMax(1, m_opt.roomsPerFloor);
    for (int floor = 1; floor <= floors; ++floor) {
        for (int i = 0; i < perFloor; ++i) {
            Node n;
            const int roomNo = floor * 100 + i + 1;
            n.id = m_opt.buildingPrefix + QLatin1Char('-') + QString::number(roomNo);
            n.basePower = 180.0 + uni() * 170.0; // 180 ~ 350 W
            n.energyKwh = 5.0 + uni() * 20.0;    // 历史累计电量初值
            n.temperature = 28.0 + uni() * 1.5;
            n.pf = 0.93 + uni() * 0.04;
            m_index.insert(n.id, m_nodes.size());
            m_nodes.append(n);
        }
    }
}

void SimGateway::start()
{
    m_socket = new QTcpSocket(this);
    connect(m_socket, &QTcpSocket::connected, this, &SimGateway::onConnected);
    connect(m_socket, &QTcpSocket::disconnected, this, &SimGateway::onDisconnected);
    connect(m_socket, &QAbstractSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        // 程序启动时 Qt 端可能尚未监听，连接被拒不会触发 disconnected，这里补上自动重试。
        if (m_socket && m_socket->state() == QAbstractSocket::UnconnectedState && m_reconnectTimer
            && !m_reconnectTimer->isActive())
            m_reconnectTimer->start(m_reconnectDelayMs);
    });
    connect(m_socket, &QTcpSocket::readyRead, this, &SimGateway::onReadyRead);

    m_tickTimer = new QTimer(this);
    m_tickTimer->setInterval(1000);
    connect(m_tickTimer, &QTimer::timeout, this, &SimGateway::onTick);
    m_tickTimer->start();

    m_reconnectTimer = new QTimer(this);
    m_reconnectTimer->setSingleShot(true);
    connect(m_reconnectTimer, &QTimer::timeout, this, &SimGateway::connectToHost);

    qInfo().noquote() << QStringLiteral("[模拟器] 网关 %1，楼栋 %2号楼，共 %3 个节点，上报周期 %4 s，目标 %5:%6")
                             .arg(m_opt.gatewayId, m_opt.buildingPrefix).arg(m_nodes.size())
                             .arg(m_intervalSec).arg(m_opt.host).arg(m_opt.port);
    connectToHost();
}

void SimGateway::connectToHost()
{
    if (!m_socket)
        return;
    if (m_socket->state() != QAbstractSocket::UnconnectedState)
        return;
    m_buffer.clear();
    qInfo().noquote() << QStringLiteral("[模拟器] 正在连接 %1:%2 ...").arg(m_opt.host).arg(m_opt.port);
    m_socket->connectToHost(m_opt.host, m_opt.port);
}

void SimGateway::onConnected()
{
    qInfo().noquote() << QStringLiteral("[模拟器] 已连接到 Qt 端，发送注册报文");
    QStringList rooms;
    for (const Node &n : m_nodes)
        rooms << n.id;
    const qint64 ts = nowMs();
    sendObject(protocol::makeRegister(m_opt.gatewayId, rooms, 1, ts));
}

void SimGateway::onDisconnected()
{
    qInfo().noquote() << QStringLiteral("[模拟器] 连接已断开，%1 ms 后重连").arg(m_reconnectDelayMs);
    m_reconnectTimer->start(m_reconnectDelayMs);
    m_reconnectDelayMs = 3000;
}

void SimGateway::sendObject(const QJsonObject &obj)
{
    if (!m_socket || m_socket->state() != QAbstractSocket::ConnectedState) {
        qWarning().noquote() << QStringLiteral("[模拟器] 未连接，丢弃报文：") << QJsonDocument(obj).toJson(QJsonDocument::Compact);
        return;
    }
    m_socket->write(protocol::toLine(obj));
}

void SimGateway::sendRaw(const QByteArray &bytes)
{
    if (!m_socket || m_socket->state() != QAbstractSocket::ConnectedState)
        return;
    m_socket->write(bytes);
}

SimGateway::Node *SimGateway::findNode(const QString &id)
{
    auto it = m_index.find(id);
    if (it == m_index.end())
        return nullptr;
    return &m_nodes[it.value()];
}

void SimGateway::onTick()
{
    ++m_elapsedSec;
    const qint64 now = nowMs();

    // 心跳：每 5 秒一次
    if (m_elapsedSec % 5 == 0) {
        for (Node &n : m_nodes) {
            if (n.offline && now < n.offlineUntil)
                continue;
            sendObject(protocol::makeHeartbeat(n.id, ++n.seq, now));
        }
    }

    simulateAndSend(now);
}

void SimGateway::simulateAndSend(qint64 now)
{
    if (!m_socket || m_socket->state() != QAbstractSocket::ConnectedState)
        return;

    for (Node &n : m_nodes) {
        if (n.offline) {
            if (now < n.offlineUntil)
                continue;
            n.offline = false;
            qInfo().noquote() << QStringLiteral("[模拟器] 节点 %1 恢复上报").arg(n.id);
        }

        // 每秒更新一次物理量
        const double extra = (now < n.extraUntil) ? n.extraPower : 0.0;
        double power = 0.0;
        if (n.switchOn)
            power = n.basePower * (0.95 + 0.10 * uni()) + extra;

        n.voltage = 220.0 + (uni() - 0.5) * 4.0;
        n.pf = extra > 0.0 ? 0.84 + 0.04 * uni() : 0.93 + 0.04 * uni();
        n.power = power;
        n.current = power > 1.0 ? power / (n.voltage * n.pf) : 0.0;
        n.energyKwh += power / 3600000.0;

        const double targetTemp = 28.0 + (power / 1000.0) * 28.0;
        n.temperature += (targetTemp - n.temperature) * 0.15;

        // 到上报周期才发送遥测
        if (n.lastSentMs != 0 && now - n.lastSentMs < qint64(m_intervalSec) * 1000)
            continue;

        protocol::Telemetry t;
        t.deviceId = n.id;
        t.timestamp = now;
        t.seq = ++n.seq;
        t.voltage = n.voltage;
        t.current = n.current;
        t.power = n.power;
        t.energyKwh = n.energyKwh;
        t.temperature = n.temperature;
        t.powerFactor = n.pf;
        const QJsonObject obj = protocol::makeTelemetry(t);
        n.lastTelemetry = obj;
        n.lastSentMs = now;
        sendObject(obj);
    }
}

void SimGateway::onReadyRead()
{
    m_buffer += m_socket->readAll();
    while (true) {
        const int idx = m_buffer.indexOf('\n');
        if (idx < 0)
            break;
        QByteArray line = m_buffer.left(idx);
        m_buffer.remove(0, idx + 1);
        if (line.endsWith('\r'))
            line.chop(1);
        if (line.trimmed().isEmpty())
            continue;

        const protocol::ParsedMessage msg = protocol::parseLine(line);
        if (!msg.ok) {
            qWarning().noquote() << QStringLiteral("[模拟器] 收到无法解析的报文：") << msg.error;
            continue;
        }
        if (msg.msgType == QLatin1String("command"))
            handleCommand(msg);
        else if (msg.msgType == QLatin1String("ack"))
            qInfo().noquote() << QStringLiteral("[模拟器] 收到 ack seq=%1").arg(msg.seq);
    }
}

void SimGateway::handleCommand(const protocol::ParsedMessage &msg)
{
    const QString cmd = msg.raw.value(QStringLiteral("command")).toString();
    const QJsonObject params = msg.raw.value(QStringLiteral("params")).toObject();
    const qint64 now = nowMs();
    Node *n = findNode(msg.deviceId);

    if (!n) {
        if (!m_noAck)
            sendObject(protocol::makeAck(msg.deviceId, msg.seq, now, false, QStringLiteral("unknown_device")));
        qInfo().noquote() << QStringLiteral("[模拟器] 收到未知节点命令 device=%1 command=%2").arg(msg.deviceId, cmd);
        return;
    }

    if (m_noAck) {
        qInfo().noquote() << QStringLiteral("[模拟器] noack 已开启，忽略命令 %1 (seq=%2) 不回 ack").arg(cmd).arg(msg.seq);
        return;
    }

    if (cmd == QLatin1String("SET_SWITCH")) {
        n->switchOn = params.value(QStringLiteral("state")).toInt() != 0;
        qInfo().noquote() << QStringLiteral("[模拟器] %1 SET_SWITCH -> %2")
                                 .arg(n->id, n->switchOn ? QStringLiteral("合闸") : QStringLiteral("拉闸"));
        sendObject(protocol::makeAck(n->id, msg.seq, now, true));
    } else if (cmd == QLatin1String("READ_STATUS")) {
        qInfo().noquote() << QStringLiteral("[模拟器] %1 READ_STATUS").arg(n->id);
        sendObject(protocol::makeAck(n->id, msg.seq, now, true));
    } else if (cmd == QLatin1String("SET_INTERVAL")) {
        const int v = params.value(QStringLiteral("interval")).toInt();
        if (v >= 1 && v <= 60) {
            m_intervalSec = v;
            qInfo().noquote() << QStringLiteral("[模拟器] 上报周期已改为 %1 s").arg(v);
            sendObject(protocol::makeAck(n->id, msg.seq, now, true));
        } else {
            qWarning().noquote() << QStringLiteral("[模拟器] SET_INTERVAL 参数无效：%1").arg(v);
            sendObject(protocol::makeAck(n->id, msg.seq, now, false, QStringLiteral("invalid_params")));
        }
    } else {
        qWarning().noquote() << QStringLiteral("[模拟器] 未知命令：%1").arg(cmd);
        sendObject(protocol::makeAck(n->id, msg.seq, now, false, QStringLiteral("unknown_command")));
    }
}

void SimGateway::handleCliLine(const QString &rawLine)
{
    const QString line = rawLine.trimmed();
    if (line.isEmpty())
        return;
    const QStringList tok = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    const QString cmd = tok.value(0).toLower();

    if (cmd == QLatin1String("help") || cmd == QLatin1String("?")) {
        qInfo().noquote() << QStringLiteral(
            "可用命令：\n"
            "  status                     查看各节点当前状态\n"
            "  over <房间> <瓦数> <秒>     注入违规大功率负荷，如 over 1-101 1300 20\n"
            "  offline <房间> <秒>         指定节点停止上报一段时间，如 offline 1-102 20\n"
            "  dup <房间>                  重复发送该节点上一条遥测 2 次\n"
            "  badjson                     发送一条截断的非法 JSON\n"
            "  badmsg                      发送一条缺少 device_id 的报文\n"
            "  noack on|off                开启/关闭“不回复命令应答”\n"
            "  cut <秒>                    断开连接并在指定秒数后重连，如 cut 10\n"
            "  quit                       退出模拟器");
        return;
    }
    if (cmd == QLatin1String("quit") || cmd == QLatin1String("exit")) {
        qInfo().noquote() << QStringLiteral("[模拟器] 退出");
        QMetaObject::invokeMethod(this, []() { qApp->quit(); }, Qt::QueuedConnection);
        return;
    }
    if (cmd == QLatin1String("status")) {
        for (const Node &n : m_nodes) {
            qInfo().noquote() << QStringLiteral("  %1  power=%2W temp=%3C energy=%4kWh %5%6")
                                     .arg(n.id, QString::number(n.power, 'f', 1), QString::number(n.temperature, 'f', 1),
                                          QString::number(n.energyKwh, 'f', 3))
                                     .arg(n.switchOn ? QStringLiteral("合闸") : QStringLiteral("拉闸"))
                                     .arg(n.offline ? QStringLiteral(" [离线注入中]") : QString());
        }
        return;
    }
    if (cmd == QLatin1String("over")) {
        Node *n = findNode(tok.value(1));
        if (!n) {
            qWarning().noquote() << QStringLiteral("未找到房间：%1").arg(tok.value(1));
            return;
        }
        const double watts = tok.value(2).toDouble();
        const int secs = tok.value(3).toInt();
        if (watts <= 0 || secs <= 0) {
            qWarning().noquote() << QStringLiteral("用法：over <房间> <瓦数> <秒>");
            return;
        }
        n->extraPower = watts;
        n->extraUntil = nowMs() + qint64(secs) * 1000;
        qInfo().noquote() << QStringLiteral("[模拟器] 已向 %1 注入 %2 W 负荷，持续 %3 秒").arg(n->id).arg(watts).arg(secs);
        return;
    }
    if (cmd == QLatin1String("offline")) {
        Node *n = findNode(tok.value(1));
        const int secs = tok.value(2).toInt();
        if (!n || secs <= 0) {
            qWarning().noquote() << QStringLiteral("用法：offline <房间> <秒>");
            return;
        }
        n->offline = true;
        n->offlineUntil = nowMs() + qint64(secs) * 1000;
        qInfo().noquote() << QStringLiteral("[模拟器] 节点 %1 停止上报 %2 秒").arg(n->id).arg(secs);
        return;
    }
    if (cmd == QLatin1String("dup")) {
        Node *n = findNode(tok.value(1));
        if (!n) {
            qWarning().noquote() << QStringLiteral("未找到房间：%1").arg(tok.value(1));
            return;
        }
        if (n->lastTelemetry.isEmpty()) {
            qWarning().noquote() << QStringLiteral("节点 %1 尚未发送过遥测").arg(n->id);
            return;
        }
        const QByteArray bytes = protocol::toLine(n->lastTelemetry);
        sendRaw(bytes);
        sendRaw(bytes);
        qInfo().noquote() << QStringLiteral("[模拟器] 已重复发送 %1 的上一条遥测 2 次").arg(n->id);
        return;
    }
    if (cmd == QLatin1String("badjson")) {
        sendRaw(QByteArrayLiteral("{\"msg_type\":\"telemetry\",\"device_id\":\"1-101\",\"timestamp\":1797840000000\n"));
        qInfo().noquote() << QStringLiteral("[模拟器] 已发送截断的非法 JSON");
        return;
    }
    if (cmd == QLatin1String("badmsg")) {
        sendRaw(QByteArrayLiteral("{\"msg_type\":\"telemetry\",\"timestamp\":1797840000000,\"seq\":1,\"payload\":{\"voltage\":220}}\n"));
        qInfo().noquote() << QStringLiteral("[模拟器] 已发送缺少 device_id 的报文");
        return;
    }
    if (cmd == QLatin1String("noack")) {
        m_noAck = (tok.value(1).toLower() == QLatin1String("on"));
        qInfo().noquote() << QStringLiteral("[模拟器] noack = %1").arg(m_noAck ? QStringLiteral("on") : QStringLiteral("off"));
        return;
    }
    if (cmd == QLatin1String("cut")) {
        const int secs = qMax(1, tok.value(1).toInt());
        m_reconnectDelayMs = secs * 1000;
        qInfo().noquote() << QStringLiteral("[模拟器] 主动断开连接，%1 秒后重连").arg(secs);
        if (m_socket && m_socket->state() != QAbstractSocket::UnconnectedState)
            m_socket->abort();
        return;
    }

    qWarning().noquote() << QStringLiteral("未知命令：%1（输入 help 查看帮助）").arg(cmd);
}