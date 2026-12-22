#pragma once

#include <QMainWindow>

class AppController;
class DashboardPage;
class MonitorPage;
class RoomDetailPage;
class QLabel;
class QListWidget;
class QStackedWidget;
class QTableView;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(AppController *controller, QWidget *parent = nullptr);

private slots:
    void refreshUi();
    void onRoomActivated(const QString &roomId);
    void onAcknowledgeAlarm();
    void onCloseAlarm();
    void onExportCsv();

private:
    QWidget *buildAlarmPage();
    QWidget *buildHistoryPage();
    QWidget *buildCommPage();
    QWidget *buildSettingsPage();
    void showCommandState(const QString &roomId, const QString &command, const QString &state);

    AppController *m_ctl = nullptr;
    QListWidget *m_nav = nullptr;
    QStackedWidget *m_stack = nullptr;
    DashboardPage *m_dashboard = nullptr;
    MonitorPage *m_monitor = nullptr;
    RoomDetailPage *m_detail = nullptr;
    QTableView *m_alarmView = nullptr;
    QTableView *m_commView = nullptr;

    QLabel *m_serverLabel = nullptr;
    QLabel *m_onlineLabel = nullptr;
    QLabel *m_alarmLabel = nullptr;
    QLabel *m_clockLabel = nullptr;
};