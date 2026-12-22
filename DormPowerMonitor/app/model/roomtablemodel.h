#pragma once

#include <QAbstractTableModel>
#include <QHash>
#include <QList>
#include "protocol.h"

struct RoomRow {
    QString roomId;      // 如 1-101
    QString building;    // 如 1号楼
    QString roomNo;      // 如 101
    int floor = 0;

    double ratedPower = protocol::kDefaultPowerLimit;
    double tempLimit = protocol::kDefaultTempLimit;

    double voltage = 0.0;
    double current = 0.0;
    double power = 0.0;
    double energyKwh = 0.0;
    double temperature = 0.0;
    double powerFactor = 0.0;

    bool online = false;
    qint64 lastSeen = 0;
    qint64 lastSeq = -1;
    bool overPower = false;
    bool overTemp = false;

    bool abnormal() const { return !online || overPower || overTemp; }
};

class RoomTableModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Column {
        ColRoom = 0,
        ColBuilding,
        ColFloor,
        ColVoltage,
        ColCurrent,
        ColPower,
        ColEnergy,
        ColTemp,
        ColStatus,
        ColUpdated,
        ColCount
    };
    enum Role {
        RoomIdRole = Qt::UserRole + 1,
        BuildingRole,
        OnlineRole,
        AbnormalRole
    };

    explicit RoomTableModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

    // 不存在则新增，存在则只刷新档案字段。
    void upsertRoom(const QString &roomId, const QString &building, int floor, const QString &roomNo);
    // 返回 false 表示 seq 重复或房间不存在，调用方应丢弃。
    bool applyTelemetry(const protocol::Telemetry &t);
    // 返回 true 表示状态由在线变为离线。
    bool setOffline(const QString &roomId);
    void setOnline(const QString &roomId, bool online, qint64 lastSeen);
    void setLimits(const QString &roomId, double ratedPower, double tempLimit);

    bool contains(const QString &roomId) const { return m_index.contains(roomId); }
    const RoomRow *room(const QString &roomId) const;
    QStringList roomIds() const;

    int onlineCount() const;
    int abnormalCount() const;
    double totalPower() const;
    double totalEnergy() const;

private:
    QList<RoomRow> m_rows;
    QHash<QString, int> m_index;
};