#include "alarmengine.h"

namespace {
const char *kTypeOverPower = "过功率";
const char *kTypeOverTemp = "过温";
const char *kTypeAppliance = "违规大功率电器";
}

AlarmEngine::AlarmEngine(QObject *parent)
    : QObject(parent)
{
}

void AlarmEngine::setDefaults(double powerLimit, double tempLimit, int sustainedSec)
{
    m_powerLimit = powerLimit;
    m_tempLimit = tempLimit;
    m_sustainedSec = sustainedSec;
}

void AlarmEngine::update(const QString &roomId, const QString &type, const QString &level,
                         bool violated, bool recovered, double value, double threshold, qint64 now)
{
    const QString k = key(roomId, type);
    const bool active = m_active.contains(k);

    if (!active) {
        if (violated) {
            m_active.insert(k);
            emit alarmRaised(roomId, type, level, value, threshold, now);
        }
        return;
    }
    // 已告警状态：只有明确满足恢复条件（滞回区间之外）才恢复，处于滞回区间时保持告警。
    if (recovered) {
        m_active.remove(k);
        emit alarmRecovered(roomId, type);
    }
}

void AlarmEngine::evaluate(const QString &roomId, const protocol::Telemetry &t, qint64 now,
                           double powerLimit, double tempLimit)
{
    // 过功率：超过阈值立即告警，回落到 95% 以下才恢复（滞回）。
    update(roomId, QString::fromUtf8(kTypeOverPower), QStringLiteral("警告"),
           t.power > powerLimit, t.power < powerLimit * 0.95,
           t.power, powerLimit, now);

    // 过温：超过温度阈值告警，回落 2℃ 以上才恢复。
    update(roomId, QString::fromUtf8(kTypeOverTemp), QStringLiteral("严重"),
           t.temperature > tempLimit, t.temperature < tempLimit - 2.0,
           t.temperature, tempLimit, now);

    // 违规大功率电器：功率持续超过阈值达到 N 秒才告警。
    const QString appKey = key(roomId, QString::fromUtf8(kTypeAppliance));
    if (t.power > powerLimit) {
        if (!m_sustainSince.contains(appKey))
            m_sustainSince.insert(appKey, now);
        const bool sustained = (now - m_sustainSince.value(appKey)) >= qint64(m_sustainedSec) * 1000;
        update(roomId, QString::fromUtf8(kTypeAppliance), QStringLiteral("严重"),
               sustained, false, t.power, powerLimit, now);
    } else {
        m_sustainSince.remove(appKey);
        if (t.power < powerLimit * 0.95)
            update(roomId, QString::fromUtf8(kTypeAppliance), QStringLiteral("严重"),
                   false, true, t.power, powerLimit, now);
    }
}