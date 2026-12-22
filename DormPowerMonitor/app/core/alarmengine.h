#pragma once

#include <QHash>
#include <QObject>
#include <QSet>
#include "protocol.h"

// 告警规则引擎：根据遥测判断阈值越限和持续违规，管理告警的产生与恢复。
// 同类告警在恢复前只产生一次（合并），不会持续刷屏。
class AlarmEngine : public QObject
{
    Q_OBJECT
public:
    explicit AlarmEngine(QObject *parent = nullptr);

    void setDefaults(double powerLimit, double tempLimit, int sustainedSec);
    double powerLimit() const { return m_powerLimit; }
    double tempLimit() const { return m_tempLimit; }
    int sustainedSec() const { return m_sustainedSec; }

    // powerLimit / tempLimit 为该房间当前生效的阈值（全局默认或单间覆盖）。
    void evaluate(const QString &roomId, const protocol::Telemetry &t, qint64 now,
                  double powerLimit, double tempLimit);

signals:
    void alarmRaised(const QString &roomId, const QString &type, const QString &level,
                     double value, double threshold, qint64 ts);
    void alarmRecovered(const QString &roomId, const QString &type);

private:
    QString key(const QString &roomId, const QString &type) const { return roomId + QLatin1Char('|') + type; }
    void update(const QString &roomId, const QString &type, const QString &level,
                bool violated, bool recovered, double value, double threshold, qint64 now);

    double m_powerLimit = protocol::kDefaultPowerLimit;
    double m_tempLimit = protocol::kDefaultTempLimit;
    int m_sustainedSec = protocol::kDefaultSustainedSec;

    QSet<QString> m_active;
    QHash<QString, qint64> m_sustainSince; // 违规大功率电器的起始时间
};