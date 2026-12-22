#pragma once

#include <QSqlDatabase>
#include <QString>
#include "protocol.h"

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

    QString lastError() const { return m_lastError; }

private:
    bool exec(const QString &sql, const QString &context);
    QSqlDatabase database() const;

    QString m_connectionName;
    QString m_lastError;
};