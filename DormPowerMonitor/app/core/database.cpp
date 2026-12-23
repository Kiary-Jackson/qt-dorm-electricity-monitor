#include "database.h"

#include <QDateTime>
#include <QFile>
#include <QSqlError>
#include <QSqlQuery>
#include <QTextStream>
#include <QVariant>

Database::Database()
    : m_connectionName(QStringLiteral("dorm_main"))
{
}

Database::~Database()
{
    close();
}

QSqlDatabase Database::database() const
{
    return QSqlDatabase::database(m_connectionName);
}

bool Database::open(const QString &path, QString *error)
{
    close();
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    db.setDatabaseName(path);
    if (!db.open()) {
        m_lastError = db.lastError().text();
        if (error)
            *error = m_lastError;
        return false;
    }
    QSqlQuery q(db);
    q.exec(QStringLiteral("PRAGMA journal_mode=WAL"));
    q.exec(QStringLiteral("PRAGMA synchronous=NORMAL"));
    if (!initSchema(error)) {
        close();
        return false;
    }
    return true;
}

bool Database::initSchema(QString *error)
{
    const QStringList statements = {
        QStringLiteral("CREATE TABLE IF NOT EXISTS room ("
                       "room_id TEXT PRIMARY KEY,"
                       "building TEXT NOT NULL,"
                       "floor INTEGER NOT NULL DEFAULT 0,"
                       "room_no TEXT NOT NULL,"
                       "rated_power REAL NOT NULL DEFAULT 1200,"
                       "temp_limit REAL NOT NULL DEFAULT 65,"
                       "enabled INTEGER NOT NULL DEFAULT 1,"
                       "online INTEGER NOT NULL DEFAULT 0,"
                       "last_seen INTEGER NOT NULL DEFAULT 0)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS telemetry ("
                       "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                       "room_id TEXT NOT NULL,"
                       "ts INTEGER NOT NULL,"
                       "voltage REAL NOT NULL,"
                       "current REAL NOT NULL,"
                       "power REAL NOT NULL,"
                       "energy_kwh REAL NOT NULL,"
                       "temperature REAL NOT NULL,"
                       "power_factor REAL NOT NULL)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_telemetry_room_ts ON telemetry(room_id, ts)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS alarm ("
                       "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                       "room_id TEXT NOT NULL,"
                       "type TEXT NOT NULL,"
                       "level TEXT NOT NULL,"
                       "ts INTEGER NOT NULL,"
                       "value REAL NOT NULL DEFAULT 0,"
                       "threshold REAL NOT NULL DEFAULT 0,"
                       "status TEXT NOT NULL DEFAULT 'active',"
                       "ack_time INTEGER NOT NULL DEFAULT 0,"
                       "ack_user TEXT NOT NULL DEFAULT '',"
                       "note TEXT NOT NULL DEFAULT '')"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS command_log ("
                       "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                       "room_id TEXT NOT NULL,"
                       "seq INTEGER NOT NULL,"
                       "command TEXT NOT NULL,"
                       "params TEXT NOT NULL DEFAULT '',"
                       "status TEXT NOT NULL DEFAULT '',"
                       "sent_at INTEGER NOT NULL DEFAULT 0,"
                       "ack_at INTEGER NOT NULL DEFAULT 0,"
                       "retry_count INTEGER NOT NULL DEFAULT 0,"
                       "err TEXT NOT NULL DEFAULT '')"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS app_setting ("
                       "key TEXT PRIMARY KEY,"
                       "value TEXT NOT NULL DEFAULT '')"),
    };
    for (const QString &sql : statements) {
        if (!exec(sql, QStringLiteral("initSchema"))) {
            if (error)
                *error = m_lastError;
            return false;
        }
    }
    return true;
}

void Database::close()
{
    if (QSqlDatabase::contains(m_connectionName)) {
        {
            QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
            if (db.isOpen())
                db.close();
        }
        QSqlDatabase::removeDatabase(m_connectionName);
    }
}

bool Database::isOpen() const
{
    return QSqlDatabase::contains(m_connectionName) && database().isOpen();
}

bool Database::exec(const QString &sql, const QString &context)
{
    QSqlQuery q(database());
    if (!q.exec(sql)) {
        m_lastError = context + QStringLiteral(": ") + q.lastError().text();
        return false;
    }
    return true;
}

bool Database::upsertRoom(const QString &roomId, const QString &building, int floor, const QString &roomNo,
                          double ratedPower, double tempLimit)
{
    QSqlQuery q(database());
    q.prepare(QStringLiteral(
        "INSERT INTO room(room_id, building, floor, room_no, rated_power, temp_limit) "
        "VALUES(?, ?, ?, ?, ?, ?) "
        "ON CONFLICT(room_id) DO UPDATE SET building=excluded.building, floor=excluded.floor, "
        "room_no=excluded.room_no"));
    q.addBindValue(roomId);
    q.addBindValue(building);
    q.addBindValue(floor);
    q.addBindValue(roomNo);
    q.addBindValue(ratedPower);
    q.addBindValue(tempLimit);
    if (!q.exec()) {
        m_lastError = QStringLiteral("upsertRoom: ") + q.lastError().text();
        return false;
    }
    return true;
}

bool Database::setRoomOnline(const QString &roomId, bool online, qint64 lastSeen)
{
    QSqlQuery q(database());
    q.prepare(QStringLiteral("UPDATE room SET online=?, last_seen=? WHERE room_id=?"));
    q.addBindValue(online ? 1 : 0);
    q.addBindValue(lastSeen);
    q.addBindValue(roomId);
    if (!q.exec()) {
        m_lastError = QStringLiteral("setRoomOnline: ") + q.lastError().text();
        return false;
    }
    return true;
}

bool Database::updateRoomLimits(const QString &roomId, double ratedPower, double tempLimit)
{
    QSqlQuery q(database());
    q.prepare(QStringLiteral("UPDATE room SET rated_power=?, temp_limit=? WHERE room_id=?"));
    q.addBindValue(ratedPower);
    q.addBindValue(tempLimit);
    q.addBindValue(roomId);
    if (!q.exec()) {
        m_lastError = QStringLiteral("updateRoomLimits: ") + q.lastError().text();
        return false;
    }
    return true;
}

bool Database::insertTelemetry(const protocol::Telemetry &t)
{
    QSqlQuery q(database());
    q.prepare(QStringLiteral(
        "INSERT INTO telemetry(room_id, ts, voltage, current, power, energy_kwh, temperature, power_factor) "
        "VALUES(?, ?, ?, ?, ?, ?, ?, ?)"));
    q.addBindValue(t.deviceId);
    q.addBindValue(t.timestamp);
    q.addBindValue(t.voltage);
    q.addBindValue(t.current);
    q.addBindValue(t.power);
    q.addBindValue(t.energyKwh);
    q.addBindValue(t.temperature);
    q.addBindValue(t.powerFactor);
    if (!q.exec()) {
        m_lastError = QStringLiteral("insertTelemetry: ") + q.lastError().text();
        return false;
    }
    return true;
}

qint64 Database::insertAlarm(const QString &roomId, const QString &type, const QString &level,
                             qint64 ts, double value, double threshold)
{
    QSqlQuery q(database());
    q.prepare(QStringLiteral(
        "INSERT INTO alarm(room_id, type, level, ts, value, threshold, status) VALUES(?, ?, ?, ?, ?, ?, 'active')"));
    q.addBindValue(roomId);
    q.addBindValue(type);
    q.addBindValue(level);
    q.addBindValue(ts);
    q.addBindValue(value);
    q.addBindValue(threshold);
    if (!q.exec()) {
        m_lastError = QStringLiteral("insertAlarm: ") + q.lastError().text();
        return -1;
    }
    return q.lastInsertId().toLongLong();
}

bool Database::updateAlarm(qint64 alarmId, const QString &status, qint64 ackTime,
                           const QString &ackUser, const QString &note)
{
    QSqlQuery q(database());
    q.prepare(QStringLiteral(
        "UPDATE alarm SET status=?, ack_time=?, ack_user=?, note=? WHERE id=?"));
    q.addBindValue(status);
    // 模型中的空备注/空确认人可能是 null QString，直接绑定会变成 NULL 触发 NOT NULL 约束。
    q.addBindValue(ackTime);
    q.addBindValue(ackUser.isNull() ? QStringLiteral("") : ackUser);
    q.addBindValue(note.isNull() ? QStringLiteral("") : note);
    q.addBindValue(alarmId);
    if (!q.exec()) {
        m_lastError = QStringLiteral("updateAlarm: ") + q.lastError().text();
        return false;
    }
    return true;
}

bool Database::insertCommandLog(const QString &roomId, qint64 seq, const QString &command,
                                const QString &params, const QString &status, qint64 sentAt)
{
    QSqlQuery q(database());
    q.prepare(QStringLiteral(
        "INSERT INTO command_log(room_id, seq, command, params, status, sent_at) VALUES(?, ?, ?, ?, ?, ?)"));
    q.addBindValue(roomId);
    q.addBindValue(seq);
    q.addBindValue(command);
    q.addBindValue(params);
    q.addBindValue(status);
    q.addBindValue(sentAt);
    if (!q.exec()) {
        m_lastError = QStringLiteral("insertCommandLog: ") + q.lastError().text();
        return false;
    }
    return true;
}

bool Database::updateCommandLog(qint64 seq, const QString &status, qint64 ackAt, int retryCount, const QString &err)
{
    QSqlQuery q(database());
    q.prepare(QStringLiteral(
        "UPDATE command_log SET status=?, ack_at=?, retry_count=?, err=? WHERE seq=?"));
    q.addBindValue(status);
    q.addBindValue(ackAt);
    q.addBindValue(retryCount);
    q.addBindValue(err.isNull() ? QStringLiteral("") : err);
    q.addBindValue(seq);
    if (!q.exec()) {
        m_lastError = QStringLiteral("updateCommandLog: ") + q.lastError().text();
        return false;
    }
    return true;
}

QVector<TelemetryRecord> Database::queryTelemetry(const QString &roomId, qint64 fromMs, qint64 toMs, int limit) const
{
    QVector<TelemetryRecord> result;
    QString sql = QStringLiteral(
        "SELECT room_id, ts, voltage, current, power, energy_kwh, temperature, power_factor "
        "FROM telemetry WHERE ts >= ? AND ts <= ?");
    if (!roomId.isEmpty())
        sql += QStringLiteral(" AND room_id = ?");
    sql += QStringLiteral(" ORDER BY ts ASC LIMIT ?");

    QSqlQuery q(database());
    q.prepare(sql);
    q.addBindValue(fromMs);
    q.addBindValue(toMs);
    if (!roomId.isEmpty())
        q.addBindValue(roomId);
    q.addBindValue(limit);
    if (!q.exec())
        return result;
    while (q.next()) {
        TelemetryRecord r;
        r.roomId = q.value(0).toString();
        r.ts = q.value(1).toLongLong();
        r.voltage = q.value(2).toDouble();
        r.current = q.value(3).toDouble();
        r.power = q.value(4).toDouble();
        r.energyKwh = q.value(5).toDouble();
        r.temperature = q.value(6).toDouble();
        r.powerFactor = q.value(7).toDouble();
        result.append(r);
    }
    return result;
}

QVector<QPair<QString, double>> Database::queryHourlyEnergy(const QString &roomId, qint64 fromMs, qint64 toMs) const
{
    QVector<QPair<QString, double>> result;
    QString sql = QStringLiteral(
        "SELECT strftime('%H', ts / 1000, 'unixepoch', 'localtime') AS h, "
        "MAX(energy_kwh) - MIN(energy_kwh) AS e FROM telemetry WHERE ts >= ? AND ts <= ?");
    if (!roomId.isEmpty())
        sql += QStringLiteral(" AND room_id = ?");
    sql += QStringLiteral(" GROUP BY h ORDER BY h");

    QSqlQuery q(database());
    q.prepare(sql);
    q.addBindValue(fromMs);
    q.addBindValue(toMs);
    if (!roomId.isEmpty())
        q.addBindValue(roomId);
    if (!q.exec())
        return result;
    while (q.next()) {
        const double energy = qMax(0.0, q.value(1).toDouble());
        result.append(qMakePair(q.value(0).toString(), energy));
    }
    return result;
}

QVector<QPair<QString, double>> Database::queryRoomEnergyRanking(qint64 fromMs, qint64 toMs) const
{
    QVector<QPair<QString, double>> result;
    QSqlQuery q(database());
    q.prepare(QStringLiteral(
        "SELECT room_id, MAX(energy_kwh) - MIN(energy_kwh) AS e "
        "FROM telemetry WHERE ts >= ? AND ts <= ? "
        "GROUP BY room_id ORDER BY e DESC, room_id ASC"));
    q.addBindValue(fromMs);
    q.addBindValue(toMs);
    if (!q.exec())
        return result;
    while (q.next()) {
        const double energy = qMax(0.0, q.value(1).toDouble());
        result.append(qMakePair(q.value(0).toString(), energy));
    }
    return result;
}

QString Database::setting(const QString &key, const QString &defaultValue) const
{
    QSqlQuery q(database());
    q.prepare(QStringLiteral("SELECT value FROM app_setting WHERE key = ?"));
    q.addBindValue(key);
    if (q.exec() && q.next())
        return q.value(0).toString();
    return defaultValue;
}

bool Database::setSetting(const QString &key, const QString &value)
{
    QSqlQuery q(database());
    q.prepare(QStringLiteral("INSERT INTO app_setting(key, value) VALUES(?, ?) "
                             "ON CONFLICT(key) DO UPDATE SET value = excluded.value"));
    q.addBindValue(key);
    q.addBindValue(value);
    if (!q.exec()) {
        m_lastError = QStringLiteral("setSetting: ") + q.lastError().text();
        return false;
    }
    return true;
}

bool Database::exportTelemetryCsv(const QString &filePath, QString *error)
{
    QSqlQuery q(database());
    if (!q.exec(QStringLiteral(
            "SELECT room_id, ts, voltage, current, power, energy_kwh, temperature, power_factor "
            "FROM telemetry ORDER BY ts DESC LIMIT 50000"))) {
        m_lastError = QStringLiteral("exportTelemetryCsv: ") + q.lastError().text();
        if (error)
            *error = m_lastError;
        return false;
    }

    QFile f(filePath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        m_lastError = QStringLiteral("无法写入文件：") + f.errorString();
        if (error)
            *error = m_lastError;
        return false;
    }
    f.write("\xEF\xBB\xBF"); // UTF-8 BOM，保证 Excel 正常识别中文
    QTextStream out(&f);
    out << "room_id,time,voltage,current,power,energy_kwh,temperature,power_factor\n";
    while (q.next()) {
        const QString room = q.value(0).toString();
        const qint64 ts = q.value(1).toLongLong();
        const QString timeText = QDateTime::fromMSecsSinceEpoch(ts).toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
        out << room << ',' << timeText << ','
            << QString::number(q.value(2).toDouble(), 'f', 1) << ','
            << QString::number(q.value(3).toDouble(), 'f', 2) << ','
            << QString::number(q.value(4).toDouble(), 'f', 1) << ','
            << QString::number(q.value(5).toDouble(), 'f', 3) << ','
            << QString::number(q.value(6).toDouble(), 'f', 1) << ','
            << QString::number(q.value(7).toDouble(), 'f', 2) << '\n';
    }
    return true;
}