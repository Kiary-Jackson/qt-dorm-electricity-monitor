#include "pages.h"

#include "charts.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDoubleSpinBox>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSortFilterProxyModel>
#include <QSpinBox>
#include <QTableView>
#include <QVBoxLayout>

namespace {

QFrame *makeCard(const QString &title, QLabel **valueOut, QWidget *parent)
{
    QFrame *card = new QFrame(parent);
    card->setFrameShape(QFrame::StyledPanel);
    card->setStyleSheet(QStringLiteral(
        "QFrame{background:#ffffff;border:1px solid #d0d7de;border-radius:8px;}"
        "QLabel{border:none;background:transparent;}"));
    QVBoxLayout *lay = new QVBoxLayout(card);
    lay->setContentsMargins(16, 12, 16, 12);
    QLabel *t = new QLabel(title, card);
    t->setStyleSheet(QStringLiteral("color:#57606a;font-size:13px;"));
    QLabel *v = new QLabel(QStringLiteral("-"), card);
    v->setStyleSheet(QStringLiteral("color:#1f2328;font-size:26px;font-weight:600;"));
    lay->addWidget(t);
    lay->addWidget(v);
    *valueOut = v;
    return card;
}

class RoomFilterProxy : public QSortFilterProxyModel
{
public:
    explicit RoomFilterProxy(QObject *parent = nullptr)
        : QSortFilterProxyModel(parent)
    {
    }
    void setBuildingFilter(const QString &building)
    {
        m_building = building;
        invalidateFilter();
    }
    void setOnlyAbnormal(bool on)
    {
        m_onlyAbnormal = on;
        invalidateFilter();
    }

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override
    {
        const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
        if (m_onlyAbnormal && !idx.data(RoomTableModel::AbnormalRole).toBool())
            return false;
        if (!m_building.isEmpty() && idx.data(RoomTableModel::BuildingRole).toString() != m_building)
            return false;
        return true;
    }

private:
    QString m_building;
    bool m_onlyAbnormal = false;
};

} // namespace

// ---------------- DashboardPage ----------------
DashboardPage::DashboardPage(QWidget *parent)
    : QWidget(parent)
{
    QVBoxLayout *lay = new QVBoxLayout(this);
    lay->setContentsMargins(16, 16, 16, 16);
    lay->setSpacing(16);

    QLabel *heading = new QLabel(QStringLiteral("总览看板"), this);
    heading->setStyleSheet(QStringLiteral("font-size:18px;font-weight:600;"));
    lay->addWidget(heading);

    QGridLayout *cards = new QGridLayout();
    cards->setSpacing(16);
    cards->addWidget(makeCard(QStringLiteral("在线节点"), &m_online, this), 0, 0);
    cards->addWidget(makeCard(QStringLiteral("当前总功率 (W)"), &m_power, this), 0, 1);
    cards->addWidget(makeCard(QStringLiteral("累计电能 (kWh)"), &m_energy, this), 0, 2);
    cards->addWidget(makeCard(QStringLiteral("未关闭告警"), &m_alarms, this), 0, 3);
    lay->addLayout(cards);

    m_powerChart = new TelemetryChart(QStringLiteral("当日总功率实时曲线"), QStringLiteral("W"),
                                      QColor(37, 99, 235), 180, 0, this);
    m_powerChart->setMinimumHeight(260);
    lay->addWidget(m_powerChart, 1);
}

void DashboardPage::setStats(int online, int total, double totalPower, double totalEnergy, int activeAlarms)
{
    m_online->setText(QStringLiteral("%1 / %2").arg(online).arg(total));
    m_power->setText(QString::number(totalPower, 'f', 1));
    m_energy->setText(QString::number(totalEnergy, 'f', 2));
    m_alarms->setText(QString::number(activeAlarms));
    m_alarms->setStyleSheet(activeAlarms > 0 ? QStringLiteral("color:#c8232c;font-size:26px;font-weight:600;")
                                             : QStringLiteral("color:#1f2328;font-size:26px;font-weight:600;"));
}

void DashboardPage::appendPowerPoint(qint64 tsMs, double powerW)
{
    m_powerChart->appendPoint(tsMs, powerW);
}

// ---------------- MonitorPage ----------------
MonitorPage::MonitorPage(RoomTableModel *model, QWidget *parent)
    : QWidget(parent)
{
    QVBoxLayout *lay = new QVBoxLayout(this);
    lay->setContentsMargins(16, 16, 16, 16);
    lay->setSpacing(10);

    QLabel *heading = new QLabel(QStringLiteral("实时监测"), this);
    heading->setStyleSheet(QStringLiteral("font-size:18px;font-weight:600;"));
    lay->addWidget(heading);

    QHBoxLayout *bar = new QHBoxLayout();
    bar->addWidget(new QLabel(QStringLiteral("楼栋："), this));
    QComboBox *buildingBox = new QComboBox(this);
    buildingBox->addItem(QStringLiteral("全部楼栋"), QString());
    buildingBox->addItem(QStringLiteral("1号楼"), QStringLiteral("1号楼"));
    buildingBox->addItem(QStringLiteral("2号楼"), QStringLiteral("2号楼"));
    bar->addWidget(buildingBox);
    QCheckBox *onlyAbnormal = new QCheckBox(QStringLiteral("仅看异常"), this);
    bar->addWidget(onlyAbnormal);
    bar->addStretch(1);
    QLabel *tip = new QLabel(QStringLiteral("双击某行查看房间详情"), this);
    tip->setStyleSheet(QStringLiteral("color:#57606a;"));
    bar->addWidget(tip);
    lay->addLayout(bar);

    m_proxy = new RoomFilterProxy(this);
    m_proxy->setSourceModel(model);
    m_proxy->setSortRole(Qt::DisplayRole);

    m_view = new QTableView(this);
    m_view->setModel(m_proxy);
    m_view->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_view->setSelectionMode(QAbstractItemView::SingleSelection);
    m_view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_view->setAlternatingRowColors(false);
    m_view->setSortingEnabled(false);
    m_view->verticalHeader()->setVisible(false);
    m_view->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    lay->addWidget(m_view, 1);

    connect(buildingBox, &QComboBox::currentIndexChanged, this, [this, buildingBox](int) {
        static_cast<RoomFilterProxy *>(m_proxy)->setBuildingFilter(buildingBox->currentData().toString());
    });
    connect(onlyAbnormal, &QCheckBox::toggled, this, [this](bool on) {
        static_cast<RoomFilterProxy *>(m_proxy)->setOnlyAbnormal(on);
    });
    connect(m_view, &QTableView::doubleClicked, this, [this](const QModelIndex &idx) {
        const QString roomId = idx.data(RoomTableModel::RoomIdRole).toString();
        if (!roomId.isEmpty())
            emit roomActivated(roomId);
    });
}

// ---------------- RoomDetailPage ----------------
RoomDetailPage::RoomDetailPage(QWidget *parent)
    : QWidget(parent)
{
    QVBoxLayout *lay = new QVBoxLayout(this);
    lay->setContentsMargins(16, 16, 16, 16);
    lay->setSpacing(12);

    QHBoxLayout *head = new QHBoxLayout();
    m_title = new QLabel(QStringLiteral("房间详情（未选择房间）"), this);
    m_title->setStyleSheet(QStringLiteral("font-size:18px;font-weight:600;"));
    m_state = new QLabel(QStringLiteral("-"), this);
    head->addWidget(m_title);
    head->addStretch(1);
    head->addWidget(m_state);
    lay->addLayout(head);

    QFrame *valueCard = new QFrame(this);
    valueCard->setFrameShape(QFrame::StyledPanel);
    valueCard->setStyleSheet(QStringLiteral("QFrame{background:#ffffff;border:1px solid #d0d7de;border-radius:8px;}"));
    QVBoxLayout *vl = new QVBoxLayout(valueCard);
    m_values = new QLabel(QStringLiteral("请从“实时监测”页面双击一个房间。"), valueCard);
    m_values->setTextFormat(Qt::RichText);
    m_values->setStyleSheet(QStringLiteral("font-size:14px;border:none;"));
    vl->addWidget(m_values);
    lay->addWidget(valueCard);

    QHBoxLayout *chartsRow = new QHBoxLayout();
    chartsRow->setSpacing(10);
    m_powerChart = new TelemetryChart(QStringLiteral("功率"), QStringLiteral("W"), QColor(230, 126, 34), 120, 0, this);
    m_currentChart = new TelemetryChart(QStringLiteral("电流"), QStringLiteral("A"), QColor(37, 99, 235), 120, 2, this);
    m_tempChart = new TelemetryChart(QStringLiteral("线路温度"), QStringLiteral("℃"), QColor(200, 35, 44), 120, 1, this);
    chartsRow->addWidget(m_powerChart, 1);
    chartsRow->addWidget(m_currentChart, 1);
    chartsRow->addWidget(m_tempChart, 1);
    lay->addLayout(chartsRow);

    QHBoxLayout *middle = new QHBoxLayout();

    QGroupBox *cmdGroup = new QGroupBox(QStringLiteral("远程命令（模拟执行）"), this);
    QHBoxLayout *cl = new QHBoxLayout(cmdGroup);
    QPushButton *switchOn = new QPushButton(QStringLiteral("合闸"), cmdGroup);
    QPushButton *switchOff = new QPushButton(QStringLiteral("拉闸"), cmdGroup);
    QPushButton *readStatus = new QPushButton(QStringLiteral("读取状态"), cmdGroup);
    m_interval = new QSpinBox(cmdGroup);
    m_interval->setRange(1, 60);
    m_interval->setValue(5);
    m_interval->setSuffix(QStringLiteral(" s"));
    QPushButton *setInterval = new QPushButton(QStringLiteral("设置上报周期"), cmdGroup);
    cl->addWidget(switchOn);
    cl->addWidget(switchOff);
    cl->addWidget(readStatus);
    cl->addWidget(m_interval);
    cl->addWidget(setInterval);
    middle->addWidget(cmdGroup, 1);

    QGroupBox *limitGroup = new QGroupBox(QStringLiteral("本房间阈值"), this);
    QHBoxLayout *ll = new QHBoxLayout(limitGroup);
    ll->addWidget(new QLabel(QStringLiteral("功率阈值"), limitGroup));
    m_ratedPower = new QDoubleSpinBox(limitGroup);
    m_ratedPower->setRange(100.0, 5000.0);
    m_ratedPower->setDecimals(0);
    m_ratedPower->setSingleStep(50);
    m_ratedPower->setSuffix(QStringLiteral(" W"));
    ll->addWidget(m_ratedPower);
    ll->addWidget(new QLabel(QStringLiteral("温度阈值"), limitGroup));
    m_tempLimit = new QDoubleSpinBox(limitGroup);
    m_tempLimit->setRange(30.0, 120.0);
    m_tempLimit->setDecimals(0);
    m_tempLimit->setSingleStep(1);
    m_tempLimit->setSuffix(QStringLiteral(" ℃"));
    ll->addWidget(m_tempLimit);
    QPushButton *save = new QPushButton(QStringLiteral("保存阈值"), limitGroup);
    ll->addWidget(save);
    middle->addWidget(limitGroup, 1);

    lay->addLayout(middle);

    m_commandState = new QLabel(QStringLiteral("命令状态：暂无"), this);
    m_commandState->setStyleSheet(QStringLiteral("color:#57606a;"));
    lay->addWidget(m_commandState);
    lay->addStretch(1);

    connect(switchOn, &QPushButton::clicked, this, [this]() {
        if (m_roomId.isEmpty())
            return;
        QJsonObject params;
        params.insert(QStringLiteral("state"), 1);
        emit sendCommandRequested(m_roomId, QStringLiteral("SET_SWITCH"), params);
    });
    connect(switchOff, &QPushButton::clicked, this, [this]() {
        if (m_roomId.isEmpty())
            return;
        QJsonObject params;
        params.insert(QStringLiteral("state"), 0);
        emit sendCommandRequested(m_roomId, QStringLiteral("SET_SWITCH"), params);
    });
    connect(readStatus, &QPushButton::clicked, this, [this]() {
        if (m_roomId.isEmpty())
            return;
        emit sendCommandRequested(m_roomId, QStringLiteral("READ_STATUS"), QJsonObject());
    });
    connect(setInterval, &QPushButton::clicked, this, [this]() {
        if (m_roomId.isEmpty())
            return;
        QJsonObject params;
        params.insert(QStringLiteral("interval"), m_interval->value());
        emit sendCommandRequested(m_roomId, QStringLiteral("SET_INTERVAL"), params);
    });
    connect(save, &QPushButton::clicked, this, [this]() {
        if (m_roomId.isEmpty())
            return;
        emit saveLimitsRequested(m_roomId, m_ratedPower->value(), m_tempLimit->value());
    });
}

void RoomDetailPage::showRoom(const RoomRow &r)
{
    if (m_roomId != r.roomId) {
        m_roomId = r.roomId;
        m_ratedPower->setValue(r.ratedPower);
        m_tempLimit->setValue(r.tempLimit);
        m_powerChart->clear();
        m_currentChart->clear();
        m_tempChart->clear();
    }
    if (r.online) {
        const qint64 ts = r.lastSeen > 0 ? r.lastSeen : QDateTime::currentMSecsSinceEpoch();
        m_powerChart->appendPoint(ts, r.power);
        m_currentChart->appendPoint(ts, r.current);
        m_tempChart->appendPoint(ts, r.temperature);
    }
    m_title->setText(QStringLiteral("房间 %1（%2）").arg(r.roomId, r.building));

    const QString stateColor = !r.online ? QStringLiteral("#57606a")
                                         : ((r.overPower || r.overTemp) ? QStringLiteral("#c8232c")
                                                                        : QStringLiteral("#1a7f37"));
    const QString stateText = !r.online ? QStringLiteral("离线")
                                        : ((r.overPower || r.overTemp) ? QStringLiteral("告警") : QStringLiteral("在线"));
    m_state->setText(QStringLiteral("<span style='color:%1;font-weight:600;'>%2</span>").arg(stateColor, stateText));

    auto cell = [](const QString &name, const QString &val) {
        return QStringLiteral("<td style='padding:6px 18px 6px 0;'><span style='color:#57606a;'>%1</span><br>"
                              "<span style='font-size:17px;font-weight:600;'>%2</span></td>")
            .arg(name, val);
    };
    const QString html = QStringLiteral("<table><tr>")
                         + cell(QStringLiteral("电压"), QString::number(r.voltage, 'f', 1) + QStringLiteral(" V"))
                         + cell(QStringLiteral("电流"), QString::number(r.current, 'f', 2) + QStringLiteral(" A"))
                         + cell(QStringLiteral("功率"), QString::number(r.power, 'f', 1) + QStringLiteral(" W"))
                         + cell(QStringLiteral("电能"), QString::number(r.energyKwh, 'f', 2) + QStringLiteral(" kWh"))
                         + cell(QStringLiteral("线路温度"), QString::number(r.temperature, 'f', 1) + QStringLiteral(" ℃"))
                         + cell(QStringLiteral("功率因数"), QString::number(r.powerFactor, 'f', 2))
                         + QStringLiteral("</tr></table>");
    m_values->setText(html);
}

void RoomDetailPage::clearRoom()
{
    m_roomId.clear();
    m_title->setText(QStringLiteral("房间详情（未选择房间）"));
    m_state->setText(QStringLiteral("-"));
    m_values->setText(QStringLiteral("请从“实时监测”页面双击一个房间。"));
    m_powerChart->clear();
    m_currentChart->clear();
    m_tempChart->clear();
}

void RoomDetailPage::setCommandState(const QString &state)
{
    m_commandState->setText(QStringLiteral("命令状态：") + state);
}