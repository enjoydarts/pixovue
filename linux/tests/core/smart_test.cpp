#include "../../src/ui/SmartRotation.hpp"

#include <QCoreApplication>

#include <cassert>

namespace {

QVariantMap entry(const QString& id, bool enabled = true)
{
    return {{"sceneId", id}, {"enabled", enabled}, {"seconds", 30}};
}

QVariantMap weather(const QString& status = "ok", const QString& expiry = "2026-12-30T01:00:00Z",
                    const QString& arrival = "2026-12-30T09:30", int rain = 85)
{
    const QVariantMap source{{"fetchedAt", "2026-12-29T23:50:00Z"}, {"expiresAt", expiry}};
    const QVariantList forecast{QVariantMap{{"time", arrival}, {"rainChancePercent", rain}}};
    return {{"status", status}, {"source", source}, {"forecast", forecast}};
}

QVariantMap snapshot()
{
    return {
        {"clock", QVariantMap{{"utc", "2026-12-30T00:00:00Z"}, {"ntpSynced", true}}},
        {"core", QVariantMap{{"networkState", "online"}}},
        {"settings", QVariantMap{{"smartProfile", "holiday"}, {"smartRainThreshold", 70}}},
        {"weather", weather()},
    };
}

QVariantMap outage()
{
    const QVariantList events{QVariantMap{{"id", "sample-outage"}, {"severity", "major_outage"},
        {"updatedAt", "2026-12-29T23:55:00Z"}}};
    return {{"status", "ok"}, {"fetchedAt", "2026-12-29T23:56:00Z"},
        {"expiresAt", "2026-12-30T00:30:00Z"}, {"payload", QVariantMap{{"events", events}}}};
}

void rainAndFreshness()
{
    const QVariantList order{entry("clock"), entry("news"), entry("weather")};
    auto state = snapshot();
    SmartRotation smart;
    assert(smart.choose(order, "clock", state, 0) == "weather");
    assert(smart.reason() == "1時間以内の降水確率");

    state["weather"] = weather("ok", "2026-12-30T01:00:00Z", "2026-12-30T09:30", 69);
    SmartRotation belowThreshold;
    assert(belowThreshold.choose(order, "clock", state, 0) == "news");
    assert(belowThreshold.reason().isEmpty());

    state["weather"] = weather("stale");
    SmartRotation stale;
    assert(stale.choose(order, "clock", state, 0) == "news");
    assert(stale.reason().isEmpty());

    state["weather"] = weather("ok", "2026-12-30T00:00:00Z");
    SmartRotation expired;
    assert(expired.choose(order, "clock", state, 0) == "news");

    state["weather"] = weather("ok", "2026-12-30T01:00:00Z", "2026-12-30T10:01");
    SmartRotation pastHorizon;
    assert(pastHorizon.choose(order, "clock", state, 0) == "news");
}

void offlineAndConsent()
{
    auto state = snapshot();
    state["core"] = QVariantMap{{"networkState", "offline"}};
    state["weather"] = QVariantMap{{"status", "unavailable"}};
    const QVariantList order{entry("clock"), entry("journey"), entry("markets", false), entry("news"), entry("weather")};
    SmartRotation offline;
    assert(offline.choose(order, "clock", state, 0) == "news");
    assert(offline.reason().isEmpty());

    auto settings = state["settings"].toMap();
    settings["journeyConsent"] = true;
    state["settings"] = settings;
    SmartRotation consent;
    assert(consent.choose(order, "clock", state, 0) == "journey");

    state["clock"] = QVariantMap{{"utc", "2026-12-30T00:00:00Z"}, {"ntpSynced", false}};
    state["weather"] = weather();
    SmartRotation unsynchronized;
    assert(unsynchronized.choose({entry("clock"), entry("news"), entry("weather")}, "clock", state, 0) == "news");
}

void nightIsNotARotationCandidate()
{
    auto state = snapshot();
    const QVariantList order{entry("clock"), entry("night"), entry("news")};
    SmartRotation manual;
    assert(manual.choose(order, "clock", state, 0) == "news");

    auto settings = state["settings"].toMap();
    settings["smartProfile"] = "night";
    state["settings"] = settings;
    SmartRotation smart;
    assert(smart.choose(order, "clock", state, 0) == "news");

    SmartRotation nightOnly;
    assert(nightOnly.choose({entry("night")}, "night", state, 0) == "clock");
}

void prioritySuppression()
{
    const QVariantList order{entry("clock"), entry("weather"), entry("night"), entry("news"), entry("infra-world")};
    auto state = snapshot();
    auto settings = state["settings"].toMap();
    settings["smartConsecutiveLimit"] = 1;
    state["settings"] = settings;
    SmartRotation limited;
    assert(limited.choose(order, "clock", state, 0) == "weather");
    state["infra-world"] = outage();
    assert(limited.choose(order, "weather", state, 30'000) == "news");
    assert(limited.reason().isEmpty());
    assert(limited.choose(order, "news", state, 60'000) == "infra-world");
    assert(limited.reason() == "サービス障害");

    const QVariantList rainOrder{entry("clock"), entry("news"), entry("weather")};
    SmartRotation cooldown;
    state = snapshot();
    assert(cooldown.choose(rainOrder, "clock", state, 0) == "weather");
    state["weather"] = weather("ok", "2026-12-30T01:00:00Z", "2026-12-30T09:35");
    assert(cooldown.choose(rainOrder, "clock", state, 60'000) == "news");
    assert(cooldown.reason().isEmpty());
    assert(cooldown.choose(rainOrder, "clock", state, 300'000) == "weather");
    assert(cooldown.choose(rainOrder, "clock", state, 600'000) == "news");
    assert(cooldown.reason().isEmpty());
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    rainAndFreshness();
    offlineAndConsent();
    nightIsNotARotationCandidate();
    prioritySuppression();
    return 0;
}
