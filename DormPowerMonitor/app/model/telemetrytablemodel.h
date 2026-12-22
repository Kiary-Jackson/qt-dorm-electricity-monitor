#pragma once

#include <QAbstractTableModel>
#include <QList>
#include "core/database.h"

// 历史遥测查询结果表格模型（历史与统计页面）。
class TelemetryTableModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Column {
        ColTime = 0,
        ColRoom,
        ColVoltage,
        ColCurrent,
        ColPower,
        ColEnergy,
        ColTemp,
        ColPf,
        ColCount
    };

    explicit TelemetryTableModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

    void setRecords(const QVector<TelemetryRecord> &records);
    const QVector<TelemetryRecord> &records() const { return m_records; }

private:
    QVector<TelemetryRecord> m_records;
};