#pragma once

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include "protocol.h"
#include "tariff.h"
#include "core/alarmengine.h"
#include "core/database.h"

class NetworkWorker;
class RoomTableModel;
class AlarmTableModel;
class CommLogModel;
class QThread;

// 应用控制器：协调网络工作线程、模型、告警引擎和数据库。
class AppController : public QObject
{
    Q_OBJECT
public:
    explicit AppController(QObject *parent = nullptr);
    ~AppController() override;

    bool start(const QString &dbPath, quint16 port = protocol::kDefaultPort);
    void shutdown();

    RoomTableModel *roomModel() const { return m_roomModel; }
    AlarmTableModel *alarmModel() const { return m_alarmModel; }
    CommLogModel *commLogModel() const { return m_commModel; }

    void sendCommand(const QString &roomId, const QString &command, const QJsonObject &params = QJsonObject());
    void setRoomLimits(const QString &roomId, double ratedPower, double tempLimit);

    double defaultPowerLimit() const;
    double defaultTempLimit() const;
    int sustainedSec() const;
    // 修改全局默认规则并持久化；尚未单独修改过阈值的房间同步更新为新默认值。
    void applyDefaultRules(double powerLimit, double tempLimit, int sustainedSec);

    // 分时电价（峰平谷）规则：读取当前配置 / 保存并持久化到 app_setting。
    TariffConfig tariff() const { return m_tariff; }
    bool applyTariff(const TariffConfig &cfg, QString *error = nullptr);

    QVector<TelemetryRecord> queryTelemetry(const QString &roomId, qint64 fromMs, qint64 toMs, int limit = 2000);
    QVector<QPair<QString, double>> queryHourlyEnergy(const QString &roomId, qint64 fromMs, qint64 toMs);
    QVector<QPair<QString, double>> roomEnergyRanking(qint64 fromMs, qint64 toMs);
    void acknowledgeAlarm(qint64 alarmId, const QString &user, const QString &note);
    void closeAlarm(qint64 alarmId, const QString &user, const QString &note);
    bool exportTelemetryCsv(const QString &filePath, QString *error = nullptr);

signals:
    void serverStatusChanged(const QString &text);
    void commandStateChanged(const QString &roomId, const QString &command, qint64 seq, const QString &state);
    void dispatchJson(const QJsonObject &obj);

private slots:
    void onListening(quint16 port);
    void onListenFailed(const QString &error);
    void onRawMessage(const QString &direction, const QString &deviceId, const QString &msgType,
                      qint64 seq, bool ok, const QString &text);
    void onRegisterReceived(const QString &gatewayId, const QStringList &rooms);
    void onTelemetry(const protocol::Telemetry &telemetry);
    void onHeartbeatReceived(const QString &deviceId, qint64 timestamp, qint64 seq);
    void onEventReceived(const QString &deviceId, const QString &event, double value, qint64 seq);
    void onAckReceived(const QString &deviceId, qint64 seq, const QString &status, const QString &err);
    void onProtocolError(const QString &reason, const QString &text);
    void onDeviceTimedOut(const QString &deviceId);
    void onGatewayDisconnected(const QString &gatewayId);
    void onSendFailed(const QString &deviceId, qint64 seq, const QString &err);
    void onAlarmRaised(const QString &roomId, const QString &type, const QString &level,
                       double value, double threshold, qint64 ts);
    void onAlarmRecovered(const QString &roomId, const QString &type);

private:
    struct PendingCommand {
        QString roomId;
        QString command;
        QJsonObject json;
        int retries = 0;
    };

    void raiseAlarm(const QString &roomId, const QString &type, const QString &level, double value, double threshold);
    void recoverAlarms(const QString &roomId, const QString &type);
    void handleCommandTimeout(qint64 seq);

    Database m_db;
    AlarmEngine *m_engine = nullptr;
    RoomTableModel *m_roomModel = nullptr;
    AlarmTableModel *m_alarmModel = nullptr;
    CommLogModel *m_commModel = nullptr;

    QThread *m_thread = nullptr;
    NetworkWorker *m_worker = nullptr;

    QHash<QString, QStringList> m_gatewayRooms; // gateway_id -> 其下 device_id
    TariffConfig m_tariff;
    QHash<qint64, PendingCommand> m_pending;
    qint64 m_nextSeq = 1;
};