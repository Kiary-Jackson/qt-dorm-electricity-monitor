#include "appcontroller.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QMetaObject>
#include <QThread>
#include <QTimer>
#include <cmath>

#include "model/alarmtablemodel.h"
#include "model/commlogmodel.h"
#include "model/roomtablemodel.h"
#include "networkworker.h"

namespace {

qint64 nowMs()
{
    return QDateTime::currentMSecsSinceEpoch();
}

QString toDbStatus(const QString &status)
{
    if (status == QStringLiteral("已确认"))
        return QStringLiteral("acknowledged");
    if (status == QStringLiteral("已恢复"))
        return QStringLiteral("recovered");
    if (status == QStringLiteral("已关闭"))
        return QStringLiteral("closed");
    return QStringLiteral("active");
}

void parseRoomId(const QString &roomId, QString *building, int *floor, QString *roomNo)
{
    const QStringList parts = roomId.split(QLatin1Char('-'));
    const QString prefix = parts.size() >= 2 ? parts.at(0) : QString();
    const QString no = parts.size() >= 2 ? parts.at(1) : roomId;
    *building = prefix.isEmpty() ? QStringLiteral("未知楼栋") : prefix + QStringLiteral("号楼");
    *roomNo = no;
    bool ok = false;
    const int f = no.left(1).toInt(&ok);
    *floor = ok ? f : 0;
}

} // namespace

AppController::AppController(QObject *parent)
    : QObject(parent)
{
    qRegisterMetaType<protocol::Telemetry>("protocol::Telemetry");

    m_roomModel = new RoomTableModel(this);
    m_alarmModel = new AlarmTableModel(this);
    m_commModel = new CommLogModel(this);
    m_engine = new AlarmEngine(this);

    connect(m_engine, &AlarmEngine::alarmRaised, this, &AppController::onAlarmRaised);
    connect(m_engine, &AlarmEngine::alarmRecovered, this, &AppController::onAlarmRecovered);
}

AppController::~AppController()
{
    shutdown();
}

bool AppController::start(const QString &dbPath, quint16 port)
{
    QString err;
    if (!m_db.open(dbPath, &err)) {
        emit serverStatusChanged(QStringLiteral("数据库打开失败：") + err);
        return false;
    }

    // 载入上次保存的全局默认规则
    const double powerLimit = m_db.setting(QStringLiteral("power_limit"),
                                           QString::number(protocol::kDefaultPowerLimit)).toDouble();
    const double tempLimit = m_db.setting(QStringLiteral("temp_limit"),
                                          QString::number(protocol::kDefaultTempLimit)).toDouble();
    const int sustained = m_db.setting(QStringLiteral("sustained_sec"),
                                       QString::number(protocol::kDefaultSustainedSec)).toInt();
    m_engine->setDefaults(powerLimit, tempLimit, qBound(1, sustained, 60));

    // 载入上次保存的分时电价配置
    const TariffConfig def;
    m_tariff.valleyStart = m_db.setting(QStringLiteral("tou_valley_start"), QString::number(def.valleyStart)).toInt();
    m_tariff.valleyEnd = m_db.setting(QStringLiteral("tou_valley_end"), QString::number(def.valleyEnd)).toInt();
    m_tariff.peakStart = m_db.setting(QStringLiteral("tou_peak_start"), QString::number(def.peakStart)).toInt();
    m_tariff.peakEnd = m_db.setting(QStringLiteral("tou_peak_end"), QString::number(def.peakEnd)).toInt();
    m_tariff.valleyPrice = m_db.setting(QStringLiteral("tou_price_valley"), QString::number(def.valleyPrice)).toDouble();
    m_tariff.flatPrice = m_db.setting(QStringLiteral("tou_price_flat"), QString::number(def.flatPrice)).toDouble();
    m_tariff.peakPrice = m_db.setting(QStringLiteral("tou_price_peak"), QString::number(def.peakPrice)).toDouble();
    if (!m_tariff.validate())
        m_tariff = def; // 数据库中数据异常时回退到默认配置

    m_thread = new QThread(this);
    m_worker = new NetworkWorker(port);
    m_worker->moveToThread(m_thread);
    connect(m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(m_thread, &QThread::finished, this, [this]() { m_worker = nullptr; });

    connect(m_worker, &NetworkWorker::listening, this, &AppController::onListening);
    connect(m_worker, &NetworkWorker::listenFailed, this, &AppController::onListenFailed);
    connect(m_worker, &NetworkWorker::rawMessage, this, &AppController::onRawMessage);
    connect(m_worker, &NetworkWorker::registerReceived, this, &AppController::onRegisterReceived);
    connect(m_worker, &NetworkWorker::telemetryReceived, this, &AppController::onTelemetry);
    connect(m_worker, &NetworkWorker::heartbeatReceived, this, &AppController::onHeartbeatReceived);
    connect(m_worker, &NetworkWorker::eventReceived, this, &AppController::onEventReceived);
    connect(m_worker, &NetworkWorker::ackReceived, this, &AppController::onAckReceived);
    connect(m_worker, &NetworkWorker::protocolError, this, &AppController::onProtocolError);
    connect(m_worker, &NetworkWorker::deviceTimedOut, this, &AppController::onDeviceTimedOut);
    connect(m_worker, &NetworkWorker::gatewayDisconnected, this, &AppController::onGatewayDisconnected);
    connect(m_worker, &NetworkWorker::sendFailed, this, &AppController::onSendFailed);
    connect(this, &AppController::dispatchJson, m_worker, &NetworkWorker::sendJson);

    m_thread->start();
    QMetaObject::invokeMethod(m_worker, "start", Qt::QueuedConnection);
    return true;
}

void AppController::shutdown()
{
    if (m_thread && m_thread->isRunning()) {
        if (m_worker)
            QMetaObject::invokeMethod(m_worker, "stop", Qt::BlockingQueuedConnection);
        m_thread->quit();
        m_thread->wait(3000);
    }
    m_db.close();
}

void AppController::onListening(quint16 port)
{
    emit serverStatusChanged(QStringLiteral("正在监听 127.0.0.1:%1").arg(port));
}

void AppController::onListenFailed(const QString &error)
{
    emit serverStatusChanged(QStringLiteral("监听失败：") + error);
}

void AppController::onRawMessage(const QString &direction, const QString &deviceId, const QString &msgType,
                                 qint64 seq, bool ok, const QString &text)
{
    const QString result = ok ? (direction == QLatin1String("TX") ? QStringLiteral("已发送") : QStringLiteral("已接收"))
                              : QStringLiteral("异常");
    m_commModel->append(direction, deviceId, msgType, seq, ok, result, text);
}

void AppController::onProtocolError(const QString &reason, const QString &text)
{
    Q_UNUSED(text);
    m_commModel->append(QStringLiteral("SYS"), QStringLiteral("-"), QStringLiteral("-"), -1, false,
                        QStringLiteral("协议异常:") + reason, reason);
}

void AppController::onRegisterReceived(const QString &gatewayId, const QStringList &rooms)
{
    m_gatewayRooms.insert(gatewayId, rooms);
    const qint64 now = nowMs();
    for (const QString &roomId : rooms) {
        QString building, roomNo;
        int floor = 0;
        parseRoomId(roomId, &building, &floor, &roomNo);
        if (!m_roomModel->contains(roomId)) {
            m_roomModel->upsertRoom(roomId, building, floor, roomNo);
            m_roomModel->setLimits(roomId, m_engine->powerLimit(), m_engine->tempLimit());
            m_db.upsertRoom(roomId, building, floor, roomNo, m_engine->powerLimit(), m_engine->tempLimit());
        }
        const RoomRow *r = m_roomModel->room(roomId);
        const qint64 ts = r ? qMax(r->lastSeen, now) : now;
        m_roomModel->setOnline(roomId, true, ts);
        m_db.setRoomOnline(roomId, true, ts);
        recoverAlarms(roomId, QStringLiteral("设备离线"));
    }
}

void AppController::onTelemetry(const protocol::Telemetry &telemetry)
{
    if (!m_roomModel->applyTelemetry(telemetry))
        return; // 重复报文或未知房间

    const qint64 now = nowMs();
    m_db.insertTelemetry(telemetry);
    m_db.setRoomOnline(telemetry.deviceId, true, telemetry.timestamp);
    recoverAlarms(telemetry.deviceId, QStringLiteral("设备离线"));

    const RoomRow *row = m_roomModel->room(telemetry.deviceId);
    const double powerLimit = row ? row->ratedPower : m_engine->powerLimit();
    const double tempLimit = row ? row->tempLimit : m_engine->tempLimit();
    m_engine->evaluate(telemetry.deviceId, telemetry, now, powerLimit, tempLimit);
}

void AppController::onHeartbeatReceived(const QString &deviceId, qint64 timestamp, qint64 seq)
{
    Q_UNUSED(seq);
    const RoomRow *r = m_roomModel->room(deviceId);
    if (!r)
        return;
    const bool wasOffline = !r->online;
    const qint64 ts = timestamp > 0 ? timestamp : nowMs();
    m_roomModel->setOnline(deviceId, true, ts);
    m_db.setRoomOnline(deviceId, true, ts);
    if (wasOffline)
        recoverAlarms(deviceId, QStringLiteral("设备离线"));
}

void AppController::onEventReceived(const QString &deviceId, const QString &event, double value, qint64 seq)
{
    Q_UNUSED(seq);
    raiseAlarm(deviceId, QStringLiteral("设备事件:") + event, QStringLiteral("提示"), value, 0.0);
}

void AppController::onDeviceTimedOut(const QString &deviceId)
{
    const bool wasOnline = m_roomModel->setOffline(deviceId);
    const RoomRow *r = m_roomModel->room(deviceId);
    if (r)
        m_db.setRoomOnline(deviceId, false, r->lastSeen);
    if (wasOnline)
        raiseAlarm(deviceId, QStringLiteral("设备离线"), QStringLiteral("警告"), 0.0, 0.0);
}

void AppController::onGatewayDisconnected(const QString &gatewayId)
{
    const QStringList rooms = m_gatewayRooms.value(gatewayId);
    for (const QString &roomId : rooms) {
        const bool wasOnline = m_roomModel->setOffline(roomId);
        const RoomRow *r = m_roomModel->room(roomId);
        if (r)
            m_db.setRoomOnline(roomId, false, r->lastSeen);
        if (wasOnline)
            raiseAlarm(roomId, QStringLiteral("设备离线"), QStringLiteral("警告"), 0.0, 0.0);
    }
}

void AppController::raiseAlarm(const QString &roomId, const QString &type, const QString &level,
                               double value, double threshold)
{
    const qint64 ts = nowMs();
    const qint64 id = m_db.insertAlarm(roomId, type, level, ts, value, threshold);
    if (id > 0)
        m_alarmModel->addAlarm(id, roomId, type, level, ts, value, threshold);
}

void AppController::recoverAlarms(const QString &roomId, const QString &type)
{
    const QList<qint64> ids = m_alarmModel->markRecovered(roomId, type);
    for (qint64 id : ids) {
        const AlarmRow *a = m_alarmModel->alarm(id);
        if (a)
            m_db.updateAlarm(id, toDbStatus(a->status), a->ackTime, a->ackUser, a->note);
    }
}

void AppController::onAlarmRaised(const QString &roomId, const QString &type, const QString &level,
                                  double value, double threshold, qint64 ts)
{
    Q_UNUSED(ts);
    raiseAlarm(roomId, type, level, value, threshold);
}

void AppController::onAlarmRecovered(const QString &roomId, const QString &type)
{
    recoverAlarms(roomId, type);
}

void AppController::sendCommand(const QString &roomId, const QString &command, const QJsonObject &params)
{
    const qint64 seq = m_nextSeq++;
    const qint64 now = nowMs();
    const QJsonObject json = protocol::makeCommand(roomId, seq, now, command, params);

    PendingCommand p;
    p.roomId = roomId;
    p.command = command;
    p.json = json;
    p.retries = 0;
    m_pending.insert(seq, p);

    const QString paramsText = QString::fromUtf8(QJsonDocument(params).toJson(QJsonDocument::Compact));
    m_db.insertCommandLog(roomId, seq, command, paramsText, QStringLiteral("发送中"), now);
    emit dispatchJson(json);
    emit commandStateChanged(roomId, command, seq, QStringLiteral("发送中"));

    QTimer::singleShot(protocol::kCommandTimeoutMs, this, [this, seq]() { handleCommandTimeout(seq); });
}

void AppController::handleCommandTimeout(qint64 seq)
{
    auto it = m_pending.find(seq);
    if (it == m_pending.end())
        return;

    if (it->retries == 0) {
        it->retries = 1;
        emit dispatchJson(it->json);
        m_db.updateCommandLog(seq, QStringLiteral("重试中"), 0, 1, QString());
        emit commandStateChanged(it->roomId, it->command, seq, QStringLiteral("重试中"));
        QTimer::singleShot(protocol::kCommandTimeoutMs, this, [this, seq]() { handleCommandTimeout(seq); });
    } else {
        const PendingCommand p = *it;
        m_pending.erase(it);
        m_db.updateCommandLog(seq, QStringLiteral("超时失败"), 0, p.retries, QStringLiteral("timeout"));
        emit commandStateChanged(p.roomId, p.command, seq, QStringLiteral("超时失败"));
    }
}

void AppController::onAckReceived(const QString &deviceId, qint64 seq, const QString &status, const QString &err)
{
    Q_UNUSED(deviceId);
    auto it = m_pending.find(seq);
    if (it == m_pending.end())
        return;
    const PendingCommand p = *it;
    m_pending.erase(it);

    const bool ok = (status == QLatin1String("ok"));
    const QString state = ok ? QStringLiteral("成功") : QStringLiteral("失败：") + err;
    m_db.updateCommandLog(seq, state, nowMs(), p.retries, ok ? QStringLiteral("") : err);
    emit commandStateChanged(p.roomId, p.command, seq, state);
}

void AppController::onSendFailed(const QString &deviceId, qint64 seq, const QString &err)
{
    auto it = m_pending.find(seq);
    if (it == m_pending.end())
        return;
    const PendingCommand p = *it;
    m_pending.erase(it);
    const QString state = QStringLiteral("失败：") + err;
    m_db.updateCommandLog(seq, state, 0, p.retries, err);
    emit commandStateChanged(p.roomId, p.command, seq, state);
    Q_UNUSED(deviceId);
}

void AppController::setRoomLimits(const QString &roomId, double ratedPower, double tempLimit)
{
    m_roomModel->setLimits(roomId, ratedPower, tempLimit);
    m_db.updateRoomLimits(roomId, ratedPower, tempLimit);
}

double AppController::defaultPowerLimit() const
{
    return m_engine->powerLimit();
}

double AppController::defaultTempLimit() const
{
    return m_engine->tempLimit();
}

int AppController::sustainedSec() const
{
    return m_engine->sustainedSec();
}

void AppController::applyDefaultRules(double powerLimit, double tempLimit, int sustainedSec)
{
    const double oldPower = m_engine->powerLimit();
    const double oldTemp = m_engine->tempLimit();
    m_engine->setDefaults(powerLimit, tempLimit, sustainedSec);
    m_db.setSetting(QStringLiteral("power_limit"), QString::number(powerLimit));
    m_db.setSetting(QStringLiteral("temp_limit"), QString::number(tempLimit));
    m_db.setSetting(QStringLiteral("sustained_sec"), QString::number(sustainedSec));

    // 尚未单独修改过阈值的房间（仍等于旧默认值）同步为新默认值
    const QStringList ids = m_roomModel->roomIds();
    for (const QString &roomId : ids) {
        const RoomRow *r = m_roomModel->room(roomId);
        if (!r)
            continue;
        if (qAbs(r->ratedPower - oldPower) < 1e-6 && qAbs(r->tempLimit - oldTemp) < 1e-6) {
            m_roomModel->setLimits(roomId, powerLimit, tempLimit);
            m_db.updateRoomLimits(roomId, powerLimit, tempLimit);
        }
    }
}

bool AppController::applyTariff(const TariffConfig &cfg, QString *error)
{
    if (!cfg.validate(error))
        return false;
    m_tariff = cfg;
    m_db.setSetting(QStringLiteral("tou_valley_start"), QString::number(cfg.valleyStart));
    m_db.setSetting(QStringLiteral("tou_valley_end"), QString::number(cfg.valleyEnd));
    m_db.setSetting(QStringLiteral("tou_peak_start"), QString::number(cfg.peakStart));
    m_db.setSetting(QStringLiteral("tou_peak_end"), QString::number(cfg.peakEnd));
    m_db.setSetting(QStringLiteral("tou_price_valley"), QString::number(cfg.valleyPrice, 'f', 3));
    m_db.setSetting(QStringLiteral("tou_price_flat"), QString::number(cfg.flatPrice, 'f', 3));
    m_db.setSetting(QStringLiteral("tou_price_peak"), QString::number(cfg.peakPrice, 'f', 3));
    return true;
}

QVector<TelemetryRecord> AppController::queryTelemetry(const QString &roomId, qint64 fromMs, qint64 toMs, int limit)
{
    return m_db.queryTelemetry(roomId, fromMs, toMs, limit);
}

QVector<QPair<QString, double>> AppController::queryHourlyEnergy(const QString &roomId, qint64 fromMs, qint64 toMs)
{
    return m_db.queryHourlyEnergy(roomId, fromMs, toMs);
}

QVector<QPair<QString, double>> AppController::roomEnergyRanking(qint64 fromMs, qint64 toMs)
{
    return m_db.queryRoomEnergyRanking(fromMs, toMs);
}

void AppController::acknowledgeAlarm(qint64 alarmId, const QString &user, const QString &note)
{
    const qint64 now = nowMs();
    if (!m_alarmModel->acknowledge(alarmId, user, note, now))
        return;
    const AlarmRow *a = m_alarmModel->alarm(alarmId);
    if (a)
        m_db.updateAlarm(alarmId, toDbStatus(a->status), a->ackTime, a->ackUser, a->note);
}

void AppController::closeAlarm(qint64 alarmId, const QString &user, const QString &note)
{
    const qint64 now = nowMs();
    if (!m_alarmModel->closeAlarm(alarmId, user, note, now))
        return;
    const AlarmRow *a = m_alarmModel->alarm(alarmId);
    if (a)
        m_db.updateAlarm(alarmId, toDbStatus(a->status), a->ackTime, a->ackUser, a->note);
}

bool AppController::exportTelemetryCsv(const QString &filePath, QString *error)
{
    return m_db.exportTelemetryCsv(filePath, error);
}