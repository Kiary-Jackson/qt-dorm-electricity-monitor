#pragma once

#include <QWidget>

class AppController;
class TelemetryChart;
class TelemetryTableModel;
class QChart;
class QBarSeries;
class QChartView;
class QComboBox;
class QDateTimeEdit;
class QLabel;
class QTableView;
class QTableWidget;

// 历史与统计页面：按房间与时间范围查询遥测、趋势曲线、按小时用电柱状图、分页表格和 CSV 导出。
class HistoryPage : public QWidget
{
    Q_OBJECT
public:
    explicit HistoryPage(AppController *ctl, QWidget *parent = nullptr);

    // 刷新房间下拉框（新设备注册后由主窗口调用）。
    void refreshRooms();
    // 刷新当前分时电价说明与电价表（规则配置修改后由主窗口调用）。
    void refreshTariffInfo();

private slots:
    void onQuery();
    void onExportCsv();

private:
    void updateBarChart(const QVector<QPair<QString, double>> &hourly);
    void updateTariffTable(double valleyKwh, double flatKwh, double peakKwh);

    AppController *m_ctl = nullptr;
    QComboBox *m_roomBox = nullptr;
    QDateTimeEdit *m_fromEdit = nullptr;
    QDateTimeEdit *m_toEdit = nullptr;
    QLabel *m_summary = nullptr;
    QLabel *m_tariffInfo = nullptr;
    QTableWidget *m_tariffTable = nullptr;
    TelemetryChart *m_trendChart = nullptr;
    QChartView *m_barView = nullptr;
    TelemetryTableModel *m_tableModel = nullptr;
    QTableView *m_table = nullptr;
};