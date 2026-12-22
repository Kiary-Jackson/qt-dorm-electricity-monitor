#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QMetaType>
#include <QString>
#include <QStringList>

// 通信协议常量与编解码函数，Qt 端主程序和模拟器共用。
// 传输格式：每行一条 UTF-8 JSON（NDJSON），以 '\n' 结束。
namespace protocol {

constexpr quint16 kDefaultPort = 15080;
constexpr int kHeartbeatIntervalMs = 5000;   // 模拟器心跳周期
constexpr int kOfflineTimeoutMs = 15000;     // 超过该时间未收到任何报文判定离线
constexpr int kCommandTimeoutMs = 3000;      // 命令应答超时
constexpr int kMaxLineBytes = 64 * 1024;     // 单行报文长度上限
constexpr double kDefaultPowerLimit = 1200.0; // 默认功率阈值(W)
constexpr double kDefaultTempLimit = 65.0;    // 默认线路温度阈值(℃)
constexpr int kDefaultSustainedSec = 5;       // 违规大功率电器持续判定时间(s)

struct Telemetry {
    QString deviceId;
    qint64 timestamp = 0;
    qint64 seq = 0;
    double voltage = 0.0;
    double current = 0.0;
    double power = 0.0;
    double energyKwh = 0.0;
    double temperature = 0.0;
    double powerFactor = 0.0;
};

struct ParsedMessage {
    bool ok = false;
    QString error;
    QString msgType;
    QString deviceId;   // device_id，register 消息为 gateway_id
    qint64 timestamp = 0;
    qint64 seq = 0;
    QJsonObject payload;
    QJsonObject raw; // 原始完整报文，便于读取 command/params 等顶层字段
};

QByteArray toLine(const QJsonObject &obj);

QJsonObject makeRegister(const QString &gatewayId, const QStringList &rooms, qint64 seq, qint64 ts);
QJsonObject makeHeartbeat(const QString &deviceId, qint64 seq, qint64 ts);
QJsonObject makeTelemetry(const Telemetry &t);
QJsonObject makeEvent(const QString &deviceId, qint64 seq, qint64 ts, const QString &event, double value);
QJsonObject makeAck(const QString &deviceId, qint64 seq, qint64 ts, bool ok, const QString &err = QString());
QJsonObject makeCommand(const QString &deviceId, qint64 seq, qint64 ts, const QString &command,
                        const QJsonObject &params = QJsonObject());

// 解析并校验公共字段；失败时 error 给出原因码。
ParsedMessage parseLine(const QByteArray &line);
// 严格校验 telemetry 的 payload 字段。
bool decodeTelemetry(const ParsedMessage &msg, Telemetry *out, QString *error = nullptr);

} // namespace protocol

Q_DECLARE_METATYPE(protocol::Telemetry)