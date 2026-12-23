#pragma once

#include <QPair>
#include <QSqlDatabase>
#include <QString>
#include <QVector>
#include "protocol.h"

// 一条遥测历史记录（查询结果 DTO）。
struct TelemetryRecord {
    QString roomId;
    qint64 ts = 0;
    double voltage = 0.0;
    double current = 0.0;
    double power = 0.0;
    double energyKwh = 0.0;
    double temperature = 0.0;
    double powerFactor = 0.0;
};

// SQLite 持久化封装。所有方法应在同一线程（当前为主线程）调用。
class Database
{
public:
    Database();
    ~Database();

    bool open(const QString &path, QString *error = nullptr);
    void close();
    bool isOpen() const;
    bool initSchema(QString *error = nullptr);

    bool upsertRoom(const QString &roomId, const QString &building, int floor, const QString &roomNo,
                    double ratedPower = protocol::kDefaultPowerLimit,
                    double tempLimit = protocol::kDefaultTempLimit);
    bool setRoomOnline(const QString &roomId, bool online, qint64 lastSeen);
    bool updateRoomLimits(const QString &roomId, double ratedPower, double tempLimit);
    bool insertTelemetry(const protocol::Telemetry &t);

    qint64 insertAlarm(const QString &roomId, const QString &type, const QString &level,
                       qint64 ts, double value, double threshold);
    bool updateAlarm(qint64 alarmId, const QString &status, qint64 ackTime,
                     const QString &ackUser, const QString &note);

    bool insertCommandLog(const QString &roomId, qint64 seq, const QString &command,
                          const QString &params, const QString &status, qint64 sentAt);
    bool updateCommandLog(qint64 seq, const QString &status, qint64 ackAt, int retryCount, const QString &err);

    // 导出最近 50000 条遥测为带 BOM 的 UTF-8 CSV。
    bool exportTelemetryCsv(const QString &filePath, QString *error = nullptr);

    // 按房间（空表示全部）、时间范围查询遥测，按时间升序最多返回 limit 条。
    QVector<TelemetryRecord> queryTelemetry(const QString &roomId, qint64 fromMs, qint64 toMs, int limit = 2000) const;
    // 按小时统计区间内的用电量（kWh，由电能表读数差近似），返回 (小时 "00".."23", 电量)。
    QVector<QPair<QString, double>> queryHourlyEnergy(const QString &roomId, qint64 fromMs, qint64 toMs) const;
    // 统计区间内各房间用电量（kWh，由电能表读数差近似），按电量降序返回 (room_id, 电量)。
    QVector<QPair<QString, double>> queryRoomEnergyRanking(qint64 fromMs, qint64 toMs) const;

    QString setting(const QString &key, const QString &defaultValue = QString()) const;
    bool setSetting(const QString &key, const QString &value);

    QString lastError() const { return m_lastError; }

private:
    bool exec(const QString &sql, const QString &context);
    QSqlDatabase database() const;

    QString m_connectionName;
    QString m_lastError;
};