#include "settingspage.h"

#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include "core/appcontroller.h"

SettingsPage::SettingsPage(AppController *ctl, QWidget *parent)
    : QWidget(parent), m_ctl(ctl)
{
    QVBoxLayout *lay = new QVBoxLayout(this);
    lay->setContentsMargins(16, 16, 16, 16);
    lay->setSpacing(12);

    QLabel *heading = new QLabel(QStringLiteral("规则配置"), this);
    heading->setStyleSheet(QStringLiteral("font-size:18px;font-weight:600;"));
    lay->addWidget(heading);

    QLabel *hint = new QLabel(QStringLiteral(
        "全局默认值适用于新接入的房间，以及尚未在“房间详情”中单独修改过阈值的房间；"
        "分时电价用于“历史与统计”页按小时估算电费。保存后立即生效并写入数据库 app_setting 表。"), this);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color:#57606a;"));
    lay->addWidget(hint);

    // ---- 默认告警规则 ----
    QGroupBox *group = new QGroupBox(QStringLiteral("默认告警规则"), this);
    QFormLayout *form = new QFormLayout(group);
    form->setSpacing(10);

    m_powerLimit = new QDoubleSpinBox(group);
    m_powerLimit->setRange(100.0, 5000.0);
    m_powerLimit->setDecimals(0);
    m_powerLimit->setSingleStep(50);
    m_powerLimit->setSuffix(QStringLiteral(" W"));
    form->addRow(QStringLiteral("过功率阈值："), m_powerLimit);

    m_tempLimit = new QDoubleSpinBox(group);
    m_tempLimit->setRange(30.0, 120.0);
    m_tempLimit->setDecimals(0);
    m_tempLimit->setSingleStep(1);
    m_tempLimit->setSuffix(QStringLiteral(" ℃"));
    form->addRow(QStringLiteral("线路温度阈值："), m_tempLimit);

    m_sustainedSec = new QSpinBox(group);
    m_sustainedSec->setRange(1, 60);
    m_sustainedSec->setSuffix(QStringLiteral(" 秒"));
    form->addRow(QStringLiteral("违规大功率电器持续判定："), m_sustainedSec);

    QPushButton *saveBtn = new QPushButton(QStringLiteral("保存告警规则"), group);
    saveBtn->setFixedWidth(180);
    form->addRow(QString(), saveBtn);

    lay->addWidget(group);

    m_status = new QLabel(this);
    m_status->setStyleSheet(QStringLiteral("color:#1a7f37;"));
    lay->addWidget(m_status);

    // ---- 分时电价（峰平谷）----
    QGroupBox *tariffGroup = new QGroupBox(QStringLiteral("分时电价（峰平谷）"), this);
    QFormLayout *tariffForm = new QFormLayout(tariffGroup);
    tariffForm->setSpacing(10);

    auto makeHourSpin = [tariffGroup](int maxVal) {
        QSpinBox *sp = new QSpinBox(tariffGroup);
        sp->setRange(0, maxVal);
        sp->setSuffix(QStringLiteral(" 时"));
        return sp;
    };
    auto addRangeRow = [this, tariffForm, tariffGroup, &makeHourSpin](const QString &label, QSpinBox *&start,
                                                                     QSpinBox *&end) {
        QWidget *row = new QWidget(tariffGroup);
        QHBoxLayout *hl = new QHBoxLayout(row);
        hl->setContentsMargins(0, 0, 0, 0);
        hl->setSpacing(6);
        start = makeHourSpin(23);
        end = makeHourSpin(24);
        hl->addWidget(start);
        hl->addWidget(new QLabel(QStringLiteral("至"), row));
        hl->addWidget(end);
        hl->addWidget(new QLabel(QStringLiteral("（左闭右开，结束可取 24；开始 > 结束表示跨零点）"), row));
        hl->addStretch(1);
        tariffForm->addRow(label, row);
    };
    addRangeRow(QStringLiteral("谷时段："), m_valleyStart, m_valleyEnd);
    addRangeRow(QStringLiteral("峰时段："), m_peakStart, m_peakEnd);

    auto makePriceSpin = [tariffGroup]() {
        QDoubleSpinBox *sp = new QDoubleSpinBox(tariffGroup);
        sp->setRange(0.0, 10.0);
        sp->setDecimals(3);
        sp->setSingleStep(0.05);
        sp->setSuffix(QStringLiteral(" 元/kWh"));
        return sp;
    };
    m_valleyPrice = makePriceSpin();
    m_flatPrice = makePriceSpin();
    m_peakPrice = makePriceSpin();
    tariffForm->addRow(QStringLiteral("谷段电价："), m_valleyPrice);
    tariffForm->addRow(QStringLiteral("平段电价（其余时段）："), m_flatPrice);
    tariffForm->addRow(QStringLiteral("峰段电价："), m_peakPrice);

    QPushButton *saveTariffBtn = new QPushButton(QStringLiteral("保存分时电价"), tariffGroup);
    saveTariffBtn->setFixedWidth(180);
    tariffForm->addRow(QString(), saveTariffBtn);

    lay->addWidget(tariffGroup);

    m_tariffStatus = new QLabel(this);
    m_tariffStatus->setWordWrap(true);
    m_tariffStatus->setStyleSheet(QStringLiteral("color:#1a7f37;"));
    lay->addWidget(m_tariffStatus);

    QLabel *fixedInfo = new QLabel(QStringLiteral(
        "以下协议参数为编译期常量（见 common/protocol.h）：心跳间隔 %1 ms，离线判定 %2 ms，"
        "命令应答超时 %3 ms。")
        .arg(protocol::kHeartbeatIntervalMs).arg(protocol::kOfflineTimeoutMs).arg(protocol::kCommandTimeoutMs),
        this);
    fixedInfo->setWordWrap(true);
    fixedInfo->setStyleSheet(QStringLiteral("color:#57606a;"));
    lay->addWidget(fixedInfo);
    lay->addStretch(1);

    connect(saveBtn, &QPushButton::clicked, this, &SettingsPage::onSave);
    connect(saveTariffBtn, &QPushButton::clicked, this, &SettingsPage::onSaveTariff);
    reload();
}

void SettingsPage::reload()
{
    m_powerLimit->setValue(m_ctl->defaultPowerLimit());
    m_tempLimit->setValue(m_ctl->defaultTempLimit());
    m_sustainedSec->setValue(m_ctl->sustainedSec());
    m_status->clear();

    const TariffConfig t = m_ctl->tariff();
    m_valleyStart->setValue(t.valleyStart);
    m_valleyEnd->setValue(t.valleyEnd);
    m_peakStart->setValue(t.peakStart);
    m_peakEnd->setValue(t.peakEnd);
    m_valleyPrice->setValue(t.valleyPrice);
    m_flatPrice->setValue(t.flatPrice);
    m_peakPrice->setValue(t.peakPrice);
    m_tariffStatus->clear();
}

void SettingsPage::onSave()
{
    m_ctl->applyDefaultRules(m_powerLimit->value(), m_tempLimit->value(), m_sustainedSec->value());
    m_status->setText(QStringLiteral("已保存并生效：过功率阈值 %1 W，温度阈值 %2 ℃，持续判定 %3 秒。")
                          .arg(m_powerLimit->value(), 0, 'f', 0)
                          .arg(m_tempLimit->value(), 0, 'f', 0)
                          .arg(m_sustainedSec->value()));
}

void SettingsPage::onSaveTariff()
{
    TariffConfig cfg;
    cfg.valleyStart = m_valleyStart->value();
    cfg.valleyEnd = m_valleyEnd->value();
    cfg.peakStart = m_peakStart->value();
    cfg.peakEnd = m_peakEnd->value();
    cfg.valleyPrice = m_valleyPrice->value();
    cfg.flatPrice = m_flatPrice->value();
    cfg.peakPrice = m_peakPrice->value();

    QString err;
    if (!m_ctl->applyTariff(cfg, &err)) {
        m_tariffStatus->setStyleSheet(QStringLiteral("color:#c8232c;"));
        m_tariffStatus->setText(QStringLiteral("保存失败：") + err);
        QMessageBox::warning(this, QStringLiteral("分时电价无效"), err);
        return;
    }
    m_tariffStatus->setStyleSheet(QStringLiteral("color:#1a7f37;"));
    m_tariffStatus->setText(QStringLiteral(
        "已保存并生效：峰段 %1–%2 时 %3 元/kWh；平段 %4 元/kWh；谷段 %5–%6 时 %7 元/kWh。")
        .arg(cfg.peakStart).arg(cfg.peakEnd).arg(cfg.peakPrice, 0, 'f', 3)
        .arg(cfg.flatPrice, 0, 'f', 3)
        .arg(cfg.valleyStart).arg(cfg.valleyEnd).arg(cfg.valleyPrice, 0, 'f', 3));
}