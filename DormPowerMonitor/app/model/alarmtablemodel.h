#pragma once

#include <QAbstractTableModel>
#include <QList>

struct AlarmRow {
    qint64 id = 0;
    QString roomId;
    QString type;
    QString level;
    qint64 ts = 0;
    double value = 0.0;
    double threshold = 0.0;
    QString status;   // 活跃 / 已确认 / 已恢复 / 已关闭
    qint64 ackTime = 0;
    QString ackUser;
    QString note;
};

class AlarmTableModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Column {
        ColTime = 0,
        ColRoom,
        ColType,
        ColLevel,
        ColValue,
        ColThreshold,
        ColStatus,
        ColAckUser,
        ColCount
    };
    enum Role {
        IdRole = Qt::UserRole + 1
    };

    explicit AlarmTableModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

    void addAlarm(qint64 id, const QString &roomId, const QString &type, const QString &level,
                  qint64 ts, double value, double threshold);
    // 把某房间某类型所有“活跃”告警标记为已恢复，返回被修改的告警 id。
    QList<qint64> markRecovered(const QString &roomId, const QString &type);
    // 确认告警，返回是否成功。
    bool acknowledge(qint64 id, const QString &user, const QString &note, qint64 now);
    bool closeAlarm(qint64 id, const QString &user, const QString &note, qint64 now);
    const AlarmRow *alarm(qint64 id) const;

    // 未关闭且未恢复的告警数（活跃 + 已确认）。
    int openCount() const;
    int activeCount() const;
    int totalCount() const { return m_rows.size(); }

private:
    QList<AlarmRow> m_rows;
};