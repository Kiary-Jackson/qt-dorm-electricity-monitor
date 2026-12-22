#include "commlogmodel.h"

#include <QBrush>
#include <QColor>
#include <QDateTime>

CommLogModel::CommLogModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

int CommLogModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

int CommLogModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColCount;
}

QVariant CommLogModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size())
        return QVariant();
    const CommLogRow &r = m_rows.at(index.row());

    if (role == Qt::DisplayRole) {
        switch (index.column()) {
        case ColTime:      return r.time;
        case ColDirection: return r.direction;
        case ColDevice:    return r.deviceId;
        case ColType:      return r.msgType;
        case ColSeq:       return r.seq >= 0 ? QString::number(r.seq) : QStringLiteral("-");
        case ColResult:    return r.result;
        default: break;
        }
    }
    if (role == Qt::ToolTipRole)
        return r.text;
    if (role == Qt::TextAlignmentRole)
        return int(Qt::AlignCenter);
    if (role == Qt::ForegroundRole && !r.ok)
        return QBrush(QColor(200, 30, 30));
    return QVariant();
}

QVariant CommLogModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return QVariant();
    switch (section) {
    case ColTime:      return QStringLiteral("时间");
    case ColDirection: return QStringLiteral("方向");
    case ColDevice:    return QStringLiteral("设备");
    case ColType:      return QStringLiteral("类型");
    case ColSeq:       return QStringLiteral("seq");
    case ColResult:    return QStringLiteral("结果");
    default:           return QVariant();
    }
}

void CommLogModel::append(const QString &direction, const QString &deviceId, const QString &msgType,
                          qint64 seq, bool ok, const QString &result, const QString &text)
{
    if (m_rows.size() >= kMaxRows) {
        beginRemoveRows(QModelIndex(), 0, 0);
        m_rows.removeFirst();
        endRemoveRows();
    }
    CommLogRow r;
    r.time = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz"));
    r.direction = direction;
    r.deviceId = deviceId;
    r.msgType = msgType;
    r.seq = seq;
    r.ok = ok;
    r.result = result;
    r.text = text;

    const int row = m_rows.size();
    beginInsertRows(QModelIndex(), row, row);
    m_rows.append(r);
    endInsertRows();
}

void CommLogModel::clear()
{
    beginResetModel();
    m_rows.clear();
    endResetModel();
}