#include "tsunami.h"

#include <QJsonArray>
#include <QRegularExpression>

namespace pixovue::disaster {
namespace {

QString rowKey(const QString& id, const QString& area)
{
    return id + '/' + area;
}

bool safeId(const QString& id)
{
    static const QRegularExpression pattern("^[A-Za-z0-9_-]{1,31}$");
    return pattern.match(id).hasMatch();
}

bool validCount(const QJsonObject& data, const QString& key)
{
    return data[key].isDouble() && data[key].toInt(-1) >= 0;
}

} // namespace

void TsunamiState::markGap()
{
    coverage_ = areas_.isEmpty() ? "unknown" : "partial";
}

bool TsunamiState::cancel(const QString& id, const QDateTime& issued)
{
    if (tombstones_.value(id) >= issued)
        return true;
    if (tombstones_.size() >= 512 && !tombstones_.contains(id))
        return false;
    tombstones_[id] = issued;
    conflicting_.remove(id);
    for (auto& row : areas_) {
        if (row["eventId"].toString() != id)
            continue;
        if (utcStamp(row["reportedAt"]) > issued) {
            conflicting_.insert(id);
            row["conflict"] = true;
            continue;
        }
        row["active"] = false;
        row["canceled"] = true;
        row["reportedAt"] = issued.toString(Qt::ISODateWithMs);
        row.remove("conflict");
    }
    return true;
}

bool TsunamiState::merge(QJsonObject row, bool live)
{
    const auto id = row["eventId"].toString();
    const auto issued = utcStamp(row["reportedAt"]);
    if (watermark_.isValid() && issued <= watermark_)
        return false;
    if (tombstones_.contains(id) && !row["canceled"].toBool())
        return false;
    const auto key = rowKey(id, row["code"].toString());
    const auto old = areas_.value(key);
    const auto oldIssued = utcStamp(old["reportedAt"]);
    if (oldIssued > issued)
        return false;
    if (oldIssued == issued) {
        if (old["kindCode"] != row["kindCode"] || old["active"] != row["active"] ||
            old["canceled"] != row["canceled"]) {
            conflicting_.insert(id);
            areas_[key]["conflict"] = true;
        }
        if (!old["live"].toBool() && live && !conflicting_.contains(id)) {
            areas_[key]["live"] = true;
            return true;
        }
        return false;
    }
    if (areas_.size() >= 512 && !areas_.contains(key)) {
        markGap();
        return false;
    }
    if (row["observations"].toArray().isEmpty() && !old["observations"].toArray().isEmpty())
        row["observations"] = old["observations"];
    row["live"] = live || (old["live"].toBool() && old["active"].toBool());
    if (conflicting_.contains(id))
        row["conflict"] = true;
    areas_[key] = row;
    return true;
}

bool TsunamiState::applySnapshot(const QJsonObject& envelope, const QDateTime& now)
{
    const auto invalid = [this] {
        markGap();
        return false;
    };
    const auto expiry = utcStamp(envelope["expiresAt"]);
    const auto fetched = utcStamp(envelope["fetchedAt"]);
    const auto observed = utcStamp(envelope["observedAt"]);
    const auto status = envelope["status"].toString();
    const auto payload = envelope["payload"].toObject();
    const auto snapshot = payload["tsunami"].toObject();
    const auto coverage = snapshot["coverage"].toString();
    const auto current = snapshot["current"].toArray();
    const auto tombstones = snapshot["tombstones"].toArray();
    const auto watermark = utcStamp(snapshot["recoveryWatermark"]);
    const auto successful = utcStamp(snapshot["lastSuccessfulAt"]);
    const auto earthquake = payload["earthquakes"].toObject();
    const QJsonValue quakes = earthquake["events"];
    if (envelope["source"].toString() != "dmdata" || (status != "ok" && status != "partial") ||
        !fetched.isValid() || fetched > now || !expiry.isValid() || expiry <= now ||
        !observed.isValid() || observed > now || fetched >= expiry ||
        (lastSnapshot_.isValid() && fetched < lastSnapshot_) ||
        payload["version"].toInt() != 2 || !snapshot["current"].isArray() ||
        !snapshot["tombstones"].isArray() || current.size() > 128 || tombstones.size() > 32 ||
        !quakes.isArray() || quakes.toArray().size() > 10 ||
        (coverage != "complete" && coverage != "partial" && coverage != "unknown") ||
        !snapshot["truncated"].isBool() || !validCount(snapshot, "total") ||
        !validCount(snapshot, "returned") || !validCount(snapshot, "expectedAreas") ||
        !validCount(snapshot, "decodedAreas") || !validCount(snapshot, "unknownAreas") ||
        !validCount(snapshot, "overflowAreas") || !validCount(snapshot, "conflicts") ||
        !validCount(snapshot, "duplicateAreas") || !validCount(snapshot, "unresolvedConflicts") ||
        snapshot["returned"].toInt() != current.size() + tombstones.size() ||
        (!snapshot["recoveryWatermark"].isNull() && (!watermark.isValid() || watermark > fetched)) ||
        (!snapshot["lastSuccessfulAt"].isNull() && (!successful.isValid() || successful > fetched)))
        return invalid();
    QSet<QString> codes;
    QSet<QString> rowKeys;
    QSet<QString> cancelledEvents;
    auto staged = *this;
    for (const auto& value : tombstones) {
        const auto row = value.toObject();
        const auto id = row["eventId"].toString();
        const auto reported = utcStamp(row["reportedAt"]);
        if (!safeId(id) || !reported.isValid() || reported > fetched || cancelledEvents.contains(id) ||
            row["reportType"].toString() != "VTSE41" || !staged.cancel(id, reported))
            return invalid();
        cancelledEvents.insert(id);
    }
    bool safe = true;
    for (const auto& value : current) {
        auto row = value.toObject();
        const auto id = row["eventId"].toString();
        const auto code = row["code"].toString();
        const auto category = row["kindCode"].toString();
        const auto reported = utcStamp(row["reportedAt"]);
        const auto key = rowKey(id, code);
        if (!safeId(id) || !reported.isValid() || reported > fetched || rowKeys.contains(key) ||
            !row["active"].isBool() || !row["canceled"].isBool() ||
            row["name"].toString().size() > 95 || row["kind"].toString().size() > 95)
            return invalid();
        rowKeys.insert(key);
        codes.insert(code);
        if (!validTsunamiCode(code) || tsunamiSeverity(category) < 0) {
            safe = false;
            continue;
        }
        if ((row["active"].toBool() && (tsunamiSeverity(category) <= 0 || row["canceled"].toBool())) ||
            (!row["active"].toBool() && !row["canceled"].toBool() && tsunamiSeverity(category) > 0))
            return invalid();
        staged.merge(row, false);
    }
    if (snapshot["decodedAreas"].toInt() != codes.size())
        return invalid();
    if (watermark.isValid() && (!staged.watermark_.isValid() || watermark > staged.watermark_)) {
        staged.watermark_ = watermark;
        for (auto it = staged.areas_.begin(); it != staged.areas_.end();) {
            const auto row = it.value();
            if (!row["active"].toBool() && utcStamp(row["reportedAt"]) <= watermark)
                it = staged.areas_.erase(it);
            else
                ++it;
        }
    }
    staged.lastSnapshot_ = fetched;
    if (successful.isValid() && (!staged.lastRecoverySuccess_.isValid() || successful > staged.lastRecoverySuccess_))
        staged.lastRecoverySuccess_ = successful;
    staged.earthquakes_ = quakes.toArray();
    const bool complete = safe && coverage == "complete" && successful.isValid() &&
        !snapshot["truncated"].toBool() && snapshot["expectedAreas"].toInt() == 66 &&
        snapshot["total"] == snapshot["returned"] && snapshot["unknownAreas"].toInt() == 0 &&
        snapshot["overflowAreas"].toInt() == 0 && snapshot["unresolvedConflicts"].toInt() == 0 &&
        staged.conflicting_.isEmpty();
    staged.coverage_ = complete ? "complete" : coverage == "unknown" && staged.areas_.isEmpty()
        ? "unknown" : "partial";
    *this = staged;
    return true;
}

int TsunamiState::applyLive(const Telegram& telegram, const QString& areaCode)
{
    if (telegram.reported <= watermark_)
        return 0;
    if (telegram.partial)
        markGap();
    const auto issued = telegram.reported.toString(Qt::ISODateWithMs);
    if (telegram.cancelled) {
        if (telegram.type == "VTSE41" && !cancel(telegram.id, telegram.reported))
            markGap();
        return 0;
    }
    int sound = 0;
    for (const auto& value : telegram.areas()) {
        auto row = value.toObject();
        const auto code = row["code"].toString();
        const auto key = rowKey(telegram.id, code);
        if (telegram.type != "VTSE41") {
            if (areas_.contains(key) && !row["observations"].toArray().isEmpty() &&
                observations_.value(key) < telegram.reported) {
                areas_[key]["observations"] = row["observations"];
                observations_[key] = telegram.reported;
            }
            continue;
        }
        row["eventId"] = telegram.id;
        row["reportedAt"] = issued;
        row["canceled"] = false;
        const int severity = tsunamiSeverity(row["kindCode"].toString());
        row["active"] = severity > 0;
        const auto old = areas_.value(key);
        if (merge(row, true) && !telegram.partial && !conflicting_.contains(telegram.id) &&
            (severity >= 2 || (severity == 1 && code == areaCode)) &&
            (!old["active"].toBool() || !old["live"].toBool() ||
             severity > tsunamiSeverity(old["kindCode"].toString())))
            sound = std::max(sound, severity);
    }
    if (!conflicting_.isEmpty())
        markGap();
    return sound;
}

QJsonObject TsunamiState::recoveryState() const
{
    QJsonArray areas;
    QJsonArray tombstones;
    const auto retention = QDateTime::currentDateTimeUtc().addDays(-7);
    for (const auto& row : areas_)
        if (row["active"].toBool() || utcStamp(row["reportedAt"]) > retention)
            areas.append(row);
    for (auto marker = tombstones_.cbegin(); marker != tombstones_.cend(); ++marker)
        if (!watermark_.isValid() || marker.value() > watermark_)
            tombstones.append(QJsonObject{{"id", marker.key()}, {"at", marker.value().toString(Qt::ISODateWithMs)}});
    return {{"version", 1}, {"areas", areas}, {"tombstones", tombstones},
        {"watermark", watermark_.isValid() ? QJsonValue(watermark_.toString(Qt::ISODateWithMs)) : QJsonValue::Null}};
}

bool TsunamiState::restoreRecovery(const QJsonObject& recovery)
{
    if (recovery.isEmpty())
        return true;
    const auto areas = recovery["areas"];
    const auto tombstones = recovery["tombstones"];
    const auto watermark = utcStamp(recovery["watermark"]);
    const auto now = QDateTime::currentDateTimeUtc();
    if (recovery["version"].toInt() != 1 || !areas.isArray() || !tombstones.isArray() ||
        areas.toArray().size() > 512 || tombstones.toArray().size() > 512 ||
        (!recovery["watermark"].isNull() && (!watermark.isValid() || watermark > now)))
        return false;
    TsunamiState staged;
    for (const auto& value : areas.toArray()) {
        auto row = value.toObject();
        const auto id = row["eventId"].toString();
        const auto code = row["code"].toString();
        const auto issued = utcStamp(row["reportedAt"]);
        const auto key = rowKey(id, code);
        if (!safeId(id) || !validTsunamiCode(code) || !issued.isValid() || issued > now ||
            tsunamiSeverity(row["kindCode"].toString()) < 0 || !row["active"].isBool() ||
            !row["canceled"].isBool() || staged.areas_.contains(key))
            return false;
        row["live"] = false;
        if (row["conflict"].toBool())
            staged.conflicting_.insert(id);
        staged.areas_[key] = row;
    }
    for (const auto& value : tombstones.toArray()) {
        const auto row = value.toObject();
        const auto id = row["id"].toString();
        const auto issued = utcStamp(row["at"]);
        if (!safeId(id) || !issued.isValid() || issued > now || staged.tombstones_.contains(id) ||
            !staged.cancel(id, issued))
            return false;
    }
    staged.watermark_ = watermark;
    staged.markGap();
    *this = staged;
    return true;
}

QJsonObject TsunamiState::state() const
{
    QJsonArray rows;
    for (const auto& row : areas_)
        if (row["active"].toBool())
            rows.append(row);
    return {{"coverage", coverage_}, {"current", rows}, {"earthquakes", earthquakes_},
            {"lastSuccessfulAt", lastRecoverySuccess_.isValid() ? QJsonValue(lastRecoverySuccess_.toString(Qt::ISODateWithMs))
                                                               : QJsonValue(QJsonValue::Null)}};
}

} // namespace pixovue::disaster
