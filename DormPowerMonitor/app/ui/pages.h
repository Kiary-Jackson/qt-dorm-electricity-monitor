#pragma once

#include <QJsonObject>
#include <QWidget>
#include "model/roomtablemodel.h"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QSortFilterProxyModel;
class QSpinBox;
class QTableView;

// 总览看板：四张指标卡 + 曲线占位区。
class DashboardPage : public QWidget
{
    Q_OBJECT
public:
    explicit DashboardPage(QWidget *parent = nullptr);
    void setStats(int online, int total, double totalPower, double totalEnergy, int activeAlarms);

private:
    QLabel *m_online = nullptr;
    QLabel *m_power = nullptr;
    QLabel *m_energy = nullptr;
    QLabel *m_alarms = nullptr;
};

// 实时监测：全部房间表格，支持楼栋筛选与“仅看异常”。
class MonitorPage : public QWidget
{
    Q_OBJECT
public:
    explicit MonitorPage(RoomTableModel *model, QWidget *parent = nullptr);
    QSortFilterProxyModel *proxyModel() const { return m_proxy; }

signals:
    void roomActivated(const QString &roomId);

private:
    QSortFilterProxyModel *m_proxy = nullptr;
    QTableView *m_view = nullptr;
};

// 房间详情：数值卡片、操作按钮、阈值配置和命令状态反馈。
class RoomDetailPage : public QWidget
{
    Q_OBJECT
public:
    explicit RoomDetailPage(QWidget *parent = nullptr);
    void showRoom(const RoomRow &row);
    void clearRoom();
    void setCommandState(const QString &state);
    QString currentRoomId() const { return m_roomId; }

signals:
    void sendCommandRequested(const QString &roomId, const QString &command, const QJsonObject &params);
    void saveLimitsRequested(const QString &roomId, double ratedPower, double tempLimit);

private:
    QString m_roomId;
    QLabel *m_title = nullptr;
    QLabel *m_state = nullptr;
    QLabel *m_values = nullptr;
    QLabel *m_chartHint = nullptr;
    QLabel *m_commandState = nullptr;
    QDoubleSpinBox *m_ratedPower = nullptr;
    QDoubleSpinBox *m_tempLimit = nullptr;
    QSpinBox *m_interval = nullptr;
};