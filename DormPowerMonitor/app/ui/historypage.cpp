#include "historypage.h"

#include <QBarCategoryAxis>
#include <QBarSeries>
#include <QBarSet>
#include <QChart>
#include <QChartView>
#include <QComboBox>
#include <QDateTime>
#include <QDateTimeEdit>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSplitter>
#include <QTableView>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QValueAxis>

#include "charts.h"
#include "core/appcontroller.h"
#include "model/roomtablemodel.h"
#include "model/telemetrytablemodel.h"

HistoryPage::HistoryPage(AppController *ctl, QWidget *parent)
    : QWidget(parent), m_ctl(ctl)
{
    QVBoxLayout *lay = new QVBoxLayout(this);
    lay->setContentsMargins(16, 16, 16, 16);
    lay->setSpacing(10);

    QLabel *heading = new QLabel(QStringLiteral("历史与统计"), this);
    heading->setStyleSheet(QStringLiteral("font-size:18px;font-weight:600;"));
    lay->addWidget(heading);

    // 查询条件栏
    QHBoxLayout *bar = new QHBoxLayout();
    bar->addWidget(new QLabel(QStringLiteral("房间："), this));
    m_roomBox = new QComboBox(this);
    m_roomBox->setMinimumWidth(120);
    bar->addWidget(m_roomBox);

    bar->addWidget(new QLabel(QStringLiteral("开始："), this));
    m_fromEdit = new QDateTimeEdit(this);
    m_fromEdit->setDisplayFormat(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    m_fromEdit->setCalendarPopup(true);
    m_fromEdit->setDateTime(QDateTime(QDate::currentDate(), QTime(0, 0)));
    bar->addWidget(m_fromEdit);

    bar->addWidget(new QLabel(QStringLiteral("结束："), this));
    m_toEdit = new QDateTimeEdit(this);
    m_toEdit->setDisplayFormat(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    m_toEdit->setCalendarPopup(true);
    m_toEdit->setDateTime(QDateTime::currentDateTime());
    bar->addWidget(m_toEdit);

    QPushButton *queryBtn = new QPushButton(QStringLiteral("查询"), this);
    QPushButton *exportBtn = new QPushButton(QStringLiteral("导出 CSV…"), this);
    bar->addWidget(queryBtn);
    bar->addWidget(exportBtn);
    bar->addStretch(1);
    lay->addLayout(bar);

    m_summary = new QLabel(QStringLiteral("请选择条件后点击“查询”。"), this);
    m_summary->setStyleSheet(QStringLiteral("color:#57606a;"));
    lay->addWidget(m_summary);

    // 分时电价说明与峰平谷电费统计
    m_tariffInfo = new QLabel(this);
    m_tariffInfo->setWordWrap(true);
    m_tariffInfo->setStyleSheet(QStringLiteral("color:#57606a;"));
    lay->addWidget(m_tariffInfo);

    m_tariffTable = new QTableWidget(3, 4, this);
    m_tariffTable->setHorizontalHeaderLabels({QStringLiteral("时段"), QStringLiteral("电量(kWh)"),
                                              QStringLiteral("电价(元/kWh)"), QStringLiteral("电费(元)")});
    m_tariffTable->verticalHeader()->setVisible(false);
    m_tariffTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tariffTable->setSelectionMode(QAbstractItemView::NoSelection);
    m_tariffTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_tariffTable->setFixedHeight(118);
    lay->addWidget(m_tariffTable);

    // 图表区：左侧功率趋势曲线，右侧按小时用电柱状图
    QHBoxLayout *chartsRow = new QHBoxLayout();
    chartsRow->setSpacing(10);
    m_trendChart = new TelemetryChart(QStringLiteral("功率趋势"), QStringLiteral("W"),
                                      QColor(37, 99, 235), 600, 0, this);
    chartsRow->addWidget(m_trendChart, 3);

    QChart *barChart = new QChart();
    barChart->setTitle(QStringLiteral("分时用电量 (kWh)"));
    barChart->legend()->hide();
    barChart->setAnimationOptions(QChart::NoAnimation);
    barChart->setMargins(QMargins(6, 6, 6, 4));
    m_barView = new QChartView(barChart, this);
    m_barView->setRenderHint(QPainter::Antialiasing);
    m_barView->setMinimumHeight(200);
    m_barView->setFrameShape(QFrame::NoFrame);
    m_barView->setStyleSheet(QStringLiteral("QChartView{background:#ffffff;border:1px solid #d0d7de;border-radius:8px;}"));
    chartsRow->addWidget(m_barView, 2);
    lay->addLayout(chartsRow, 2);

    // 明细表
    m_tableModel = new TelemetryTableModel(this);
    m_table = new QTableView(this);
    m_table->setModel(m_tableModel);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->verticalHeader()->setVisible(false);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    lay->addWidget(m_table, 2);

    connect(queryBtn, &QPushButton::clicked, this, &HistoryPage::onQuery);
    connect(exportBtn, &QPushButton::clicked, this, &HistoryPage::onExportCsv);

    refreshRooms();
    refreshTariffInfo();
}

void HistoryPage::refreshTariffInfo()
{
    const TariffConfig t = m_ctl->tariff();
    auto fmtHour = [](int h) { return QStringLiteral("%1:00").arg(h, 2, 10, QLatin1Char('0')); };
    m_tariffInfo->setText(QStringLiteral(
        "当前分时电价：峰段 %1–%2 %3 元/kWh；平段（其余时段）%4 元/kWh；谷段 %5–%6 %7 元/kWh。"
        "可在“规则配置”页修改。")
        .arg(fmtHour(t.peakStart), fmtHour(t.peakEnd))
        .arg(t.peakPrice, 0, 'f', 3)
        .arg(t.flatPrice, 0, 'f', 3)
        .arg(fmtHour(t.valleyStart), fmtHour(t.valleyEnd))
        .arg(t.valleyPrice, 0, 'f', 3));
    updateTariffTable(0.0, 0.0, 0.0);
}

void HistoryPage::updateTariffTable(double valleyKwh, double flatKwh, double peakKwh)
{
    const TariffConfig t = m_ctl->tariff();
    const QString names[3] = {QStringLiteral("峰"), QStringLiteral("平"), QStringLiteral("谷")};
    const double kwh[3] = {peakKwh, flatKwh, valleyKwh};
    const double price[3] = {t.peakPrice, t.flatPrice, t.valleyPrice};
    const QColor colors[3] = {QColor(200, 35, 44), QColor(37, 99, 235), QColor(26, 127, 55)};

    auto makeItem = [](const QString &text, Qt::Alignment align) {
        QTableWidgetItem *it = new QTableWidgetItem(text);
        it->setTextAlignment(int(align | Qt::AlignVCenter));
        return it;
    };

    for (int i = 0; i < 3; ++i) {
        QTableWidgetItem *nameItem = makeItem(names[i], Qt::AlignCenter);
        nameItem->setForeground(colors[i]);
        m_tariffTable->setItem(i, 0, nameItem);
        m_tariffTable->setItem(i, 1, makeItem(QString::number(kwh[i], 'f', 3), Qt::AlignRight));
        m_tariffTable->setItem(i, 2, makeItem(QString::number(price[i], 'f', 3), Qt::AlignRight));
        m_tariffTable->setItem(i, 3, makeItem(QString::number(kwh[i] * price[i], 'f', 3), Qt::AlignRight));
    }
}

void HistoryPage::refreshRooms()
{
    // 每次进入历史页时把查询截止时间刷新为“当前”，避免默认结束时间停留在程序启动时刻。
    m_fromEdit->setDateTime(QDateTime(QDate::currentDate(), QTime(0, 0)));
    m_toEdit->setDateTime(QDateTime::currentDateTime());
    const QString current = m_roomBox->currentData().toString();
    m_roomBox->blockSignals(true);
    m_roomBox->clear();
    m_roomBox->addItem(QStringLiteral("全部房间"), QString());
    const QStringList ids = m_ctl->roomModel()->roomIds();
    for (const QString &id : ids)
        m_roomBox->addItem(id, id);
    const int idx = m_roomBox->findData(current);
    m_roomBox->setCurrentIndex(idx >= 0 ? idx : 0);
    m_roomBox->blockSignals(false);
}

void HistoryPage::onQuery()
{
    const QString roomId = m_roomBox->currentData().toString();
    qint64 from = m_fromEdit->dateTime().toMSecsSinceEpoch();
    qint64 to = m_toEdit->dateTime().toMSecsSinceEpoch();
    if (from > to) {
        QMessageBox::information(this, QStringLiteral("查询"), QStringLiteral("开始时间不能晚于结束时间。"));
        return;
    }

    const QVector<TelemetryRecord> records = m_ctl->queryTelemetry(roomId, from, to, 2000);
    m_tableModel->setRecords(records);

    QVector<QPointF> points;
    points.reserve(records.size());
    for (const TelemetryRecord &r : records)
        points.append(QPointF(static_cast<qreal>(r.ts), r.power));
    m_trendChart->setPoints(points);

    const QVector<QPair<QString, double>> hourly = m_ctl->queryHourlyEnergy(roomId, from, to);
    updateBarChart(hourly);

    // 按当前分时电价配置把每小时电量归入峰/平/谷并估算电费
    const TariffConfig tariff = m_ctl->tariff();
    double totalEnergy = 0.0;
    double valleyKwh = 0.0;
    double flatKwh = 0.0;
    double peakKwh = 0.0;
    for (const auto &h : hourly) {
        const int hour = h.first.toInt();
        totalEnergy += h.second;
        const QString period = tariff.periodOfHour(hour);
        if (period == QStringLiteral("峰"))
            peakKwh += h.second;
        else if (period == QStringLiteral("谷"))
            valleyKwh += h.second;
        else
            flatKwh += h.second;
    }
    updateTariffTable(valleyKwh, flatKwh, peakKwh);
    const double totalCost = valleyKwh * tariff.valleyPrice + flatKwh * tariff.flatPrice + peakKwh * tariff.peakPrice;

    m_summary->setText(QStringLiteral(
        "查询范围 %1 ~ %2，%3，共 %4 条遥测记录；按小时统计电量合计约 %5 kWh，"
        "按当前分时电价估算电费约 %6 元。")
                           .arg(m_fromEdit->dateTime().toString(QStringLiteral("MM-dd HH:mm")),
                                m_toEdit->dateTime().toString(QStringLiteral("MM-dd HH:mm")),
                                roomId.isEmpty() ? QStringLiteral("全部房间") : roomId)
                           .arg(records.size())
                           .arg(totalEnergy, 0, 'f', 3)
                           .arg(totalCost, 0, 'f', 2));
}

void HistoryPage::updateBarChart(const QVector<QPair<QString, double>> &hourly)
{
    QChart *chart = m_barView->chart();
    chart->removeAllSeries();
    const QList<QAbstractAxis *> oldAxes = chart->axes();
    for (QAbstractAxis *a : oldAxes) {
        chart->removeAxis(a);
        delete a;
    }

    if (hourly.isEmpty()) {
        chart->setTitle(QStringLiteral("分时用电量 (kWh) —— 暂无数据"));
        return;
    }
    chart->setTitle(QStringLiteral("分时用电量 (kWh)"));

    QBarSet *set = new QBarSet(QStringLiteral("用电量"));
    set->setColor(QColor(37, 99, 235));
    set->setBorderColor(QColor(37, 99, 235));
    QStringList categories;
    double maxVal = 0.0;
    for (const auto &h : hourly) {
        *set << h.second;
        categories << QStringLiteral("%1时").arg(h.first);
        maxVal = qMax(maxVal, h.second);
    }
    QBarSeries *series = new QBarSeries();
    series->append(set);
    chart->addSeries(series);

    QBarCategoryAxis *axisX = new QBarCategoryAxis();
    axisX->append(categories);
    axisX->setLabelsColor(QColor(87, 96, 106));
    chart->addAxis(axisX, Qt::AlignBottom);
    series->attachAxis(axisX);

    QValueAxis *axisY = new QValueAxis();
    axisY->setRange(0.0, maxVal > 0.0 ? maxVal * 1.2 : 1.0);
    axisY->setLabelFormat(QStringLiteral("%.2f"));
    axisY->setTickCount(4);
    axisY->setLabelsColor(QColor(87, 96, 106));
    chart->addAxis(axisY, Qt::AlignLeft);
    series->attachAxis(axisY);
}

void HistoryPage::onExportCsv()
{
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("导出遥测数据"), QStringLiteral("telemetry_export.csv"),
        QStringLiteral("CSV 文件 (*.csv)"));
    if (path.isEmpty())
        return;
    QString err;
    if (m_ctl->exportTelemetryCsv(path, &err))
        QMessageBox::information(this, QStringLiteral("导出完成"), QStringLiteral("已导出到：\n") + path);
    else
        QMessageBox::warning(this, QStringLiteral("导出失败"), err);
}