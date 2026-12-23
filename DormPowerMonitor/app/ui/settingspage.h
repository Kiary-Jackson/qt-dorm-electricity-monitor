#pragma once

#include <QWidget>

class AppController;
class QDoubleSpinBox;
class QLabel;
class QSpinBox;

// 规则配置页面：修改全局默认告警阈值与分时电价（峰平谷）规则，
// 保存到 app_setting 并立即生效。
class SettingsPage : public QWidget
{
    Q_OBJECT
public:
    explicit SettingsPage(AppController *ctl, QWidget *parent = nullptr);
    void reload();

private slots:
    void onSave();
    void onSaveTariff();

private:
    AppController *m_ctl = nullptr;
    QDoubleSpinBox *m_powerLimit = nullptr;
    QDoubleSpinBox *m_tempLimit = nullptr;
    QSpinBox *m_sustainedSec = nullptr;
    QLabel *m_status = nullptr;

    QSpinBox *m_valleyStart = nullptr;
    QSpinBox *m_valleyEnd = nullptr;
    QSpinBox *m_peakStart = nullptr;
    QSpinBox *m_peakEnd = nullptr;
    QDoubleSpinBox *m_valleyPrice = nullptr;
    QDoubleSpinBox *m_flatPrice = nullptr;
    QDoubleSpinBox *m_peakPrice = nullptr;
    QLabel *m_tariffStatus = nullptr;
};