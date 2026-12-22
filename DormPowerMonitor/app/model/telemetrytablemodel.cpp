#include "telemetrytablemodel.h"

#include <QDateTime>

TelemetryTableModel::TelemetryTableModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

int TelemetryTableModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_records.size();
}

int TelemetryTableModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColCount;
}

QVariant TelemetryTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_records.size())
        return QVariant();
    const TelemetryRecord &r = m_records.at(index.row());

    if (role == Qt::DisplayRole) {
        switch (index.column()) {
        case ColTime:
            return QDateTime::fromMSecsSinceEpoch(r.ts).toString(QStringLiteral("MM-dd HH:mm:ss"));
        case ColRoom:    return r.roomId;
        case ColVoltage: return QString::number(r.voltage, 'f', 1);
        case ColCurrent: return QString::number(r.current, 'f', 2);
        case ColPower:   return QString::number(r.power, 'f', 1);
        case ColEnergy:  return QString::number(r.energyKwh, 'f', 2);
        case ColTemp:    return QString::number(r.temperature, 'f', 1);
        case ColPf:      return QString::number(r.powerFactor, 'f', 2);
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
        case ColPf:
            return int(Qt::AlignRight | Qt::AlignVCenter);
        default:
            return int(Qt::AlignCenter);
        }
    }
    return QVariant();
}

QVariant TelemetryTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return QVariant();
    switch (section) {
    case ColTime:    return QStringLiteral("时间");
    case ColRoom:    return QStringLiteral("房间");
    case ColVoltage: return QStringLiteral("电压(V)");
    case ColCurrent: return QStringLiteral("电流(A)");
    case ColPower:   return QStringLiteral("功率(W)");
    case ColEnergy:  return QStringLiteral("电能(kWh)");
    case ColTemp:    return QStringLiteral("温度(℃)");
    case ColPf:      return QStringLiteral("功率因数");
    default:         return QVariant();
    }
}

void TelemetryTableModel::setRecords(const QVector<TelemetryRecord> &records)
{
    beginResetModel();
    m_records = records;
    endResetModel();
}