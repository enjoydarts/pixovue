#include "SmartRotation.hpp"

#include <QDateTime>
#include <QTimeZone>

namespace {
struct Signal {
    int weight = 0;
    QString evidence, reason;
};
QDateTime instant(const QVariant &value)
{
    auto dt = QDateTime::fromString(value.toString(), Qt::ISODate);
    if (dt.timeSpec() == Qt::LocalTime) dt.setTimeZone(QTimeZone("Asia/Tokyo"));
    return dt;
}

Signal evaluate(const QString &id, const QVariantMap &snapshot, QDateTime now)
{
    const auto prefs = snapshot.value("settings").toMap();
    const bool weather = id == "weather" || id == "forecast";
    auto model = snapshot.value(weather ? "weather" : id).toMap();
    if (!weather && model.isEmpty())
        model = snapshot.value("rotationSignals").toMap().value(id).toMap();
    const auto status = model.value("status").toString();
    if (status != "ok" && status != "partial") return {};
    const auto times = weather ? model.value("source").toMap() : model;
    const auto expiry = instant(times.value("expiresAt"));
    const auto fetched = instant(times.value("fetchedAt"));
    if (!expiry.isValid() || expiry <= now || !fetched.isValid() || fetched > now) return {};
    const auto data = model.value("payload").toMap();
    const auto stamp = times.value("observedAt").toString();
    if (weather && prefs.value("smartRain", true).toBool() && fetched.secsTo(now) <= 3600) {
        for (const auto &row : model.value("forecast").toList()) {
            const auto hour = row.toMap();
            const auto date = instant(hour.value("time"));
            if (date.isValid() && date >= now && date <= now.addSecs(3600) &&
                !hour.value("rainChancePercent").isNull() && hour.value("rainChancePercent").toDouble() >= prefs.value("smartRainThreshold", 70).toInt())
                return {55, date.toUTC().toString(Qt::ISODate), "1時間以内の降水確率"};
        }
    }
    if (prefs.value("smartInfra", true).toBool() && (id == "infra" || id == "infra-world") && fetched.secsTo(now) <= 7200) {
        auto incidents = data.value("events").toList();
        for (const auto &value : data.value("services").toList()) {
            auto service = value.toMap();
            if (service.value("eventId").toString().isEmpty() || service.value("quality") == "stale") continue;
            service["id"] = service.value("eventId");
            service["updatedAt"] = service.value("lastSuccess");
            incidents.append(service);
        }
        for (const auto &row : incidents) {
            const auto event = row.toMap();
            const auto updated = instant(event.value("updatedAt"));
            if (event.value("endedAt").toString().isEmpty() &&
                (event.value("severity") == "major_outage" || event.value("severity") == "partial_outage" || event.value("severity") == "degraded") &&
                updated.isValid() && updated <= now && updated.secsTo(now) <= 86400)
                return {80, event.value("id").toString() + updated.toString(Qt::ISODate), "サービス障害"};
        }
    }
    if (id == "transit" && prefs.value("smartTransit", true).toBool()) {
        auto events = data.value("favoriteEvents").toList();
        for (const auto &row : data.value("region").toMap().value("routes").toList())
            events.append(row.toMap().value("event"));
        for (const auto &row : events) {
            const auto event = row.toMap();
            const auto last = instant(event.value("lastFetchedAt"));
            if (event.value("status") == "disruption_reported" && last.isValid() && last <= now &&
                last.secsTo(now) <= 1800 && QStringList{"delay","suspended","cancelled","partial_service"}
                    .contains(event.value("kind").toString()))
                return {75, event.value("id").toString() + last.toString(Qt::ISODate), "地域の鉄道運行"};
        }
        for (const auto &row : data.value("lines").toList()) {
            const auto line = row.toMap();
            if (line.value("local").toBool() &&
                (line.value("status") == "suspended" || line.value("status") == "delayed"))
                return {75, stamp, "地域の鉄道運行"};
        }
    }
    if (id == "space-weather" && prefs.value("smartSpace", true).toBool()) {
        const auto kp = data.value("kp").toMap(), xray = data.value("xray").toMap();
        if (kp.value("kind") == "observed" && kp.value("value").toDouble() >= 5 && fetched.secsTo(now) <= 14400)
            return {45, stamp, "地磁気活動"};
        if (xray.value("flux_w_m2").toDouble() >= 1e-5 && fetched.secsTo(now) <= 3600)
            return {45, stamp, "太陽フレア"};
    }
    if (prefs.value("smartOutdoor", true).toBool() && id == "outdoor-conditions" && data.value("wbgt").toMap().value("observed").toMap()
        .value("value").toDouble() >= prefs.value("smartHeatThreshold", 31).toInt()) return {55, stamp, "暑さ指数の観測"};
    return {};
}
}

QString SmartRotation::next(const QVariantList &rotation, const QString &current, const QVariantMap &snapshot)
{
    return choose(rotation, current, snapshot, timer_.elapsed());
}

QString SmartRotation::choose(const QVariantList &rotation, const QString &current,
                              const QVariantMap &snapshot, qint64 nowMs)
{
    QStringList enabled;
    qint64 cycle = 0;
    const auto settings = snapshot.value("settings").toMap();
    for (const auto &row : rotation) {
        const auto entry = row.toMap();
        const auto id = entry.value("sceneId").toString();
        if (!entry.value("enabled").toBool() || id.isEmpty() || id == "night" ||
            (id == "journey" && !settings.value("journeyConsent").toBool())) continue;
        enabled.append(id);
        cycle += qMax(30, entry.value("seconds").toInt()) * 1000LL;
    }
    if (enabled.isEmpty()) return "clock";
    shown_[current] = nowMs;
    QString result = enabled.at((enabled.indexOf(current) + 1) % enabled.size());
    QString message;
    qint64 oldest = qMax(600000LL, cycle) - 1;
    for (const auto &id : enabled) {
        if (id == current || nowMs - shown_.value(id) <= oldest) continue;
        result = id;
        oldest = nowMs - shown_.value(id);
        message = "巡回間隔を調整";
    }
    const auto clock = snapshot.value("clock").toMap();
    const auto now = instant(clock.value("utc"));
    Signal best;
    const auto cooldown = qBound(1, settings.value("smartCooldownMinutes", 5).toInt(), 60) * 60000;
    const auto limit = qBound(1, settings.value("smartConsecutiveLimit", 2).toInt(), 5);
    auto profile = settings.value("smartProfile", "automatic").toString();
    const auto local = now.toTimeZone(QTimeZone("Asia/Tokyo"));
    if (profile == "automatic" && local.isValid()) {
        const int hour = local.time().hour();
        if (hour >= 20) profile = "evening";
        else if (hour >= 5 && hour < 9) profile = "morning";
        else if (local.date().dayOfWeek() >= 6) profile = "holiday";
        else if (hour >= 9 && hour < 18) profile = "work";
    }
    static const QHash<QString, QStringList> groups{
        {"morning", {"weather","outdoor-conditions","transit","news"}},
        {"work", {"my-infra","cost","markets","indoor"}}, {"travel", {"journey","traffic","fuel-prices"}},
        {"night", {"clock"}}, {"holiday", {"gallery","earth","astronomy","space-weather"}}, {"evening", {"forecast","indoor","astronomy"}}};
    if (message.isEmpty() && streak_ < limit && clock.value("ntpSynced").toBool() && now.isValid()) {
        for (const auto &id : enabled) {
            if (id == current || (id == "forecast" && enabled.contains("weather")) ||
                (priority_.contains(id) && nowMs - priority_[id] < cooldown)) continue;
            auto candidate = evaluate(id, snapshot, now);
            if (candidate.weight == 0 && groups.value(profile).contains(id))
                candidate = {1, profile + QString::number(nowMs / cooldown), "プロファイル"};
            if (candidate.evidence.isEmpty() || candidate.evidence == evidence_.value(id) ||
                candidate.weight <= best.weight) continue;
            result = id;
            best = candidate;
        }
    }
    if (best.weight > 0) {
        ++streak_;
        evidence_[result] = best.evidence;
        priority_[result] = nowMs;
        message = best.reason;
    } else {
        streak_ = 0;
    }
    if (message != reason_) {
        reason_ = message;
        emit reasonChanged();
    }
    shown_[result] = nowMs;
    return result;
}
