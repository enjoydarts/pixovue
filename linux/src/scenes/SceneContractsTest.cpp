#include "SceneContracts.hpp"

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
    const auto now = QDateTime::fromString("2026-12-30T10:00:00Z", Qt::ISODate);
    const QString id(64, 'a');
    const auto path = galleryPath("fine-art", {}, "masterpieces");
    check(path.contains("caps=masterpieces-v1") && path.contains("wikimedia=1") &&
          path.contains("rijksmuseum"), "Masterpieces query missing required capability or providers");
    check(galleryPath("fine-art", {"met"}, "masterpieces").isEmpty(), "Commons accepted for filtered exhibition");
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
}
