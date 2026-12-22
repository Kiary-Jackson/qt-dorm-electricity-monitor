#include "mainwindow.h"

#include <QDateTime>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTableView>
#include <QTimer>
#include <QVBoxLayout>

#include "core/appcontroller.h"
#include "model/alarmtablemodel.h"
#include "model/commlogmodel.h"
#include "model/roomtablemodel.h"
#include "pages.h"

MainWindow::MainWindow(AppController *controller, QWidget *parent)
    : QMainWindow(parent), m_ctl(controller)
{
    setWindowTitle(QStringLiteral("智慧宿舍用电监测与安全提醒系统"));
    resize(1280, 780);

    QWidget *central = new QWidget(this);
    QHBoxLayout *root = new QHBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    m_nav = new QListWidget(central);
    m_nav->setFixedWidth(150);
    m_nav->setStyleSheet(QStringLiteral(
        "QListWidget{background:#1f2937;color:#d1d5db;border:none;font-size:14px;outline:none;}"
        "QListWidget::item{padding:12px 14px;}"
        "QListWidget::item:selected{background:#2563eb;color:#ffffff;}"));
    const QStringList navItems = {
        QStringLiteral("总览看板"), QStringLiteral("实时监测"), QStringLiteral("房间详情"),
        QStringLiteral("告警中心"), QStringLiteral("历史与统计"), QStringLiteral("通信日志"),
        QStringLiteral("规则配置")
    };
    m_nav->addItems(navItems);
    root->addWidget(m_nav);

    m_stack = new QStackedWidget(central);
    m_stack->setStyleSheet(QStringLiteral("QStackedWidget{background:#f3f4f6;}"));

    m_dashboard = new DashboardPage(m_stack);
    m_monitor = new MonitorPage(m_ctl->roomModel(), m_stack);
    m_detail = new RoomDetailPage(m_stack);

    m_stack->addWidget(m_dashboard);         // 0
    m_stack->addWidget(m_monitor);           // 1
    m_stack->addWidget(m_detail);            // 2
    m_stack->addWidget(buildAlarmPage());    // 3
    m_stack->addWidget(buildHistoryPage());  // 4
    m_stack->addWidget(buildCommPage());     // 5
    m_stack->addWidget(buildSettingsPage()); // 6
    root->addWidget(m_stack, 1);
    setCentralWidget(central);

    // 状态栏
    m_serverLabel = new QLabel(QStringLiteral("服务未启动"), this);
    m_onlineLabel = new QLabel(QStringLiteral("在线节点 0/0"), this);
    m_alarmLabel = new QLabel(QStringLiteral("未关闭告警 0"), this);
    m_clockLabel = new QLabel(this);
    statusBar()->addWidget(m_serverLabel);
    statusBar()->addWidget(m_onlineLabel);
    statusBar()->addWidget(m_alarmLabel);
    statusBar()->addPermanentWidget(m_clockLabel);

    // 导航
    connect(m_nav, &QListWidget::currentRowChanged, m_stack, &QStackedWidget::setCurrentIndex);
    m_nav->setCurrentRow(0);

    // 页面信号
    connect(m_monitor, &MonitorPage::roomActivated, this, &MainWindow::onRoomActivated);
    connect(m_detail, &RoomDetailPage::sendCommandRequested, this,
            [this](const QString &roomId, const QString &command, const QJsonObject &params) {
                m_ctl->sendCommand(roomId, command, params);
            });
    connect(m_detail, &RoomDetailPage::saveLimitsRequested, this,
            [this](const QString &roomId, double ratedPower, double tempLimit) {
                m_ctl->setRoomLimits(roomId, ratedPower, tempLimit);
                m_detail->setCommandState(QStringLiteral("阈值已保存"));
            });

    // 控制器信号
    connect(m_ctl, &AppController::serverStatusChanged, this, [this](const QString &text) {
        m_serverLabel->setText(text);
    });
    connect(m_ctl, &AppController::commandStateChanged, this,
            [this](const QString &roomId, const QString &command, qint64 seq, const QString &state) {
                Q_UNUSED(seq);
                if (roomId == m_detail->currentRoomId())
                    showCommandState(roomId, command, state);
            });

    // 新告警 / 新日志自动滚动到底部
    connect(m_ctl->alarmModel(), &QAbstractItemModel::rowsInserted, this, [this]() {
        m_alarmView->scrollToBottom();
    });
    connect(m_ctl->commLogModel(), &QAbstractItemModel::rowsInserted, this, [this]() {
        m_commView->scrollToBottom();
    });

    QTimer *timer = new QTimer(this);
    timer->setInterval(1000);
    connect(timer, &QTimer::timeout, this, &MainWindow::refreshUi);
    timer->start();
    refreshUi();
}

QWidget *MainWindow::buildAlarmPage()
{
    QWidget *page = new QWidget(this);
    QVBoxLayout *lay = new QVBoxLayout(page);
    lay->setContentsMargins(16, 16, 16, 16);
    lay->setSpacing(10);

    QLabel *heading = new QLabel(QStringLiteral("告警中心"), page);
    heading->setStyleSheet(QStringLiteral("font-size:18px;font-weight:600;"));
    lay->addWidget(heading);

    m_alarmView = new QTableView(page);
    m_alarmView->setModel(m_ctl->alarmModel());
    m_alarmView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_alarmView->setSelectionMode(QAbstractItemView::SingleSelection);
    m_alarmView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_alarmView->verticalHeader()->setVisible(false);
    m_alarmView->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    lay->addWidget(m_alarmView, 1);

    QHBoxLayout *btns = new QHBoxLayout();
    QPushButton *ackBtn = new QPushButton(QStringLiteral("确认告警"), page);
    QPushButton *closeBtn = new QPushButton(QStringLiteral("关闭告警"), page);
    connect(ackBtn, &QPushButton::clicked, this, &MainWindow::onAcknowledgeAlarm);
    connect(closeBtn, &QPushButton::clicked, this, &MainWindow::onCloseAlarm);
    btns->addWidget(ackBtn);
    btns->addWidget(closeBtn);
    btns->addStretch(1);
    lay->addLayout(btns);
    return page;
}

QWidget *MainWindow::buildHistoryPage()
{
    QWidget *page = new QWidget(this);
    QVBoxLayout *lay = new QVBoxLayout(page);
    lay->setContentsMargins(16, 16, 16, 16);
    lay->setSpacing(10);

    QLabel *heading = new QLabel(QStringLiteral("历史与统计"), page);
    heading->setStyleSheet(QStringLiteral("font-size:18px;font-weight:600;"));
    lay->addWidget(heading);

    QLabel *hint = new QLabel(QStringLiteral(
        "历史趋势曲线、分时用电柱状图与分页历史查询将在后续迭代接入 Qt Charts 和查询模型。\n"
        "当前已支持将遥测历史导出为 CSV（UTF-8 带 BOM，可直接用 Excel 打开）。"), page);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color:#57606a;"));
    lay->addWidget(hint);

    QPushButton *exportBtn = new QPushButton(QStringLiteral("导出遥测 CSV…"), page);
    exportBtn->setFixedWidth(180);
    connect(exportBtn, &QPushButton::clicked, this, &MainWindow::onExportCsv);
    lay->addWidget(exportBtn);
    lay->addStretch(1);
    return page;
}

QWidget *MainWindow::buildCommPage()
{
    QWidget *page = new QWidget(this);
    QVBoxLayout *lay = new QVBoxLayout(page);
    lay->setContentsMargins(16, 16, 16, 16);
    lay->setSpacing(10);

    QLabel *heading = new QLabel(QStringLiteral("通信日志"), page);
    heading->setStyleSheet(QStringLiteral("font-size:18px;font-weight:600;"));
    lay->addWidget(heading);
    QLabel *hint = new QLabel(QStringLiteral("显示原始收发报文（最多保留最近 1000 条），鼠标悬停可查看完整 JSON。"), page);
    hint->setStyleSheet(QStringLiteral("color:#57606a;"));
    lay->addWidget(hint);

    m_commView = new QTableView(page);
    m_commView->setModel(m_ctl->commLogModel());
    m_commView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_commView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_commView->verticalHeader()->setVisible(false);
    m_commView->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    lay->addWidget(m_commView, 1);
    return page;
}

QWidget *MainWindow::buildSettingsPage()
{
    QWidget *page = new QWidget(this);
    QVBoxLayout *lay = new QVBoxLayout(page);
    lay->setContentsMargins(16, 16, 16, 16);
    lay->setSpacing(10);

    QLabel *heading = new QLabel(QStringLiteral("规则配置"), page);
    heading->setStyleSheet(QStringLiteral("font-size:18px;font-weight:600;"));
    lay->addWidget(heading);

    QLabel *hint = new QLabel(QStringLiteral(
        "当前默认规则：\n"
        "  过功率阈值 %1 W，过温阈值 %2 ℃，违规电器持续判定 %3 s；\n"
        "  心跳间隔 %4 ms，离线判定 %5 ms，命令应答超时 %6 ms。\n\n"
        "默认阈值、峰平谷时段等配置界面将在后续迭代中完善并写入 app_setting 表；"
        "单个房间的阈值可在“房间详情”页修改。")
        .arg(protocol::kDefaultPowerLimit).arg(protocol::kDefaultTempLimit).arg(protocol::kDefaultSustainedSec)
        .arg(protocol::kHeartbeatIntervalMs).arg(protocol::kOfflineTimeoutMs).arg(protocol::kCommandTimeoutMs),
        page);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color:#57606a;line-height:150%;"));
    lay->addWidget(hint);
    lay->addStretch(1);
    return page;
}

void MainWindow::onRoomActivated(const QString &roomId)
{
    const RoomRow *r = m_ctl->roomModel()->room(roomId);
    if (!r)
        return;
    m_detail->showRoom(*r);
    m_detail->setCommandState(QStringLiteral("暂无"));
    m_nav->setCurrentRow(2);
    m_stack->setCurrentIndex(2);
}

void MainWindow::refreshUi()
{
    const RoomTableModel *rm = m_ctl->roomModel();
    const AlarmTableModel *am = m_ctl->alarmModel();
    const int online = rm->onlineCount();
    const int total = rm->rowCount();
    const int openAlarms = am->openCount();

    m_dashboard->setStats(online, total, rm->totalPower(), rm->totalEnergy(), openAlarms);
    m_onlineLabel->setText(QStringLiteral("在线节点 %1/%2").arg(online).arg(total));
    m_alarmLabel->setText(QStringLiteral("未关闭告警 %1").arg(openAlarms));
    m_alarmLabel->setStyleSheet(openAlarms > 0 ? QStringLiteral("color:#c8232c;font-weight:600;") : QString());
    m_clockLabel->setText(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));

    if (!m_detail->currentRoomId().isEmpty()) {
        const RoomRow *r = rm->room(m_detail->currentRoomId());
        if (r)
            m_detail->showRoom(*r);
    }
}

void MainWindow::showCommandState(const QString &roomId, const QString &command, const QString &state)
{
    m_detail->setCommandState(QStringLiteral("%1 @ %2：%3").arg(command, roomId, state));
}

void MainWindow::onAcknowledgeAlarm()
{
    const QModelIndex idx = m_alarmView->currentIndex();
    if (!idx.isValid()) {
        QMessageBox::information(this, QStringLiteral("确认告警"), QStringLiteral("请先在列表中选择一条告警。"));
        return;
    }
    const qint64 id = idx.data(AlarmTableModel::IdRole).toLongLong();
    bool ok = false;
    const QString note = QInputDialog::getText(this, QStringLiteral("确认告警"), QStringLiteral("备注（可选）："),
                                               QLineEdit::Normal, QString(), &ok);
    if (!ok)
        return;
    m_ctl->acknowledgeAlarm(id, QStringLiteral("管理员"), note.trimmed());
}

void MainWindow::onCloseAlarm()
{
    const QModelIndex idx = m_alarmView->currentIndex();
    if (!idx.isValid()) {
        QMessageBox::information(this, QStringLiteral("关闭告警"), QStringLiteral("请先在列表中选择一条告警。"));
        return;
    }
    const qint64 id = idx.data(AlarmTableModel::IdRole).toLongLong();
    bool ok = false;
    const QString note = QInputDialog::getText(this, QStringLiteral("关闭告警"), QStringLiteral("处理备注（可选）："),
                                               QLineEdit::Normal, QString(), &ok);
    if (!ok)
        return;
    m_ctl->closeAlarm(id, QStringLiteral("管理员"), note.trimmed());
}

void MainWindow::onExportCsv()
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