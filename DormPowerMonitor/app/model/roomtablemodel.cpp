#include "roomtablemodel.h"

#include <QBrush>
#include <QColor>
#include <QDateTime>

RoomTableModel::RoomTableModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

int RoomTableModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

int RoomTableModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColCount;
}

QVariant RoomTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size())
        return QVariant();
    const RoomRow &r = m_rows.at(index.row());

    if (role == RoomIdRole)
        return r.roomId;
    if (role == BuildingRole)
        return r.building;
    if (role == OnlineRole)
        return r.online;
    if (role == AbnormalRole)
        return r.abnormal();

    if (role == Qt::DisplayRole) {
        switch (index.column()) {
        case ColRoom:     return r.roomId;
        case ColBuilding: return r.building;
        case ColFloor:    return r.floor;
        case ColVoltage:  return QString::number(r.voltage, 'f', 1);
        case ColCurrent:  return QString::number(r.current, 'f', 2);
        case ColPower:    return QString::number(r.power, 'f', 1);
        case ColEnergy:   return QString::number(r.energyKwh, 'f', 2);
        case ColTemp:     return QString::number(r.temperature, 'f', 1);
        case ColStatus:
            if (!r.online)
                return QStringLiteral("离线");
            if (r.overPower || r.overTemp)
                return QStringLiteral("告警");
            return QStringLiteral("在线");
        case ColUpdated:
            return r.lastSeen > 0
                       ? QDateTime::fromMSecsSinceEpoch(r.lastSeen).toString(QStringLiteral("HH:mm:ss"))
                       : QStringLiteral("-");
        default: break;
        }
    }

    if (role == Qt::TextAlignmentRole) {
        switch (index.column()) {
        case ColVoltage:
        case ColCurrent:
        case ColPower:
        case ColEnergy:
        case ColTemp:
            return int(Qt::AlignRight | Qt::AlignVCenter);
        default:
            return int(Qt::AlignCenter);
        }
    }

    if (role == Qt::ForegroundRole) {
        if (!r.online)
            return QBrush(QColor(130, 130, 130));
        if (r.overPower || r.overTemp)
            return QBrush(QColor(200, 30, 30));
        return QVariant();
    }

    if (role == Qt::BackgroundRole) {
        if (r.online && (r.overPower || r.overTemp))
            return QBrush(QColor(255, 236, 236));
        if (!r.online)
            return QBrush(QColor(245, 245, 245));
        return QVariant();
    }

    return QVariant();
}

QVariant RoomTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return QVariant();
    switch (section) {
    case ColRoom:     return QStringLiteral("房间");
    case ColBuilding: return QStringLiteral("楼栋");
    case ColFloor:    return QStringLiteral("楼层");
    case ColVoltage:  return QStringLiteral("电压(V)");
    case ColCurrent:  return QStringLiteral("电流(A)");
    case ColPower:    return QStringLiteral("功率(W)");
    case ColEnergy:   return QStringLiteral("电能(kWh)");
    case ColTemp:     return QStringLiteral("温度(℃)");
    case ColStatus:   return QStringLiteral("状态");
    case ColUpdated:  return QStringLiteral("最后更新");
    default:          return QVariant();
    }
}

void RoomTableModel::upsertRoom(const QString &roomId, const QString &building, int floor, const QString &roomNo)
{
    if (roomId.isEmpty())
        return;
    if (m_index.contains(roomId)) {
        RoomRow &r = m_rows[m_index.value(roomId)];
        r.building = building;
        r.floor = floor;
        r.roomNo = roomNo;
        return;
    }
    RoomRow r;
    r.roomId = roomId;
    r.building = building;
    r.floor = floor;
    r.roomNo = roomNo;
    const int row = m_rows.size();
    beginInsertRows(QModelIndex(), row, row);
    m_rows.append(r);
    m_index.insert(roomId, row);
    endInsertRows();
}

bool RoomTableModel::applyTelemetry(const protocol::Telemetry &t)
{
    if (!m_index.contains(t.deviceId))
        return false;
    const int row = m_index.value(t.deviceId);
    RoomRow &r = m_rows[row];
    if (r.lastSeq >= 0 && t.seq <= r.lastSeq)
        return false; // 重复或乱序的旧报文

    r.voltage = t.voltage;
    r.current = t.current;
    r.power = t.power;
    r.energyKwh = t.energyKwh;
    r.temperature = t.temperature;
    r.powerFactor = t.powerFactor;
    r.lastSeq = t.seq;
    r.lastSeen = t.timestamp;
    r.online = true;
    r.overPower = t.power > r.ratedPower;
    r.overTemp = t.temperature > r.tempLimit;

    const QModelIndex from = index(row, 0);
    const QModelIndex to = index(row, ColCount - 1);
    emit dataChanged(from, to);
    return true;
}

bool RoomTableModel::setOffline(const QString &roomId)
{
    if (!m_index.contains(roomId))
        return false;
    const int row = m_index.value(roomId);
    RoomRow &r = m_rows[row];
    const bool wasOnline = r.online;
    r.online = false;
    r.overPower = false;
    r.overTemp = false;
    emit dataChanged(index(row, 0), index(row, ColCount - 1));
    return wasOnline;
}

void RoomTableModel::setOnline(const QString &roomId, bool online, qint64 lastSeen)
{
    if (!m_index.contains(roomId))
        return;
    const int row = m_index.value(roomId);
    RoomRow &r = m_rows[row];
    r.online = online;
    if (lastSeen > 0)
        r.lastSeen = lastSeen;
    emit dataChanged(index(row, 0), index(row, ColCount - 1));
}

void RoomTableModel::setLimits(const QString &roomId, double ratedPower, double tempLimit)
{
    if (!m_index.contains(roomId))
        return;
    const int row = m_index.value(roomId);
    RoomRow &r = m_rows[row];
    r.ratedPower = ratedPower;
    r.tempLimit = tempLimit;
    r.overPower = r.power > r.ratedPower;
    r.overTemp = r.temperature > r.tempLimit;
    emit dataChanged(index(row, 0), index(row, ColCount - 1));
}

const RoomRow *RoomTableModel::room(const QString &roomId) const
{
    auto it = m_index.constFind(roomId);
    if (it == m_index.constEnd())
        return nullptr;
    return &m_rows.at(it.value());
}

QStringList RoomTableModel::roomIds() const
{
    QStringList ids;
    ids.reserve(m_rows.size());
    for (const RoomRow &r : m_rows)
        ids << r.roomId;
    return ids;
}

int RoomTableModel::onlineCount() const
{
    int n = 0;
    for (const RoomRow &r : m_rows)
        if (r.online)
            ++n;
    return n;
}

int RoomTableModel::abnormalCount() const
{
    int n = 0;
    for (const RoomRow &r : m_rows)
        if (r.abnormal())
            ++n;
    return n;
}

double RoomTableModel::totalPower() const
{
    double sum = 0.0;
    for (const RoomRow &r : m_rows)
        if (r.online)
            sum += r.power;
    return sum;
}

double RoomTableModel::totalEnergy() const
{
    double sum = 0.0;
    for (const RoomRow &r : m_rows)
        sum += r.energyKwh;
    return sum;
}