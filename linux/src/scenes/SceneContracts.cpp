#include "SceneContracts.hpp"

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
    const bool all = providers.isEmpty() || providers.size() == galleryProviders().size();
    if (exhibition == "masterpieces" && (theme != "fine-art" || !all))
        return {};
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
    if (commons || !providers.isEmpty())
        query.addQueryItem("providers", (providers.isEmpty() ? galleryProviders() : providers).join(','));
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
    if (consent != "granted")
        return result;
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
        const auto altitude = point["altitudeM"];
        const auto terrain = point["terrainElevationM"];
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
