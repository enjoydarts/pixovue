#include "SceneContracts.hpp"

#include <QHash>
#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>
#include <QTimeZone>
#include <QUrl>

#include <cmath>

namespace pixovue::linuxapp {
namespace {

const QStringList themes = {
    "mixed", "fine-art", "time-travel", "historical-atlas", "natural-history", "vintage-design", "japanese-heritage",
};
const QRegularExpression digest("^[a-f0-9]{64}$");
const QRegularExpression slug("^[a-z0-9-]{1,40}$");
const QRegularExpression uuid("^[a-f0-9]{8}(?:-[a-f0-9]{4}){3}-[a-f0-9]{12}$");

bool number(QJsonValue value, double minimum, double maximum)
{
    const double scalar = value.toDouble();
    return value.isDouble() && std::isfinite(scalar) && scalar >= minimum && scalar <= maximum;
}

bool wholeNumber(QJsonValue value, int minimum, int maximum)
{
    return number(value, minimum, maximum) && std::floor(value.toDouble()) == value.toDouble();
}

QString text(QJsonValue value, qsizetype maximum)
{
    if (!value.isString())
        return {};
    auto data = value.toString().simplified();
    if (data.size() > maximum || data.contains(QChar::Null))
        return {};
    return data;
}

QDateTime wireTime(QJsonValue value)
{
    const auto date = QDateTime::fromString(value.toString(), Qt::ISODate);
    return date.isValid() && date.timeSpec() != Qt::LocalTime ? date.toUTC() : QDateTime{};
}

QString timestamp(const QDateTime& value)
{
    return value.toUTC().toString(Qt::ISODate);
}

bool validProviderSelection(const QStringList& providers)
{
    QSet<QString> seen;
    for (const auto& provider : providers) {
        if (!galleryProviders().contains(provider) || seen.contains(provider))
            return false;
        seen.insert(provider);
    }
    return true;
}

QJsonObject metadata(const QJsonObject& envelope, const QDateTime& now, QString source)
{
    const QString status = envelope["status"].toString();
    const auto expires = wireTime(envelope["expiresAt"]);
    const auto fetched = wireTime(envelope["fetchedAt"]);
    const auto observed = wireTime(envelope["observedAt"]);
    const bool available = status == "ok" || status == "partial" || status == "stale";
    if (!now.isValid() || envelope["source"] != source || !fetched.isValid() ||
        !expires.isValid() || fetched > now || (observed.isValid() && observed > fetched) ||
        (!available && status != "unavailable") || (available && !envelope["payload"].isObject()) ||
        (!available && !envelope["payload"].isNull()))
        return {{"status", "invalid"}};
    return {
        {"status", expires > now ? status : QString("expired")}, {"source", source},
        {"fetchedAt", timestamp(fetched)}, {"expiresAt", timestamp(expires)},
        {"observedAt", observed.isValid() ? QJsonValue(timestamp(observed)) : QJsonValue(QJsonValue::Null)},
    };
}

bool hasPayload(const QJsonObject& model)
{
    const auto status = model["status"].toString();
    return status == "ok" || status == "partial" || status == "stale";
}

QJsonObject galleryWork(const QJsonObject& art, const QStringList& providers, bool allowWikimedia)
{
    const auto id = art["id"].toString();
    const auto provider = art["provider"].toString();
    const auto title = text(art["title"], 232);
    const auto titleJa = text(art["titleJa"], 232);
    const auto image = art["image"].toObject();
    const auto imageId = image["id"].toString();
    const auto source = QUrl(art["sourceUrl"].toString(), QUrl::StrictMode);
    const auto rights = art["rights"].toObject();
    if (!digest.match(id).hasMatch() || (title.isEmpty() && titleJa.isEmpty()) ||
        (!providers.contains(provider) && !(allowWikimedia && provider == "wikimedia")) ||
        !source.isValid() || source.scheme() != "https" || source.host().isEmpty() ||
        !source.userInfo().isEmpty() || !digest.match(imageId).hasMatch() ||
        !wholeNumber(image["width"], 64, 1280) || !wholeNumber(image["height"], 64, 800))
        return {};
    QJsonObject result{
        {"id", id}, {"provider", provider}, {"title", titleJa.isEmpty() ? title : titleJa},
        {"sourceUrl", source.toString(QUrl::FullyEncoded)},
        {"imagePath", "/v1/pixovue/gallery/assets/" + imageId + ".jpg"},
        {"width", image["width"]}, {"height", image["height"]}, {"descriptionAi", art["descriptionAi"] == true},
        {"rights", QJsonObject{{"identifier", text(rights["identifier"], 128)},
                               {"attribution", text(rights["attribution"], 512)},
                               {"url", text(rights["url"], 512)}}},
    };
    for (auto key : {"creator", "description"}) {
        const QString field = QString::fromLatin1(key);
        const auto translated = text(art[field + "Ja"], 512);
        result[field] = translated.isEmpty() ? text(art[field], 512) : translated;
    }
    for (auto key : {"creationDate", "institution", "country", "category"})
        result[key] = text(art[key], 192);
    return result;
}

QJsonArray routeSegments(QJsonValue input, bool& valid)
{
    const auto points = input.toArray();
    valid = (input.isArray() || input.isUndefined() || input.isNull()) && points.size() <= 128;
    QJsonArray segments;
    QJsonArray segment;
    for (const auto& value : points) {
        if (value.isNull() && !segment.isEmpty()) {
            segments.append(segment);
            segment = {};
            continue;
        }
        const auto point = value.toObject();
        if (!number(point["x"], 0, 1000) || !number(point["y"], 0, 1000)) {
            valid = false;
            return {};
        }
        segment.append(QJsonObject{{"x", point["x"]}, {"y", point["y"]}});
    }
    if (!points.isEmpty() && segment.isEmpty())
        valid = false;
    if (!valid)
        return {};
    if (!segment.isEmpty())
        segments.append(segment);
    return segments;
}

} // namespace

WorkerScene workerScene(const QString& sceneId, const QDateTime& now)
{
    constexpr qint64 minute = 60'000;
    constexpr qint64 hour = 60 * minute;
    static const WorkerScene routes[] = {
        {"indoor", "/v1/pixovue/scenes/indoor", {}, 5 * minute, true},
        {"news", "/v1/pixovue/scenes/news?paged=1", {}, 15 * minute, true},
        {"markets", "/v1/board", {}, 5 * minute},
        {"astronomy", "/v1/pixovue/scenes/astronomy", {}, 15 * minute},
        {"earth", "/v1/pixovue/scenes/earth", {}, 30 * minute},
        {"air-quality", "/v1/pixovue/scenes/air_quality", {}, 30 * minute},
        {"space-weather", "/v1/pixovue/scenes/space_weather", {}, 5 * minute},
        {"space-weather-alert", "/v1/pixovue/space-weather/alerts", {}, 5 * minute},
        {"outdoor-conditions", "/v2/pixovue/scenes/outdoor_conditions", "/v1/pixovue/scenes/outdoor_conditions", 30 * minute},
        {"traffic", "/v2/pixovue/traffic/nearby", "/v1/pixovue/traffic/nearby", hour, true},
        {"transit", "/v1/pixovue/scenes/transit", {}, 15 * minute},
        {"fuel-prices", "/v1/pixovue/scenes/fuel_prices", {}, 10 * minute},
        {"cost-of-living", "/v1/pixovue/scenes/cost_of_living", {}, 24 * hour},
        {"cost", "/v2/pixovue/scenes/cost", {}, 5 * minute, true},
        {"my-infra", "/v2/pixovue/scenes/my_infra", {}, 5 * minute, true},
        {"infra", "/v1/pixovue/infra/summary", {}, minute},
        {"infra-world", "/v1/pixovue/infra/world", {}, minute},
        {"infra-regions", "/v1/pixovue/infra/regions?service=aws", {}, minute},
        {"internet-health", "/v1/pixovue/internet-health", {}, 15 * minute},
        {"internet-health-world", "/v1/pixovue/internet-health/world", {}, 15 * minute},
        {"journey-elevation", "/v2/pixovue/scenes/journey_elevation", {}, 5 * minute, true},
        {"weather-alert", "/v1/pixovue/weather-alerts", {}, 5 * minute, true},
        {"typhoon", "/v1/pixovue/typhoons", {}, 15 * minute},
        {"quake-history", "/v1/pixovue/seismic-history?kind=earthquake&days=1", {}, 15 * minute, true},
        {"tsunami-history", "/v1/pixovue/seismic-history?kind=tsunami&days=1", {}, 15 * minute, true},
    };
    static const QHash<QString, QString> aliases = {
        {"clock_markets", "markets"}, {"clock_indoor", "indoor"}, {"outdoor", "outdoor-conditions"},
        {"satellite", "earth"}, {"day-night", "astronomy"}, {"sky", "astronomy"},
        {"space", "space-weather"}, {"typhoon-map", "typhoon"}, {"forecast", "weather"},
        {"eew-history", "quake-history"}, {"earthquake-history", "quake-history"},
        {"quake", "quake-history"}, {"tsunami", "tsunami-history"},
        {"weather-warning", "weather-alert"}, {"weather-map", "weather-alert"}, {"infra-aws", "infra-regions"},
        {"infra-aws-detail-page2", "infra-regions"},
    };
    static const QRegularExpression infraEvent("^infra-event:([A-Za-z0-9:_-]{1,190})(?:~([A-Za-z0-9_-]{1,192}))?$");
    const auto event = infraEvent.match(sceneId);
    if (event.hasMatch()) {
        QString path = "/v1/pixovue/infra/events/" + event.captured(1);
        if (!event.captured(2).isEmpty())
            path += "?cursor=" + event.captured(2);
        return {"infra-event", path, {}, minute, false, true};
    }
    static const QRegularExpression newsPart(
        "^news-part:([0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12}):(0|[1-9][0-9]{0,9}):([a-f0-9]{64})$");
    const auto part = newsPart.match(sceneId);
    if (part.hasMatch() && part.captured(2).toULongLong() <= 0xffffffffu) {
        return {"news", "/v1/pixovue/scenes/news?paged=1&id=" + part.captured(1) +
                "&part=" + part.captured(2) + "&revision=" + part.captured(3), {}, 15 * minute, true, true};
    }
    static const QRegularExpression elevationDate("^journey-elevation:([0-9]{4}-[0-9]{2}-[0-9]{2})$");
    const auto elevation = elevationDate.match(sceneId);
    if (elevation.hasMatch()) {
        const auto date = QDate::fromString(elevation.captured(1), Qt::ISODate);
        const auto today = now.toTimeZone(QTimeZone("Asia/Tokyo")).date();
        if (date.isValid() && date <= today && date >= today.addDays(-6))
            return {"journey-elevation", "/v2/pixovue/scenes/journey_elevation?date=" + elevation.captured(1),
                    {}, 5 * minute, true, true};
        return {};
    }
    auto key = aliases.value(sceneId, sceneId);
    if (key.startsWith("space-weather-") && key != "space-weather-alert" && key != "space-weather-alert-detail")
        key = "space-weather";
    if (key.endsWith("-detail"))
        key.chop(7);
    key = aliases.value(key, key);
    for (const auto& route : routes)
        if (route.key == key)
            return route;
    return {};
}

QJsonObject normalizeWorkerScene(const WorkerScene& scene, const QJsonObject& response, const QDateTime& now)
{
    const QJsonObject invalid{{"status", "invalid"}};
    auto envelope = response;
    if (scene.key == "traffic") {
        const auto fetched = wireTime(response["fetched_at"]);
        const auto until = wireTime(response["display_until"]);
        const auto status = response["status"].toString();
        const auto items = response["items"].toArray();
        const auto roads = response["roads"].toArray();
        if (response["source"] != "tomtom" || response["mode"] != "live" ||
            (status != "ok" && status != "partial") || !(response["version"] == 1 || response["version"] == 2) ||
            !response["items"].isArray() || items.size() > 32 || roads.size() > 32 ||
            !fetched.isValid() || !until.isValid() || fetched.secsTo(until) > 30 * 60 || until <= fetched)
            return invalid;
        QJsonArray roadDetails;
        for (const auto& value : roads) {
            auto road = value.toObject();
            QJsonArray ids;
            const auto mask = road["item_mask"].toInteger(-1);
            if (mask >= 0 && mask <= 0xffffffffLL) {
                for (qsizetype index = 0; index < items.size(); ++index) {
                    const auto id = items[index].toObject()["id"].toString();
                    if (!id.isEmpty() && (static_cast<quint64>(mask) & (quint64{1} << index)))
                        ids.append(id);
                }
            }
            road["itemIds"] = ids;
            roadDetails.append(road);
        }
        auto payload = response;
        if (response["roads"].isArray())
            payload["roads"] = roadDetails;
        envelope = {{"status", status}, {"source", "tomtom"}, {"fetchedAt", response["fetched_at"]},
                    {"observedAt", response["fetched_at"]}, {"expiresAt", response["display_until"]},
                    {"payload", payload}};
    } else if (scene.key == "markets") {
        const auto at = wireTime(response["generated_at"]);
        const auto poll = response.value("poll_s");
        const auto quotes = response["quotes"].toArray();
        if (response["version"] != 1 || response["mode"] != "live" || !response["quotes"].isArray() ||
            quotes.isEmpty() || quotes.size() > 10 || !at.isValid() ||
            (poll != 30 && poll != 60 && poll != 300))
            return invalid;
        // The device keeps the existing five-minute minimum request interval.
        // Market generation time and each quote's as_of / quality stay intact.
        envelope = {{"status", "ok"}, {"source", "miruba"}, {"fetchedAt", timestamp(at)}, {"observedAt", timestamp(at)},
                    {"expiresAt", timestamp(at.addSecs(600))}, {"payload", response}};
    } else if (scene.key == "internet-health-world") {
        if (response["schemaVersion"] != 2 || !response["countries"].isArray() ||
            !number(response["fetchedAt"], 1, now.toSecsSinceEpoch()))
            return invalid;
        const auto at = QDateTime::fromSecsSinceEpoch(response["fetchedAt"].toInteger(), QTimeZone::utc());
        envelope = {{"status", "ok"}, {"source", response["sourceLabel"]}, {"fetchedAt", timestamp(at)},
                    {"observedAt", timestamp(at)}, {"expiresAt", timestamp(at.addSecs(7200))}, {"payload", response}};
    } else if (scene.key == "space-weather-alert") {
        const auto coverage = response["coverage"].toString();
        if (response["schemaVersion"] != 1 || !response["active"].isArray() || !response["recent"].isArray() ||
            !response["sourceHealth"].isArray() || !response["synthetic"].isBool() ||
            !number(response["snapshotAt"], 1, now.toSecsSinceEpoch()))
            return invalid;
        if (coverage == "disabled")
            return {{"status", "unavailable"}, {"source", "noaa-swpc"}, {"reasonCode", "disabled"}};
        const auto at = QDateTime::fromSecsSinceEpoch(response["snapshotAt"].toInteger(), QTimeZone::utc());
        const auto expiry = at.addSecs(300);
        const auto state = coverage == "fresh" ? "ok" : coverage == "partial" ? "partial" : "unavailable";
        // The timestamp and coverage are from the source snapshot, never from a 304.
        return {{"status", expiry > now ? state : "expired"}, {"source", "noaa-swpc"},
                {"fetchedAt", timestamp(at)}, {"expiresAt", timestamp(expiry)},
                {"payload", expiry > now ? QJsonValue(response) : QJsonValue(QJsonValue::Null)}};
    } else if (scene.key == "journey-elevation") {
        return normalizeJourneyElevation(envelope, now);
    }
    if (scene.key == "weather-alert" || scene.key == "typhoon" ||
        scene.key == "quake-history" || scene.key == "tsunami-history") {
        const bool history = scene.key == "quake-history" || scene.key == "tsunami-history";
        if (response["source"] != (history ? "dmdata" : "jma"))
            return invalid;
        const auto payload = response["payload"].toObject();
        if (!payload.isEmpty()) {
            const auto coverage = payload["coverage"].toString();
            if (payload["version"] != 1 || (coverage != "complete" && coverage != "partial" &&
                                             !(history && coverage == "unknown")))
                return invalid;
            if (scene.key == "weather-alert") {
                const auto alerts = payload["alerts"].toArray();
                const auto area = payload["area"].toObject();
                static const QRegularExpression areaCode("^[0-9]{7}$");
                if (!payload["alerts"].isArray() || alerts.size() > 32 ||
                    !wholeNumber(payload["totalActive"], static_cast<int>(alerts.size()), 256) ||
                    !areaCode.match(area["code"].toString()).hasMatch() || text(area["name"], 160).isEmpty())
                    return invalid;
                for (const auto& value : alerts) {
                    const auto alert = value.toObject();
                    if (alert["targetCode"] != area["code"] || text(alert["targetName"], 160).isEmpty() ||
                        text(alert["name"], 160).isEmpty() ||
                        (!alert["issuedAt"].isNull() && !wireTime(alert["issuedAt"]).isValid()))
                        return invalid;
                }
            } else if (scene.key == "typhoon") {
                const auto storms = payload["storms"].toArray();
                if (!payload["storms"].isArray() || !wholeNumber(payload["activeCount"], static_cast<int>(storms.size()), 16) ||
                    !wireTime(payload["checkedAt"]).isValid())
                    return invalid;
                for (const auto& value : storms) {
                    const auto storm = value.toObject();
                    const auto points = storm["points"].toArray();
                    if (!wireTime(storm["reportedAt"]).isValid() || points.isEmpty() || points.size() > 16)
                        return invalid;
                }
            } else if (history) {
                const bool tsunami = scene.key == "tsunami-history";
                const auto items = payload["items"].toArray();
                if (payload["kind"] != (tsunami ? "tsunami" : "earthquake") || !payload["items"].isArray() ||
                    items.size() > (tsunami ? 10 : 20) || !wireTime(payload["asOf"]).isValid())
                    return invalid;
            }
        } else if (response["status"] != "unavailable") {
            return invalid;
        }
    }
    if (scene.key == "infra-event" && response["payload"].isObject()) {
        const auto payload = response["payload"].toObject();
        const auto expected = QUrl(scene.path).path().section('/', -1);
        if (response["source"] != "infra" || payload["version"] != 1 ||
            payload["event"].toObject()["id"] != expected || !payload["updates"].isArray() ||
            payload["updates"].toArray().size() > 3)
            return invalid;
    }
    if (scene.key == "news" && (response["status"] == "ok" || response["status"] == "partial" ||
                                response["status"] == "stale")) {
        const auto payload = response["payload"].toObject();
        const auto items = payload["items"].toArray();
        const QUrlQuery query{QUrl(scene.path)};
        if (response["source"] != "sifto" || !payload["items"].isArray() || items.size() > 10 ||
            (scene.selectionOnly && items.size() != 1))
            return invalid;
        for (const auto& value : items) {
            const auto item = value.toObject();
            const auto summary = item["summary"].toString();
            const auto chars = summary.toUcs4().size();
            const bool paged = item.contains("part") || item.contains("parts") || item.contains("revision");
            const auto part = item["part"].toInteger(-1);
            const auto parts = item["parts"].toInteger(0);
            const auto id = item["id"].toString();
            const auto revision = item["revision"].toString();
            if (id.isEmpty() || !wireTime(item["ingestedAt"]).isValid() || chars < 1 || chars > 2048 ||
                summary.toUtf8().size() > 8192 || (scene.selectionOnly && !paged))
                return invalid;
            if (!paged)
                continue;
            if (!uuid.match(id).hasMatch() || !digest.match(revision).hasMatch() ||
                part < 0 || parts <= part || parts > 0xffffffffLL ||
                (part < parts - 1 && chars != 2048))
                return invalid;
            if (scene.selectionOnly) {
                if (id != query.queryItemValue("id") || QString::number(part) != query.queryItemValue("part") ||
                    revision != query.queryItemValue("revision"))
                    return invalid;
            } else if (part != 0) {
                return invalid;
            }
        }
    }
    if (scene.key == "indoor" && response["payload"].isObject()) {
        auto payload = response["payload"].toObject();
        const auto history = payload["history"].toArray();
        if (response["source"] != "vistink" || history.size() > 24 ||
            (payload.contains("history") && !payload["history"].isArray()))
            return invalid;
        const auto observed = wireTime(response["observedAt"]);
        const auto validateReading = [](QJsonValue value, double min, double max) {
            return number(value, min, max) || value.isNull();
        };
        if (!observed.isValid() || !validateReading(payload["temperatureC"], -45, 80) ||
            !validateReading(payload["humidityPct"], 0, 100))
            return invalid;
        QDateTime previous;
        QJsonArray points;
        for (const auto& value : history) {
            auto point = value.toObject();
            const auto at = wireTime(point["at"]);
            if (!at.isValid() || (previous.isValid() && previous >= at) || at > observed ||
                at.secsTo(now) > 6 * 60 * 60 || !validateReading(point["temperatureC"], -45, 80))
                return invalid;
            point["breakBefore"] = !previous.isValid() || previous.secsTo(at) > 3600;
            points.append(point);
            previous = at;
        }
        if (!previous.isValid() || previous < observed) {
            if (points.size() == 24)
                points.removeFirst();
            points.append(QJsonObject{{"at", timestamp(observed)}, {"temperatureC", payload["temperatureC"]},
                                      {"breakBefore", !previous.isValid() || previous.secsTo(observed) > 3600}});
        }
        payload["history"] = points;
        envelope["payload"] = payload;
    }
    const auto source = text(envelope["source"], 160);
    if (source.isEmpty())
        return invalid;
    auto model = metadata(envelope, now, source);
    if (model["status"] == "invalid")
        return invalid;
    if (hasPayload(model)) {
        model["payload"] = envelope["payload"];
        if (scene.key == "space-weather" && envelope["nictReport"].isObject())
            model["nictReport"] = envelope["nictReport"];
    }
    const auto reason = text(envelope["reason"], 96);
    if (!reason.isEmpty())
        model["reasonCode"] = reason;
    return model;
}

QString marketFavoriteTicker(const QString& sceneId)
{
    static const QRegularExpression favorite("^market-favorite:([A-Z0-9][A-Z0-9._-]{0,31}\\.[A-Z0-9]{2,8})$");
    return favorite.match(sceneId).captured(1);
}

bool normalizeMarketFavorites(const QJsonObject& response, const QDateTime& now, QJsonArray& result)
{
    const auto values = response["items"].toArray();
    if (!response["items"].isArray() || values.size() > 32)
        return false;
    static const QRegularExpression tickerPattern("^[A-Z0-9._^\\-]{1,31}$");
    static const QStringList kinds{"daily", "delayed", "missing"};
    static const QStringList qualities{"ok", "stale", "missing"};
    QSet<QString> seen;
    QJsonArray normalized;
    for (const auto& value : values) {
        const auto row = value.toObject();
        const auto ticker = row["ticker"].toString();
        const auto name = text(row["name"], 120);
        const auto price = row.value("price_e4");
        const auto change = row.value("change_bp");
        const auto at = wireTime(row["as_of"]);
        if (name.isEmpty() || !tickerPattern.match(ticker).hasMatch() || seen.contains(ticker) ||
            (!price.isNull() && (!number(price, 1, 999999999999.0) || price.toInteger(-1) < 0)) ||
            (!change.isNull() && (change.toInteger(2147483648LL) < -2147483648LL ||
                                  change.toInteger(2147483648LL) > 2147483647LL)) ||
            (!row["as_of"].isNull() && (!at.isValid() || at > now)) ||
            (!row["day"].isNull() && !QDate::fromString(row["day"].toString(), Qt::ISODate).isValid()) ||
            !kinds.contains(row["kind"].toString()) || !qualities.contains(row["quality"].toString()))
            return false;
        seen.insert(ticker);
        normalized.append(QJsonObject{{"ticker", ticker}, {"name", name}, {"price_e4", price}, {"change_bp", change},
            {"as_of", row["as_of"]}, {"day", row["day"]}, {"kind", row["kind"]}, {"quality", row["quality"]},
            {"chartAvailable", !marketFavoriteTicker("market-favorite:" + ticker).isEmpty()}});
    }
    result = normalized;
    return true;
}

QJsonObject normalizeMarketFavoriteQuote(const QJsonObject& response, const QString& ticker, const QDateTime& now)
{
    const auto quote = response["quote"].toObject();
    const auto fetched = wireTime(quote["fetched_at"]);
    const auto asOf = wireTime(quote["as_of"]);
    const auto day = QDate::fromString(quote["day"].toString(), Qt::ISODate);
    const auto series = quote["series"].toArray();
    if (response["ticker"] != ticker || quote["id"] != ticker || !day.isValid() || !fetched.isValid() ||
        fetched > now || (asOf.isValid() && asOf > now) || !quote["series"].isArray() || series.size() > 120 ||
        (quote["source"] != "eodhd" && quote["source"] != "jquants"))
        return {};
    QDate previous;
    for (const auto& value : series) {
        const auto point = value.toObject();
        const auto date = QDate::fromString(point["d"].toString(), Qt::ISODate);
        const auto price = point.value("c");
        if (!date.isValid() || date > day || (previous.isValid() && date <= previous) ||
            !number(price, 1, 999999999999.0) || price.toInteger(-1) < 0)
            return {};
        previous = date;
    }
    return {{"ticker", ticker}, {"day", quote["day"]}, {"series", series}, {"fetched_at", quote["fetched_at"]}};
}

QJsonObject indoorComparison(const QJsonObject& indoor, const QJsonObject& weather,
                             const QJsonObject& settings, const QDateTime& now)
{
    auto result = QJsonObject{{"status", "unconfirmed"}, {"deltaC", QJsonValue(QJsonValue::Null)},
                              {"outsideC", QJsonValue(QJsonValue::Null)}};
    if (settings["indoorSensorConfirmed"] != true)
        return result;
    const auto location = weather["location"].toObject();
    const auto pinned = settings["indoorSiteId"].toString();
    const auto site = location["siteId"].toString();
    const bool legacy = weather["wireVersion"] == 1;
    if ((!pinned.isEmpty() && site != pinned) ||
        (pinned.isEmpty() && (!legacy || location["label"].toString().isEmpty()))) {
        result["status"] = "site_changed";
        return result;
    }
    const auto indoorAt = wireTime(indoor["observedAt"]);
    const auto modelAt = wireTime(weather["source"].toObject()["observedAt"]);
    const auto fixAt = wireTime(location["observedAt"]);
    const auto indoorUntil = wireTime(indoor["expiresAt"]);
    const auto modelUntil = wireTime(weather["expiresAt"]);
    const auto current = [](const auto& value) { return value["status"] == "ok" || value["status"] == "partial"; };
    if (!current(indoor) || !current(weather) || !indoorAt.isValid() || !modelAt.isValid() ||
        !fixAt.isValid() || !indoorUntil.isValid() || !modelUntil.isValid() || now >= indoorUntil ||
        now >= modelUntil || indoorAt > now || modelAt > now || fixAt > now || indoorAt.secsTo(now) >= 900 ||
        modelAt.secsTo(now) > 3600 || fixAt.secsTo(now) > 1800 || std::abs(indoorAt.secsTo(modelAt)) > 1800) {
        result["status"] = "unavailable";
        return result;
    }
    const auto indoors = indoor["payload"].toObject().value("temperatureC");
    const auto outdoors = weather["current"].toObject().value("temperatureC");
    if (!number(indoors, -45, 80) || !wholeNumber(outdoors, -100, 100)) {
        result["status"] = "unavailable";
        return result;
    }
    return {{"status", "ok"}, {"deltaC", indoors.toDouble() - outdoors.toDouble()}, {"outsideC", outdoors},
            {"outsideObservedAt", timestamp(modelAt)}, {"indoorObservedAt", timestamp(indoorAt)}};
}

const QStringList& galleryProviders()
{
    static const QStringList providers = {
        "europeana", "aic", "met", "cleveland", "smithsonian", "japan-search", "ndl", "rijksmuseum",
    };
    return providers;
}

QString galleryPath(QString theme, const QStringList& providers, QString exhibition,
                    QString artwork, bool translate, bool ai)
{
    if (!themes.contains(theme) || !validProviderSelection(providers) ||
        (!exhibition.isEmpty() && !slug.match(exhibition).hasMatch()) ||
        (!artwork.isEmpty() && !digest.match(artwork).hasMatch()) ||
        (!artwork.isEmpty() && !exhibition.isEmpty()))
        return {};
    const auto effectiveProviders = exhibition == "masterpieces" ? galleryProviders() : providers;
    if (exhibition == "masterpieces")
        theme = "fine-art";
    const bool all = effectiveProviders.isEmpty() || effectiveProviders.size() == galleryProviders().size();
    const bool commons = all && (exhibition == "masterpieces" || !artwork.isEmpty());
    QUrlQuery query;
    query.addQueryItem("theme", theme);
    query.addQueryItem("caps", "masterpieces-v1");
    query.addQueryItem("translate", translate ? "1" : "0");
    query.addQueryItem("ai", ai ? "1" : "0");
    if (!exhibition.isEmpty())
        query.addQueryItem("exhibition", exhibition);
    if (!artwork.isEmpty()) {
        query.addQueryItem("artwork", artwork);
        query.addQueryItem("detail", "1");
    }
    if (commons)
        query.addQueryItem("wikimedia", "1");
    if (commons || !effectiveProviders.isEmpty())
        query.addQueryItem("providers", (effectiveProviders.isEmpty() ? galleryProviders() : effectiveProviders).join(','));
    return "/v2/pixovue/scenes/gallery?" + query.toString(QUrl::FullyEncoded);
}

QJsonObject normalizeGallery(const QJsonObject& envelope, const QDateTime& now,
                             const QStringList& providers, bool allowWikimedia)
{
    auto result = metadata(envelope, now, "gallery");
    if (!hasPayload(result) || result["status"] == "stale")
        return result;
    if (!validProviderSelection(providers))
        return {{"status", "invalid"}};
    const auto allowed = providers.isEmpty() ? galleryProviders() : providers;
    const auto payload = envelope["payload"].toObject();
    const auto artworks = payload["artworks"].toArray();
    const auto exhibitions = payload["exhibitions"].toArray();
    if (!payload["artworks"].isArray() || artworks.size() > 6 || exhibitions.size() > 9)
        return {{"status", "invalid"}};
    QJsonArray works;
    QSet<QString> seenWorks, seenImages;
    for (const auto& item : artworks) {
        const auto model = galleryWork(item.toObject(), allowed,
                                       allowWikimedia && allowed.size() == galleryProviders().size());
        const auto id = model["id"].toString();
        const auto image = model["imagePath"].toString();
        if (model.isEmpty() || seenWorks.contains(id) || seenImages.contains(image))
            continue;
        seenWorks.insert(id);
        seenImages.insert(image);
        works.append(model);
    }
    QJsonArray shows;
    QSet<QString> seenShows;
    for (const auto& item : exhibitions) {
        const auto show = item.toObject();
        const auto id = show["id"].toString();
        const auto title = text(show["title"], 192);
        if (!slug.match(id).hasMatch() || title.isEmpty() || seenShows.contains(id))
            continue;
        seenShows.insert(id);
        shows.append(QJsonObject{{"id", id}, {"title", title}});
    }
    result["artworks"] = works;
    result["exhibitions"] = shows;
    if (works.size() == 1) {
        result["descriptionLong"] = text(payload["descriptionLong"], 2000);
        result["descriptionLongAi"] = payload["descriptionLongAi"] == true;
    }
    if (works.size() != artworks.size())
        result["status"] = works.isEmpty() ? "unavailable" : "partial";
    return result;
}

QJsonObject normalizeJourney(const QJsonObject& envelope, const QDateTime& now)
{
    auto result = metadata(envelope, now, "geologkit");
    if (!hasPayload(result))
        return result;
    const auto payload = envelope["payload"].toObject();
    const auto today = now.toTimeZone(QTimeZone("Asia/Tokyo")).date().toString(Qt::ISODate);
    if (payload["version"] != 2 || payload["date"] != today || !number(payload["distanceKm"], 0, 1000))
        return {{"status", "invalid"}};
    const auto consent = payload["locationConsent"].toString();
    if (consent != "granted" && consent != "not_granted" && consent != "unavailable")
        return {{"status", "invalid"}};
    const auto extras = payload["extras"].toObject();
    result["date"] = today;
    result["distanceKm"] = extras["distanceStatus"] == "no_fix" || extras["distanceStatus"] == "unknown"
        ? QJsonValue(QJsonValue::Null) : payload["distanceKm"];
    result["distanceStatus"] = extras["distanceStatus"];
    result["locationConsent"] = consent;
    for (auto key : {"movingSeconds", "stoppedSeconds", "averageSpeedMps", "maxSpeedMps", "validPoints"})
        result[key] = number(extras[key], 0, 1e7) ? extras[key] : QJsonValue(QJsonValue::Null);
    if (extras["days"].isArray())
        result["history"] = extras["days"];
    if (consent != "granted")
        return result;
    if (extras["logger"].isObject())
        result["logger"] = extras["logger"];
    const auto routeStatus = payload["routeStatus"].toString();
    if (routeStatus != "available" && routeStatus != "insufficient" && routeStatus != "unavailable" &&
        !routeStatus.isEmpty())
        return {{"status", "invalid"}};
    bool valid = true;
    const auto segments = routeSegments(payload["points"], valid);
    result["routeStatus"] = valid && routeStatus != "available" ? routeStatus
        : valid && !segments.isEmpty() ? "available" : "unavailable";
    result["segments"] = routeStatus == "available" && valid ? segments : QJsonArray{};
    result["locality"] = text(payload["locality"], 160);
    const auto map = payload["map"].toObject();
    const auto id = map["id"].toString();
    if (payload["mapStatus"] == "ready" && map["width"] == 512 && map["height"] == 512 &&
        uuid.match(id).hasMatch())
        result["mapPath"] = "/v1/pixovue/journey/map/" + id;
    else if (payload["mapStatus"] == "ready")
        result["segments"] = QJsonArray{};
    return result;
}

QJsonObject normalizeJourneyElevation(const QJsonObject& envelope, const QDateTime& now)
{
    auto result = metadata(envelope, now, "geologkit");
    if (!hasPayload(result))
        return result;
    const auto payload = envelope["payload"].toObject();
    const auto date = QDate::fromString(payload["date"].toString(), Qt::ISODate);
    const auto today = now.toTimeZone(QTimeZone("Asia/Tokyo")).date();
    if (payload["version"] != 2 || !date.isValid() || date > today || date < today.addDays(-6))
        return {{"status", "invalid"}};
    result["locationConsent"] = payload["consent"];
    if (payload["consent"] != "granted")
        return result;
    const auto points = payload["points"].toArray();
    if (!payload["points"].isArray() || points.size() > 96)
        return {{"status", "invalid"}};
    QJsonArray samples;
    QDateTime previous;
    QString previousRef;
    bool previousValid = false;
    bool previousTerrain = false;
    for (const auto& value : points) {
        const auto point = value.toObject();
        const auto observed = wireTime(point["observedAt"]);
        const auto altitude = point.value("altitudeM");
        const auto terrain = point.value("terrainElevationM");
        const auto reference = point["altitudeReference"].toString();
        if (!observed.isValid() || observed > now ||
            observed.toTimeZone(QTimeZone("Asia/Tokyo")).date() != date ||
            (previous.isValid() && previous >= observed) ||
            (reference != "ellipsoid" && reference != "orthometric" && reference != "unknown"))
            return {{"status", "invalid"}};
        const bool measured = number(altitude, -1000, 15000);
        const bool terrainMeasured = number(terrain, -1000, 10000);
        const bool split = point["breakBefore"] == true || !previous.isValid() ||
            previous.secsTo(observed) > 120 || previousRef != reference || !previousValid ||
            !measured || previousTerrain != terrainMeasured;
        samples.append(QJsonObject{
            {"observedAt", timestamp(observed)}, {"altitudeReference", reference}, {"breakBefore", split},
            {"altitudeM", measured ? altitude : QJsonValue(QJsonValue::Null)},
            {"terrainElevationM", terrainMeasured ? terrain : QJsonValue(QJsonValue::Null)},
        });
        previous = observed;
        previousRef = reference;
        previousValid = measured;
        previousTerrain = terrainMeasured;
    }
    result["date"] = date.toString(Qt::ISODate);
    result["points"] = samples;
    for (auto key : {"ascentM", "descentM"})
        result[key] = number(payload[key], 0, 1e6) ? payload[key] : QJsonValue(QJsonValue::Null);
    result["terrainSource"] = text(payload["terrainSource"], 512);
    return result;
}

} // namespace pixovue::linuxapp
