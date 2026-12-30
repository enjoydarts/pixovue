#include "settings.h"
#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>
#include <QTime>

namespace pixovue::core {
namespace {
const QStringList homes = {
    "clock", "weather", "forecast", "markets", "indoor", "news", "journey", "traffic",
    "astronomy", "cost", "night", "infra", "infra-world", "internet-health", "earth",
    "air-quality", "space-weather", "transit", "fuel-prices", "cost-of-living",
    "outdoor-conditions", "satellite", "day-night", "gallery", "my-infra"
};
bool bounded(const QJsonValue& v, int low, int high)
{
    return v.isDouble() && v.toInt(-1) >= low && v.toInt(-1) <= high;
}

bool validOrder(const QJsonArray &order)
{
    if (order.size() != homes.size()) return false;
    QSet<QString> seen;
    bool enabled = false;
    for (const auto &row : order) {
        const auto item = row.toObject();
        const QString id = item["sceneId"].toString();
        if (!homes.contains(id) || seen.contains(id) || item.size() != 3 ||
            !item["enabled"].isBool() || !bounded(item["seconds"], 5, 86400)) return false;
        seen.insert(id);
        enabled |= item["enabled"].toBool();
    }
    return enabled;
}
}

QJsonObject defaultSettings()
{
    QJsonArray order;
    for (const auto &id : homes)
        order.append(QJsonObject{{"sceneId", id}, {"enabled", id != "night" && id != "journey"},
                                 {"seconds", 30}});
    return {{"themeMode", "dark"}, {"rotation", order}, {"rotationEnabled", true}, {"smartRotation", false},
        {"chimeEnabled", false}, {"chimeVolume", 20}, {"chimeStart", "07:00"}, {"chimeEnd", "22:00"},
        {"smartProfile", "automatic"}, {"smartRain", true}, {"smartInfra", true}, {"smartTransit", true},
        {"smartSpace", true}, {"smartOutdoor", true}, {"smartRainThreshold", 70},
        {"smartHeatThreshold", 31}, {"smartConsecutiveLimit", 2}, {"smartCooldownMinutes", 5},
        {"nightEnabled", false}, {"nightStart", "22:00"}, {"nightEnd", "06:00"},
        {"indoorSiteId", ""}, {"indoorSensorConfirmed", false}, {"journeyConsent", false}, {"journeyExtras", false}, {"journeyElevation", false},
        {"galleryTheme", "all"}, {"galleryExhibition", ""}, {"galleryProviders", 255},
        {"galleryMode", "museum"}, {"galleryInterval", 15}, {"galleryClock", true},
        {"galleryTranslation", true}, {"galleryCommentary", false}, {"masterpieces", false},
        {"disasterLocationConsent", false}, {"eewEnabled", false}, {"tsunamiEnabled", false}, {"unknownWarningSound", true}, {"nationwideWarningSound", false}, {"warningSound", false},
        {"forecastSound", false}, {"tsunamiWarningSound", false}, {"tsunamiAdvisorySound", false},
        {"spaceWeatherEnabled", false}, {"spaceWeatherSound", false}, {"dayVolume", 50}, {"nightVolume", 20},
        {"forecastThreshold", 4}, {"regionCode", ""}, {"tsunamiAreaCode", ""}};
}

bool applySettings(QJsonObject &current, const QJsonObject &patch)
{
    if (patch.isEmpty()) return false;
    const auto schema = defaultSettings();
    QJsonObject next = current;
    for (auto it = patch.constBegin(); it != patch.constEnd(); ++it) {
        const auto key = it.key();
        const auto v = it.value();
        if (!schema.contains(key) || v.type() != schema.value(key).type()) return false;
        if (key == "themeMode" && !QStringList{"dark","light","auto"}.contains(v.toString())) return false;
        if (key == "smartProfile" && !QStringList{"automatic","morning","work","travel","holiday","evening","night"}.contains(v.toString())) return false;
        if (key == "smartRainThreshold" && !bounded(v, 0, 100)) return false;
        if (key == "smartHeatThreshold" && !bounded(v, 20, 45)) return false;
        if (key == "smartConsecutiveLimit" && !bounded(v, 1, 5)) return false;
        if (key == "smartCooldownMinutes" && !bounded(v, 1, 60)) return false;
        if (key == "rotation" && !validOrder(v.toArray())) return false;
        if (key == "galleryProviders" && !bounded(v, 0, 255)) return false;
        if (key == "galleryInterval" && !QList<int>{1,5,15,30,60,180,1440}.contains(v.toInt())) return false;
        if (key == "forecastThreshold" && !bounded(v, 0, 9)) return false;
        if (key.endsWith("Volume") && !bounded(v, 0, 100)) return false;
        if (key.endsWith("Code") && !v.toString().isEmpty() && !QRegularExpression("^[0-9]{3}\\z").match(v.toString()).hasMatch()) return false;
        if (key == "indoorSiteId" && !v.toString().isEmpty() &&
            !QRegularExpression("^[0-9a-f]{16}$").match(v.toString()).hasMatch()) return false;
        if (key == "galleryExhibition" &&
            !QRegularExpression("^[a-z0-9_-]{0,64}\\z").match(v.toString()).hasMatch()) return false;
        if (key == "galleryTheme" && !QStringList{"all", "fine-art", "time-travel", "historical-atlas",
                "natural-history", "vintage-design", "japanese-heritage", "mixed", "mixed-gallery"}.contains(v.toString())) return false;
        if (key == "galleryMode" && !QStringList{"museum","immersive","curator","historical"}.contains(v.toString())) return false;
        if ((key == "nightStart" || key == "nightEnd" || key == "chimeStart" || key == "chimeEnd") &&
            !QTime::fromString(v.toString(), "HH:mm").isValid()) return false;
        next.insert(key, v);
    }
    if (next["nightStart"] == next["nightEnd"] || next["chimeStart"] == next["chimeEnd"]) return false;
    if (!next["journeyConsent"].toBool()) {
        next["journeyExtras"] = false;
        next["journeyElevation"] = false;
    }
    current = next;
    return true;
}

bool nightAt(const QJsonObject &settings, const QTime &time)
{
    if (!settings["nightEnabled"].toBool() || !time.isValid()) return false;
    const auto start = QTime::fromString(settings["nightStart"].toString(), "HH:mm");
    const auto end = QTime::fromString(settings["nightEnd"].toString(), "HH:mm");
    return start < end ? time >= start && time < end : time >= start || time < end;
}
}
