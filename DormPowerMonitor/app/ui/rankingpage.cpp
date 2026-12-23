#include "rankingpage.h"

#include <QBarCategoryAxis>
#include <QBarSet>
#include <QChart>
#include <QChartView>
#include <QComboBox>
#include <QDateTime>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QHorizontalBarSeries>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSet>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QValueAxis>

#include "core/appcontroller.h"
#include "model/roomtablemodel.h"

namespace {
constexpr int kTopN = 10;
}

RankingPage::RankingPage(AppController *ctl, QWidget *parent)
    : QWidget(parent), m_ctl(ctl)
{
    QVBoxLayout *lay = new QVBoxLayout(this);
    lay->setContentsMargins(16, 16, 16, 16);
    lay->setSpacing(10);

    QLabel *heading = new QLabel(QStringLiteral("房间用电排行"), this);
    heading->setStyleSheet(QStringLiteral("font-size:18px;font-weight:600;"));
    lay->addWidget(heading);

    QHBoxLayout *bar = new QHBoxLayout();
    QLabel *tip = new QLabel(QStringLiteral("统计口径：今日 00:00 至今的累计用电量（kWh），按从高到低排序。双击某一行可查看房间详情。"), this);
    tip->setStyleSheet(QStringLiteral("color:#57606a;"));
    bar->addWidget(tip);
    bar->addStretch(1);
    bar->addWidget(new QLabel(QStringLiteral("楼栋："), this));
    m_buildingBox = new QComboBox(this);
    m_buildingBox->setMinimumWidth(110);
    bar->addWidget(m_buildingBox);
    QPushButton *refreshBtn = new QPushButton(QStringLiteral("刷新"), this);
    refreshBtn->setFixedWidth(72);
    bar->addWidget(refreshBtn);
    lay->addLayout(bar);

    m_summary = new QLabel(this);
    m_summary->setStyleSheet(QStringLiteral("color:#57606a;"));
    lay->addWidget(m_summary);

    // 左侧横向柱状图
    m_barView = new QChartView(this);
    m_barView->setRenderHint(QPainter::Antialiasing);
    m_barView->setMinimumSize(420, 360);
    m_barView->setFrameShape(QFrame::NoFrame);
    m_barView->setStyleSheet(QStringLiteral("QChartView{background:#ffffff;border:1px solid #d0d7de;border-radius:8px;}"));
    lay->addWidget(m_barView, 3);

    // 下方明细表
    m_table = new QTableWidget(this);
    m_table->setColumnCount(5);
    m_table->setHorizontalHeaderLabels({QStringLiteral("排名"), QStringLiteral("房间"),
                                        QStringLiteral("今日电量(kWh)"), QStringLiteral("当前功率(W)"),
                                        QStringLiteral("状态")});
    m_table->verticalHeader()->setVisible(false);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    lay->addWidget(m_table, 2);

    connect(refreshBtn, &QPushButton::clicked, this, &RankingPage::refresh);
    connect(m_buildingBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { refresh(); });
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
        if (QTableWidgetItem *item = m_table->item(row, 0))
            emit roomActivated(item->data(Qt::UserRole).toString());
    });

    // 页面可见时每 5 秒刷新一次（数据库聚合查询开销很小）
    QTimer *timer = new QTimer(this);
    timer->setInterval(5000);
    connect(timer, &QTimer::timeout, this, [this]() {
        if (isVisible())
            refresh();
    });
    timer->start();

    rebuildBuildingBox();
    refresh();
}

void RankingPage::rebuildBuildingBox()
{
    const QString current = m_buildingBox->currentData().toString();
    QSet<QString> buildings;
    RoomTableModel *rm = m_ctl->roomModel();
    const QStringList ids = rm->roomIds();
    for (const QString &id : ids) {
        const RoomRow *r = rm->room(id);
        if (r && !r->building.isEmpty())
            buildings.insert(r->building);
    }
    QStringList sorted = buildings.values();
    sorted.sort();

    m_buildingBox->blockSignals(true);
    m_buildingBox->clear();
    m_buildingBox->addItem(QStringLiteral("全部楼栋"), QString());
    for (const QString &b : sorted)
        m_buildingBox->addItem(b, b);
    const int idx = m_buildingBox->findData(current);
    m_buildingBox->setCurrentIndex(idx >= 0 ? idx : 0);
    m_buildingBox->blockSignals(false);
}

void RankingPage::refresh()
{
    rebuildBuildingBox();

    const QDateTime start(QDate::currentDate(), QTime(0, 0));
    const qint64 from = start.toMSecsSinceEpoch();
    const qint64 to = QDateTime::currentMSecsSinceEpoch();
    const QString building = m_buildingBox->currentData().toString();

    const QVector<QPair<QString, double>> all = m_ctl->roomEnergyRanking(from, to);
    QVector<QPair<QString, double>> rows;
    rows.reserve(all.size());
    for (const auto &item : all) {
        const RoomRow *r = m_ctl->roomModel()->room(item.first);
        if (!building.isEmpty() && (!r || r->building != building))
            continue;
        rows.append(item);
    }

    updateChart(rows);

    // 明细表
    m_table->setRowCount(rows.size());
    const RoomTableModel *rm = m_ctl->roomModel();
    double totalEnergy = 0.0;
    for (int i = 0; i < rows.size(); ++i) {
        const QString &roomId = rows.at(i).first;
        const double energy = rows.at(i).second;
        totalEnergy += energy;
        const RoomRow *r = rm->room(roomId);

        QString status = QStringLiteral("-");
        double power = 0.0;
        bool abnormal = false;
        if (r) {
            power = r->online ? r->power : 0.0;
            if (!r->online) {
                status = QStringLiteral("离线");
            } else if (r->overPower || r->overTemp) {
                status = QStringLiteral("告警");
                abnormal = true;
            } else {
                status = QStringLiteral("在线");
            }
        }

        auto makeItem = [](const QString &text, Qt::Alignment align) {
            QTableWidgetItem *it = new QTableWidgetItem(text);
            it->setTextAlignment(int(align | Qt::AlignVCenter));
            return it;
        };

        QTableWidgetItem *rankItem = makeItem(QString::number(i + 1), Qt::AlignCenter);
        rankItem->setData(Qt::UserRole, roomId);
        if (i < 3)
            rankItem->setForeground(QColor(200, 120, 20));
        m_table->setItem(i, 0, rankItem);
        m_table->setItem(i, 1, makeItem(roomId, Qt::AlignCenter));
        m_table->setItem(i, 2, makeItem(QString::number(energy, 'f', 3), Qt::AlignRight));
        m_table->setItem(i, 3, makeItem(r && r->online ? QString::number(power, 'f', 1) : QStringLiteral("-"), Qt::AlignRight));
        QTableWidgetItem *statusItem = makeItem(status, Qt::AlignCenter);
        if (abnormal)
            statusItem->setForeground(QColor(200, 35, 44));
        else if (r && !r->online)
            statusItem->setForeground(QColor(130, 130, 130));
        m_table->setItem(i, 4, statusItem);
    }

    if (rows.isEmpty()) {
        m_summary->setText(QStringLiteral("今日暂无遥测数据。请先启动 ElectricSim 模拟器，数据到达后此页会自动刷新。"));
    } else {
        m_summary->setText(QStringLiteral("%1 · 共 %2 个房间，今日累计电量合计 %3 kWh。")
                               .arg(m_buildingBox->currentText())
                               .arg(rows.size())
                               .arg(totalEnergy, 0, 'f', 3));
    }
}

void RankingPage::updateChart(const QVector<QPair<QString, double>> &rows)
{
    QChart *chart = new QChart();
    chart->setTitle(rows.isEmpty() ? QStringLiteral("今日用电排行 (kWh) —— 暂无数据")
                                   : QStringLiteral("今日用电排行 Top %1 (kWh)").arg(qMin(rows.size(), kTopN)));
    chart->legend()->hide();
    chart->setAnimationOptions(QChart::NoAnimation);
    chart->setBackgroundBrush(Qt::white);
    chart->setMargins(QMargins(6, 6, 6, 4));

    if (!rows.isEmpty()) {
        const int n = qMin(rows.size(), kTopN);
        QBarSet *set = new QBarSet(QStringLiteral("今日电量"));
        set->setColor(QColor(37, 99, 235));
        set->setBorderColor(QColor(37, 99, 235));

        QStringList categories;
        double maxVal = 0.0;
        // 横向柱状图从下往上排，先追加数值小的，让第 1 名显示在最上方
        for (int i = n - 1; i >= 0; --i) {
            *set << rows.at(i).second;
            categories << rows.at(i).first;
            maxVal = qMax(maxVal, rows.at(i).second);
        }

        QHorizontalBarSeries *series = new QHorizontalBarSeries();
        series->append(set);
        chart->addSeries(series);

        QBarCategoryAxis *axisY = new QBarCategoryAxis();
        axisY->append(categories);
        axisY->setLabelsColor(QColor(87, 96, 106));
        chart->addAxis(axisY, Qt::AlignLeft);
        series->attachAxis(axisY);

        QValueAxis *axisX = new QValueAxis();
        axisX->setRange(0.0, maxVal > 0.0 ? maxVal * 1.15 : 1.0);
        axisX->setLabelFormat(QStringLiteral("%.2f"));
        axisX->setTickCount(5);
        axisX->setLabelsColor(QColor(87, 96, 106));
        chart->addAxis(axisX, Qt::AlignBottom);
        series->attachAxis(axisX);
    }

    // QChartView::setChart 会释放旧图表
    m_barView->setChart(chart);
}