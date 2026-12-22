#pragma once

#include <QWidget>

class AppController;
class QDoubleSpinBox;
class QLabel;
class QSpinBox;

// 规则配置页面：修改全局默认阈值与持续判定时间，保存到 app_setting 并立即生效。
class SettingsPage : public QWidget
{
    Q_OBJECT
public:
    explicit SettingsPage(AppController *ctl, QWidget *parent = nullptr);
    void reload();

private slots:
    void onSave();

private:
    AppController *m_ctl = nullptr;
    QDoubleSpinBox *m_powerLimit = nullptr;
    QDoubleSpinBox *m_tempLimit = nullptr;
    QSpinBox *m_sustainedSec = nullptr;
    QLabel *m_status = nullptr;
};