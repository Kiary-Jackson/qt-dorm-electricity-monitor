#pragma once

#include <QWidget>

class AppController;
class QChart;
class QChartView;
class QComboBox;
class QLabel;
class QTableWidget;

// 房间用电排行页面：按“今日累计电量”降序展示各房间，左侧横向柱状图 Top10，
// 右侧明细表（排名、房间、今日电量、当前功率、状态），每 5 秒自动刷新。
class RankingPage : public QWidget
{
    Q_OBJECT
public:
    explicit RankingPage(AppController *ctl, QWidget *parent = nullptr);

public slots:
    void refresh();

signals:
    void roomActivated(const QString &roomId);

private:
    void rebuildBuildingBox();
    void updateChart(const QVector<QPair<QString, double>> &rows);

    AppController *m_ctl = nullptr;
    QComboBox *m_buildingBox = nullptr;
    QLabel *m_summary = nullptr;
    QChartView *m_barView = nullptr;
    QTableWidget *m_table = nullptr;
};