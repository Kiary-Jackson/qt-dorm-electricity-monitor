#pragma once

#include <QMainWindow>

class AppController;
class DashboardPage;
class HistoryPage;
class MonitorPage;
class RankingPage;
class RoomDetailPage;
class SettingsPage;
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

private:
    QWidget *buildAlarmPage();
    QWidget *buildCommPage();
    void showCommandState(const QString &roomId, const QString &command, const QString &state);

    AppController *m_ctl = nullptr;
    QListWidget *m_nav = nullptr;
    QStackedWidget *m_stack = nullptr;
    DashboardPage *m_dashboard = nullptr;
    MonitorPage *m_monitor = nullptr;
    RoomDetailPage *m_detail = nullptr;
    HistoryPage *m_history = nullptr;
    RankingPage *m_ranking = nullptr;
    SettingsPage *m_settings = nullptr;
    QTableView *m_alarmView = nullptr;
    QTableView *m_commView = nullptr;

    QLabel *m_serverLabel = nullptr;
    QLabel *m_onlineLabel = nullptr;
    QLabel *m_alarmLabel = nullptr;
    QLabel *m_clockLabel = nullptr;
};