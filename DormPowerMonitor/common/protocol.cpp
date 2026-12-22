#include "protocol.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <cmath>

namespace protocol {

namespace {

QJsonValue num(double v)
{
    return QJsonValue(v);
}

bool readNumber(const QJsonObject &obj, const QString &key, double *out)
{
    const QJsonValue v = obj.value(key);
    if (!v.isDouble())
        return false;
    const double d = v.toDouble();
    if (!std::isfinite(d))
        return false;
    *out = d;
    return true;
}

} // namespace

QByteArray toLine(const QJsonObject &obj)
{
    QByteArray bytes = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    bytes.append('\n');
    return bytes;
}

QJsonObject makeRegister(const QString &gatewayId, const QStringList &rooms, qint64 seq, qint64 ts)
{
    QJsonArray arr;
    for (const QString &r : rooms)
        arr.append(r);
    QJsonObject payload;
    payload.insert(QStringLiteral("rooms"), arr);

    QJsonObject o;
    o.insert(QStringLiteral("msg_type"), QStringLiteral("register"));
    o.insert(QStringLiteral("gateway_id"), gatewayId);
    o.insert(QStringLiteral("timestamp"), ts);
    o.insert(QStringLiteral("seq"), seq);
    o.insert(QStringLiteral("payload"), payload);
    return o;
}

QJsonObject makeHeartbeat(const QString &deviceId, qint64 seq, qint64 ts)
{
    QJsonObject o;
    o.insert(QStringLiteral("msg_type"), QStringLiteral("heartbeat"));
    o.insert(QStringLiteral("device_id"), deviceId);
    o.insert(QStringLiteral("timestamp"), ts);
    o.insert(QStringLiteral("seq"), seq);
    return o;
}

QJsonObject makeTelemetry(const Telemetry &t)
{
    QJsonObject payload;
    payload.insert(QStringLiteral("voltage"), num(t.voltage));
    payload.insert(QStringLiteral("current"), num(t.current));
    payload.insert(QStringLiteral("power"), num(t.power));
    payload.insert(QStringLiteral("energy_kwh"), num(t.energyKwh));
    payload.insert(QStringLiteral("temperature"), num(t.temperature));
    payload.insert(QStringLiteral("power_factor"), num(t.powerFactor));

    QJsonObject o;
    o.insert(QStringLiteral("msg_type"), QStringLiteral("telemetry"));
    o.insert(QStringLiteral("device_id"), t.deviceId);
    o.insert(QStringLiteral("timestamp"), t.timestamp);
    o.insert(QStringLiteral("seq"), t.seq);
    o.insert(QStringLiteral("payload"), payload);
    return o;
}

QJsonObject makeEvent(const QString &deviceId, qint64 seq, qint64 ts, const QString &event, double value)
{
    QJsonObject payload;
    payload.insert(QStringLiteral("event"), event);
    payload.insert(QStringLiteral("value"), num(value));

    QJsonObject o;
    o.insert(QStringLiteral("msg_type"), QStringLiteral("event"));
    o.insert(QStringLiteral("device_id"), deviceId);
    o.insert(QStringLiteral("timestamp"), ts);
    o.insert(QStringLiteral("seq"), seq);
    o.insert(QStringLiteral("payload"), payload);
    return o;
}

QJsonObject makeAck(const QString &deviceId, qint64 seq, qint64 ts, bool ok, const QString &err)
{
    QJsonObject o;
    o.insert(QStringLiteral("msg_type"), QStringLiteral("ack"));
    o.insert(QStringLiteral("device_id"), deviceId);
    o.insert(QStringLiteral("timestamp"), ts);
    o.insert(QStringLiteral("seq"), seq);
    o.insert(QStringLiteral("status"), ok ? QStringLiteral("ok") : QStringLiteral("failed"));
    o.insert(QStringLiteral("err"), ok ? QString() : err);
    return o;
}

QJsonObject makeCommand(const QString &deviceId, qint64 seq, qint64 ts, const QString &command,
                        const QJsonObject &params)
{
    QJsonObject o;
    o.insert(QStringLiteral("msg_type"), QStringLiteral("command"));
    o.insert(QStringLiteral("device_id"), deviceId);
    o.insert(QStringLiteral("timestamp"), ts);
    o.insert(QStringLiteral("seq"), seq);
    o.insert(QStringLiteral("command"), command);
    o.insert(QStringLiteral("params"), params);
    return o;
}

ParsedMessage parseLine(const QByteArray &line)
{
    ParsedMessage r;
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(line, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        r.error = QStringLiteral("invalid_json");
        return r;
    }
    const QJsonObject o = doc.object();

    const QJsonValue mt = o.value(QStringLiteral("msg_type"));
    if (!mt.isString() || mt.toString().isEmpty()) {
        r.error = QStringLiteral("missing_msg_type");
        return r;
    }
    r.msgType = mt.toString();

    double ts = 0.0;
    if (!readNumber(o, QStringLiteral("timestamp"), &ts) || ts <= 0) {
        r.error = QStringLiteral("invalid_timestamp");
        return r;
    }
    double seq = 0.0;
    if (!readNumber(o, QStringLiteral("seq"), &seq) || seq < 0) {
        r.error = QStringLiteral("invalid_seq");
        return r;
    }
    r.timestamp = static_cast<qint64>(ts);
    r.seq = static_cast<qint64>(seq);

    const QString idKey = (r.msgType == QLatin1String("register")) ? QStringLiteral("gateway_id")
                                                                    : QStringLiteral("device_id");
    const QJsonValue idv = o.value(idKey);
    if (!idv.isString() || idv.toString().isEmpty()) {
        r.error = QStringLiteral("missing_device_id");
        return r;
    }
    r.deviceId = idv.toString();

    const QJsonValue pv = o.value(QStringLiteral("payload"));
    if (!pv.isUndefined() && !pv.isNull()) {
        if (!pv.isObject()) {
            r.error = QStringLiteral("invalid_payload");
            return r;
        }
        r.payload = pv.toObject();
    }

    r.raw = o;
    r.ok = true;
    return r;
}

bool decodeTelemetry(const ParsedMessage &msg, Telemetry *out, QString *error)
{
    auto fail = [error](const QString &e) {
        if (error)
            *error = e;
        return false;
    };
    if (!msg.ok)
        return fail(msg.error.isEmpty() ? QStringLiteral("invalid_message") : msg.error);
    if (msg.msgType != QLatin1String("telemetry"))
        return fail(QStringLiteral("not_telemetry"));

    const QJsonObject &p = msg.payload;
    double voltage = 0, current = 0, power = 0, energy = 0, temp = 0, pf = 0;
    if (!readNumber(p, QStringLiteral("voltage"), &voltage))
        return fail(QStringLiteral("bad_field_voltage"));
    if (!readNumber(p, QStringLiteral("current"), &current))
        return fail(QStringLiteral("bad_field_current"));
    if (!readNumber(p, QStringLiteral("power"), &power))
        return fail(QStringLiteral("bad_field_power"));
    if (!readNumber(p, QStringLiteral("energy_kwh"), &energy))
        return fail(QStringLiteral("bad_field_energy_kwh"));
    if (!readNumber(p, QStringLiteral("temperature"), &temp))
        return fail(QStringLiteral("bad_field_temperature"));
    if (!readNumber(p, QStringLiteral("power_factor"), &pf))
        return fail(QStringLiteral("bad_field_power_factor"));

    if (voltage <= 0.0 || voltage > 300.0)
        return fail(QStringLiteral("range_voltage"));
    if (current < 0.0 || current > 100.0)
        return fail(QStringLiteral("range_current"));
    if (power < 0.0 || power > 20000.0)
        return fail(QStringLiteral("range_power"));
    if (energy < 0.0 || energy > 1.0e9)
        return fail(QStringLiteral("range_energy_kwh"));
    if (temp < -20.0 || temp > 150.0)
        return fail(QStringLiteral("range_temperature"));
    if (pf <= 0.0 || pf > 1.0)
        return fail(QStringLiteral("range_power_factor"));

    Telemetry t;
    t.deviceId = msg.deviceId;
    t.timestamp = msg.timestamp;
    t.seq = msg.seq;
    t.voltage = voltage;
    t.current = current;
    t.power = power;
    t.energyKwh = energy;
    t.temperature = temp;
    t.powerFactor = pf;
    *out = t;
    return true;
}

} // namespace protocol