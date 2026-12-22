#include "settingspage.h"

#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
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
        "全局默认值适用于新接入的房间，以及尚未在“房间详情”中单独修改过阈值的房间。"
        "保存后立即生效并写入数据库 app_setting 表。"), this);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color:#57606a;"));
    lay->addWidget(hint);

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

    QPushButton *saveBtn = new QPushButton(QStringLiteral("保存并立即生效"), group);
    saveBtn->setFixedWidth(180);
    form->addRow(QString(), saveBtn);

    lay->addWidget(group);

    m_status = new QLabel(this);
    m_status->setStyleSheet(QStringLiteral("color:#1a7f37;"));
    lay->addWidget(m_status);

    QLabel *fixedInfo = new QLabel(QStringLiteral(
        "以下协议参数为编译期常量（见 common/protocol.h）：心跳间隔 %1 ms，离线判定 %2 ms，"
        "命令应答超时 %3 ms。峰平谷时段与分时电价规则留待后续迭代。")
        .arg(protocol::kHeartbeatIntervalMs).arg(protocol::kOfflineTimeoutMs).arg(protocol::kCommandTimeoutMs),
        this);
    fixedInfo->setWordWrap(true);
    fixedInfo->setStyleSheet(QStringLiteral("color:#57606a;"));
    lay->addWidget(fixedInfo);
    lay->addStretch(1);

    connect(saveBtn, &QPushButton::clicked, this, &SettingsPage::onSave);
    reload();
}

void SettingsPage::reload()
{
    m_powerLimit->setValue(m_ctl->defaultPowerLimit());
    m_tempLimit->setValue(m_ctl->defaultTempLimit());
    m_sustainedSec->setValue(m_ctl->sustainedSec());
    m_status->clear();
}

void SettingsPage::onSave()
{
    m_ctl->applyDefaultRules(m_powerLimit->value(), m_tempLimit->value(), m_sustainedSec->value());
    m_status->setText(QStringLiteral("已保存并生效：过功率阈值 %1 W，温度阈值 %2 ℃，持续判定 %3 秒。")
                          .arg(m_powerLimit->value(), 0, 'f', 0)
                          .arg(m_tempLimit->value(), 0, 'f', 0)
                          .arg(m_sustainedSec->value()));
}