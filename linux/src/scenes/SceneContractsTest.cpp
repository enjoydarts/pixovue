#include "SceneContracts.hpp"
#include "SceneSchedule.hpp"

#include <QJsonArray>
#include <QtGlobal>

using namespace pixovue::linuxapp;

void check(bool ok, const char* reason)
{
    if (!ok)
        qFatal("%s", reason);
}

int main()
{
    SceneSchedule refresh;
    refresh.completed(1000, 900'000, true);
    check(refresh.due == 901'000, "Selected scene lost its regular refresh interval");
    refresh.modelDiscarded();
    check(refresh.due == 61'000, "Discarding a successful private model lost the one-minute guard");
    refresh.modelDiscarded();
    check(refresh.due == 61'000, "Repeated navigation moved the deadline");
    refresh.completed(55'000, 3'600'000, false);
    refresh.modelDiscarded();
    check(refresh.due == 3'655'000, "A restricted route lost its server deadline");
    refresh.completed(1000, 900'000, true);
    refresh.failures = 1;
    refresh.due = 125'000;
    refresh.modelDiscarded();
    check(refresh.due == 125'000, "Discarding a model bypassed backoff");
    refresh.completed(1000, 10'000, true);
    refresh.modelDiscarded();
    check(refresh.due == 11'000, "Revisit postponed an earlier scheduled refresh");
    refresh.started(11'000, 60'000);
    refresh.modelDiscarded();
    check(refresh.due == 71'000, "Cancelling a slow response permitted an immediate duplicate");
    refresh.started(71'000, 3'600'000);
    refresh.modelDiscarded();
    check(refresh.due == 3'671'000, "Cancelled traffic request lost its normal polling interval");

    const auto now = QDateTime::fromString("2026-12-30T10:00:00Z", Qt::ISODate);
    const QString id(64, 'a');
    const auto path = galleryPath("fine-art", {}, "masterpieces");
    check(path.contains("caps=masterpieces-v1") && path.contains("wikimedia=1") &&
          path.contains("rijksmuseum"), "Masterpieces query missing required capability or providers");
    const auto explicitShow = galleryPath("mixed", {"met"}, "masterpieces");
    check(explicitShow.contains("theme=fine-art") && explicitShow.contains("wikimedia=1") &&
          explicitShow.contains("rijksmuseum"), "A dedicated exhibit must use all providers without changing the stored filter");
    check(!galleryPath("mixed", {"met"}, {}, id).contains("wikimedia"), "Commons accepted for filtered detail");
    const QJsonObject art{{"id", id}, {"provider", "wikimedia"}, {"title", "Work"},
                          {"sourceUrl", "https://commons.wikimedia.org/wiki/Synthetic"},
                          {"image", QJsonObject{{"id", id}, {"width", 456}, {"height", 800}}},
                          {"rights", QJsonObject{{"identifier", "Public domain"}}}};
    QJsonObject envelope{{"source", "gallery"}, {"status", "ok"}, {"observedAt", "2026-12-30T09:00:00Z"},
                         {"fetchedAt", "2026-12-30T09:30:00Z"}, {"expiresAt", "2026-12-30T10:10:00Z"},
                         {"payload", QJsonObject{{"artworks", QJsonArray{art}}, {"exhibitions", QJsonArray{}}}}};
    const auto gallery = normalizeGallery(envelope, now, {}, true);
    check(gallery["artworks"].toArray().size() == 1, "Approved gallery catalog failed");
    check(normalizeGallery(envelope, now, {"met"}, true)["artworks"].toArray().isEmpty(),
          "A filtered catalog returned Wikimedia");
    check(!normalizeGallery(envelope, now.addSecs(601), {}, true).contains("artworks"),
          "An expired exhibition returned an image reference");

    const QJsonArray separated{
        QJsonObject{{"x", 100}, {"y", 50}}, QJsonValue(QJsonValue::Null),
        QJsonObject{{"x", 200}, {"y", 60}}, QJsonValue(QJsonValue::Null),
        QJsonObject{{"x", 250}, {"y", 80}},
    };
    QJsonObject journey{{"version", 2}, {"date", "2026-12-30"}, {"distanceKm", 0},
                        {"locationConsent", "granted"}, {"routeStatus", "available"}, {"points", separated}};
    envelope["source"] = "geologkit";
    envelope["payload"] = journey;
    const auto measured = normalizeJourney(envelope, now);
    check(measured["distanceKm"] == 0, "A measured zero disappeared");
    check(measured["segments"].toArray().size() == 3, "Journey bridged a gap");
    journey["locationConsent"] = "not_granted";
    journey["extras"] = QJsonObject{{"distanceStatus", "no_fix"}};
    envelope["payload"] = journey;
    const auto privateJourney = normalizeJourney(envelope, now);
    check(!privateJourney.contains("segments"), "A route outlasted its permission");
    check(privateJourney["distanceKm"].isNull(), "Missing distance became zero");

    envelope["payload"] = QJsonObject{{"version",2},{"date","2026-12-30"},{"consent","granted"},
        {"points",QJsonArray{
            QJsonObject{{"observedAt","2026-12-30T09:45:00Z"},{"altitudeReference","orthometric"},{"altitudeM",30}},
            QJsonObject{{"observedAt","2026-12-30T09:45:45Z"},{"altitudeReference","orthometric"},{"altitudeM",32}},
            QJsonObject{{"observedAt","2026-12-30T09:46:00Z"},{"altitudeReference","ellipsoid"},{"altitudeM",34}},
        }}};
    const auto elevations = normalizeJourneyElevation(envelope, now)["points"].toArray();
    check(elevations.size() == 3 && !elevations.at(1).toObject()["breakBefore"].toBool() &&
          elevations.at(2).toObject()["breakBefore"].toBool(), "Elevation bridged two reference systems");

    check(workerScene("outdoor-conditions", now).legacyPath == "/v1/pixovue/scenes/outdoor_conditions",
          "Outdoor v2 lost its documented legacy path");
    check(workerScene("my-infra", now).legacyPath.isEmpty(), "MyInfra must not silently downgrade");
    check(workerScene("satellite", now).key == "earth", "Satellite did not share the existing Earth contract");
    check(workerScene("journey-elevation:2026-12-24", now).selectionOnly &&
          workerScene("journey-elevation:2026-12-23", now).path.isEmpty(),
          "Elevation did not enforce the seven-day JST window");

    const QJsonObject market{{"version", 1}, {"mode", "live"}, {"generated_at", "2026-12-30T09:59:00Z"},
        {"poll_s", 30}, {"quotes", QJsonArray{QJsonObject{{"id", "USDJPY"}, {"price_e4", 1542800}}}}};
    const auto marketRoute = workerScene("markets", now);
    check(normalizeWorkerScene(marketRoute, market, now)["status"] == "ok", "Live market payload rejected");
    auto replay = market;
    replay["mode"] = "replay";
    check(normalizeWorkerScene(marketRoute, replay, now)["status"] == "invalid",
          "Replay market prices accepted as live");

    const QJsonObject world{{"schemaVersion", 2}, {"sourceLabel", "Internet Health"},
        {"countries", QJsonArray{}}, {"fetchedAt", now.addSecs(-7210).toSecsSinceEpoch()}};
    check(normalizeWorkerScene(workerScene("internet-health-world", now), world, now)["status"] == "expired",
          "World coverage survived the Worker's maximum age");

    const QJsonObject alerts{{"schemaVersion", 1}, {"active", QJsonArray{}}, {"recent", QJsonArray{}},
        {"sourceHealth", QJsonArray{}}, {"synthetic", false}, {"coverage", "unknown"},
        {"snapshotAt", now.toSecsSinceEpoch()}};
    check(normalizeWorkerScene(workerScene("space-weather-alert", now), alerts, now)["status"] == "unavailable",
          "Missing alert coverage must not imply that there are no alerts");

    envelope["source"] = "sifto";
    envelope["payload"] = QJsonObject{{"version", 2}, {"currency", "USD"}, {"coverage", "partial"},
        {"calls", QJsonValue(QJsonValue::Null)}, {"estimatedUsd", 0}};
    const auto cost = normalizeWorkerScene(workerScene("cost", now), envelope, now)["payload"].toObject();
    check(cost["estimatedUsd"] == 0 && cost["calls"].isNull(),
          "Cost adapter confused estimated zero with missing calls");

    const QJsonObject room{{"status", "ok"}, {"observedAt", "2026-12-30T09:55:00Z"},
        {"expiresAt", "2026-12-30T10:05:00Z"},
        {"payload", QJsonObject{{"temperatureC", 18.5}}}};
    const QJsonObject weather{{"status", "ok"}, {"wireVersion", 2}, {"expiresAt", "2026-12-30T10:10:00Z"},
        {"location", QJsonObject{{"label", "Example"}, {"siteId", "1234567890abcdef"},
                                {"observedAt", "2026-12-30T09:40:00Z"}}},
        {"source", QJsonObject{{"observedAt", "2026-12-30T09:45:00Z"}}},
        {"current", QJsonObject{{"temperatureC", 15}}}};
    QJsonObject settings{{"indoorSensorConfirmed", true}, {"indoorSiteId", "1234567890abcdef"}};
    check(indoorComparison(room, weather, settings, now)["deltaC"] == 3.5,
          "Same-site observations did not produce an indoor temperature difference");
    check(indoorComparison(room, weather, settings, now.addSecs(300))["status"] == "unavailable",
          "An expired indoor observation was used for a comparison");
    settings["indoorSiteId"] = "6234567890abcdef";
    check(indoorComparison(room, weather, settings, now)["deltaC"].isNull(),
          "The app compared observations after the confirmed site changed");
    check(workerScene("infra-event:aws:tokyo-1~Y3Vyc29y", now).path ==
          "/v1/pixovue/infra/events/aws:tokyo-1?cursor=Y3Vyc29y", "Infra detail pagination changed its contract");
    check(workerScene("infra-event:../summary", now).path.isEmpty(),
          "An Infra event selection escaped its resource route");

    const QJsonObject favorite{{"ticker", "AAPL.US"}, {"name", "Apple"},
        {"price_e4", 2100000}, {"change_bp", -120}, {"kind", "daily"}, {"quality", "ok"},
        {"day", "2026-12-29"}, {"as_of", QJsonValue(QJsonValue::Null)}};
    QJsonArray favorites;
    check(normalizeMarketFavorites({{"items", QJsonArray{favorite}}}, now, favorites) &&
          favorites[0].toObject()["chartAvailable"] == true, "Miruba favorite summary did not normalize");
    check(!normalizeMarketFavorites({{"items", QJsonArray{favorite, favorite}}}, now, favorites),
          "A duplicate favorite ticker was accepted");
    check(marketFavoriteTicker("market-favorite:../board").isEmpty(),
          "Favorite ticker escaped the Worker route");
    const QJsonObject chart{{"ticker", "AAPL.US"}, {"name", "Apple"}, {"quote", QJsonObject{
        {"id", "AAPL.US"}, {"source", "eodhd"}, {"day", "2026-12-29"}, {"fetched_at", "2026-12-30T09:59:00Z"},
        {"as_of", QJsonValue(QJsonValue::Null)}, {"series", QJsonArray{QJsonObject{{"d", "2026-12-29"}, {"c", 2100000}}}}}}};
    check(!normalizeMarketFavoriteQuote(chart, "AAPL.US", now).isEmpty() &&
          normalizeMarketFavoriteQuote(chart, "OTHER.US", now).isEmpty(), "Favorite chart ticker matching failed");
    check(workerScene("space-weather-aurora-south", now).key == "space-weather",
          "An observation view did not keep the Space Weather feed");

    const auto warningRoute = workerScene("weather-map", now);
    check(warningRoute.key == "weather-alert" && warningRoute.path == "/v1/pixovue/weather-alerts",
          "The warning coverage map lost its JMA source");
    check(workerScene("typhoon-map", now).key == "typhoon" &&
          workerScene("quake", now).key == "quake-history" &&
          workerScene("tsunami", now).key == "tsunami-history", "Disaster family aliases lost their sources");
    QJsonObject warningEnvelope{
        {"source", "jma"}, {"status", "ok"}, {"observedAt", "2026-12-30T09:50:00Z"},
        {"fetchedAt", "2026-12-30T09:55:00Z"}, {"expiresAt", "2026-12-30T10:05:00Z"},
        {"payload", QJsonObject{{"version", 1}, {"coverage", "complete"}, {"totalActive", 1},
            {"area", QJsonObject{{"code", "1220700"}, {"name", "開発用地域"}}},
            {"alerts", QJsonArray{QJsonObject{{"targetCode", "1220700"}, {"targetName", "開発用地域"},
                {"name", "大雨警報"}, {"issuedAt", QJsonValue(QJsonValue::Null)}}}}}},
    };
    const auto validWarning = normalizeWorkerScene(warningRoute, warningEnvelope, now);
    check(validWarning["status"] == "ok" && validWarning["payload"].toObject()["alerts"].toArray().size() == 1,
          "The JMA warning contract rejected a continuing alert without an issue timestamp");
    warningEnvelope["source"] = "unrecognized";
    check(normalizeWorkerScene(warningRoute, warningEnvelope, now)["status"] == "invalid",
          "An unrecognized weather warning source was accepted");

}
