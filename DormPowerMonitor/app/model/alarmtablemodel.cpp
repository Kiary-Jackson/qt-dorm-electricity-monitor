#include "alarmtablemodel.h"

#include <QBrush>
#include <QColor>
#include <QDateTime>

AlarmTableModel::AlarmTableModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

int AlarmTableModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

int AlarmTableModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColCount;
}

QVariant AlarmTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size())
        return QVariant();
    const AlarmRow &a = m_rows.at(index.row());

    if (role == IdRole)
        return a.id;

    if (role == Qt::DisplayRole) {
        switch (index.column()) {
        case ColTime:
            return QDateTime::fromMSecsSinceEpoch(a.ts).toString(QStringLiteral("MM-dd HH:mm:ss"));
        case ColRoom:      return a.roomId;
        case ColType:      return a.type;
        case ColLevel:     return a.level;
        case ColValue:     return QString::number(a.value, 'f', 1);
        case ColThreshold: return QString::number(a.threshold, 'f', 1);
        case ColStatus:    return a.status;
        case ColAckUser:   return a.ackUser.isEmpty() ? QStringLiteral("-") : a.ackUser;
        default: break;
        }
    }

    if (role == Qt::TextAlignmentRole) {
        switch (index.column()) {
        case ColValue:
        case ColThreshold:
            return int(Qt::AlignRight | Qt::AlignVCenter);
        default:
            return int(Qt::AlignCenter);
        }
    }

    if (role == Qt::ForegroundRole) {
        if (a.status == QStringLiteral("已恢复") || a.status == QStringLiteral("已关闭"))
            return QBrush(QColor(130, 130, 130));
        if (a.level == QStringLiteral("严重"))
            return QBrush(QColor(200, 30, 30));
        if (a.level == QStringLiteral("警告"))
            return QBrush(QColor(190, 110, 0));
        return QVariant();
    }

    return QVariant();
}

QVariant AlarmTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return QVariant();
    switch (section) {
    case ColTime:      return QStringLiteral("时间");
    case ColRoom:      return QStringLiteral("房间");
    case ColType:      return QStringLiteral("类型");
    case ColLevel:     return QStringLiteral("等级");
    case ColValue:     return QStringLiteral("当前值");
    case ColThreshold: return QStringLiteral("阈值");
    case ColStatus:    return QStringLiteral("状态");
    case ColAckUser:   return QStringLiteral("确认人");
    default:           return QVariant();
    }
}

void AlarmTableModel::addAlarm(qint64 id, const QString &roomId, const QString &type, const QString &level,
                                qint64 ts, double value, double threshold)
{
    AlarmRow a;
    a.id = id;
    a.roomId = roomId;
    a.type = type;
    a.level = level;
    a.ts = ts;
    a.value = value;
    a.threshold = threshold;
    a.status = QStringLiteral("活跃");

    const int row = m_rows.size();
    beginInsertRows(QModelIndex(), row, row);
    m_rows.append(a);
    endInsertRows();
}

QList<qint64> AlarmTableModel::markRecovered(const QString &roomId, const QString &type)
{
    QList<qint64> changed;
    for (int i = 0; i < m_rows.size(); ++i) {
        AlarmRow &a = m_rows[i];
        if (a.roomId == roomId && a.type == type && a.status == QStringLiteral("活跃")) {
            a.status = QStringLiteral("已恢复");
            emit dataChanged(index(i, 0), index(i, ColCount - 1));
            changed << a.id;
        }
    }
    return changed;
}

bool AlarmTableModel::acknowledge(qint64 id, const QString &user, const QString &note, qint64 now)
{
    for (int i = 0; i < m_rows.size(); ++i) {
        AlarmRow &a = m_rows[i];
        if (a.id != id)
            continue;
        if (a.status == QStringLiteral("已恢复") || a.status == QStringLiteral("已关闭"))
            return false;
        a.status = QStringLiteral("已确认");
        a.ackTime = now;
        a.ackUser = user;
        if (!note.isEmpty())
            a.note = note;
        emit dataChanged(index(i, 0), index(i, ColCount - 1));
        return true;
    }
    return false;
}

bool AlarmTableModel::closeAlarm(qint64 id, const QString &user, const QString &note, qint64 now)
{
    for (int i = 0; i < m_rows.size(); ++i) {
        AlarmRow &a = m_rows[i];
        if (a.id != id)
            continue;
        if (a.status == QStringLiteral("已关闭"))
            return false;
        a.status = QStringLiteral("已关闭");
        if (a.ackTime == 0)
            a.ackTime = now;
        if (a.ackUser.isEmpty())
            a.ackUser = user;
        if (!note.isEmpty())
            a.note = note;
        emit dataChanged(index(i, 0), index(i, ColCount - 1));
        return true;
    }
    return false;
}

const AlarmRow *AlarmTableModel::alarm(qint64 id) const
{
    for (const AlarmRow &a : m_rows)
        if (a.id == id)
            return &a;
    return nullptr;
}

int AlarmTableModel::openCount() const
{
    int n = 0;
    for (const AlarmRow &a : m_rows)
        if (a.status == QStringLiteral("活跃") || a.status == QStringLiteral("已确认"))
            ++n;
    return n;
}

int AlarmTableModel::activeCount() const
{
    int n = 0;
    for (const AlarmRow &a : m_rows)
        if (a.status == QStringLiteral("活跃"))
            ++n;
    return n;
}