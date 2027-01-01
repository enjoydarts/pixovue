#include "SceneFeed.hpp"

#include "SceneContracts.hpp"
#include "core/service.h"

#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSqlQuery>
#include <QTimeZone>

#include <algorithm>
#include <memory>

namespace pixovue::linuxapp {
namespace {

constexpr qsizetype jsonLimit = 32 * 1024;
constexpr qsizetype imageLimit = 512 * 1024;
constexpr qsizetype spaceAlertLimit = 12 * 1024;
constexpr qint64 spaceAlertInterval = 60'000;
const QString spaceAlertKey = "space-weather-alert";
const QString astronomyKey = "astronomy";
const QString weatherAlertKey = "weather-alert";

bool scopedDisasterHistory(const QString& key)
{
    return key == "quake-history" || key == "tsunami-history";
}
constexpr qint64 weatherInterval = 30 * 60'000;
constexpr qint64 journeyInterval = 5 * 60'000;
constexpr qint64 galleryInterval = 15 * 60'000;
constexpr qint64 marketFavoritesInterval = 10 * 60'000;
constexpr qint64 boundedRetryMaxSeconds = 86400;

constexpr qsizetype historySizeLimit = 64 * 1024;
constexpr int historyPageLimit = 3;

bool validHistoryCursor(const QString& cursor)
{
    static const QRegularExpression format("^[A-Za-z0-9_-]{1,512}$");
    return format.match(cursor).hasMatch();
}

QString historyIdentity(const QJsonObject& item, bool tsunami)
{
    static const QRegularExpression eventId("^[A-Za-z0-9_-]{1,40}$");
    const auto id = item["id"].toString();
    if (!eventId.match(id).hasMatch())
        return {};
    if (!tsunami)
        return id;
    const auto reported = item["reportedAt"].toString();
    const auto type = item["type"].toString();
    if (!QDateTime::fromString(reported, Qt::ISODate).isValid() ||
        (type != "VTSE41" && type != "VTSE51" && type != "VTSE52"))
        return {};
    return id + '|' + type + '|' + reported;
}

bool expires(const QJsonObject& model, const QDateTime& now)
{
    const auto end = QDateTime::fromString(model["expiresAt"].toString(), Qt::ISODate);
    return end.isValid() && now >= end;
}

bool expiredStatus(const QJsonObject& model)
{
    return model["status"] == "expired";
}

qint64 retrySeconds(const QByteArray& value)
{
    static const QRegularExpression digits("^[0-9]{1,5}$");
    bool parsed = false;
    const qint64 seconds = value.toLongLong(&parsed);
    return parsed && digits.match(QString::fromLatin1(value)).hasMatch() &&
        seconds > 0 && seconds <= boundedRetryMaxSeconds ? seconds : 0;
}

QDateTime cacheControlExpiry(const QByteArray& value, const QDateTime& now)
{
    static const QRegularExpression maxAge("(?:^|,)\\s*max-age=([0-9]{1,5})(?:\\s*,|$)");
    const auto result = maxAge.match(QString::fromLatin1(value.toLower()));
    return result.hasMatch() ? now.addSecs(result.captured(1).toInt()) : QDateTime{};
}

QJsonObject projected(const QJsonObject& object, std::initializer_list<const char*> keys)
{
    QJsonObject result;
    for (const auto key : keys)
        if (object.contains(QLatin1String(key)))
            result.insert(QLatin1String(key), object.value(QLatin1String(key)));
    return result;
}

QJsonArray projectedRows(const QJsonArray& values, std::initializer_list<const char*> keys, qsizetype limit)
{
    QJsonArray result;
    for (const auto& value : values) {
        if (result.size() == limit)
            break;
        if (value.isObject())
            result.append(projected(value.toObject(), keys));
    }
    return result;
}

bool canDisplay(const QJsonObject& model);

QJsonObject solarModel(QJsonObject model, const QDateTime& now)
{
    if (!canDisplay(model))
        return model;
    const auto date = now.toTimeZone(QTimeZone("Asia/Tokyo")).date().toString(Qt::ISODate);
    auto payload = projected(model["payload"].toObject(), {"date", "sunrise", "sunset", "moonAge"});
    if (payload["date"] != date) {
        model.remove("payload");
        model["status"] = "expired";
        return model;
    }
    for (const auto field : {"sunrise", "sunset"}) {
        const auto time = payload[field].toString();
        const auto instant = QDateTime::fromString(time, Qt::ISODate);
        if (!time.endsWith('Z') || !instant.isValid() ||
            instant.toTimeZone(QTimeZone("Asia/Tokyo")).date().toString(Qt::ISODate) != date)
            payload[field] = QJsonValue::Null;
    }
    if (payload["sunrise"].isNull() || payload["sunset"].isNull())
        model["status"] = "partial";
    model["payload"] = payload;
    return model;
}

bool validEtag(const QByteArray& etag)
{
    static const QRegularExpression quoted("^\"[a-f0-9]{64}\"$");
    return quoted.match(QString::fromLatin1(etag)).hasMatch();
}

bool canDisplay(const QJsonObject& model)
{
    return model["status"] == "ok" || model["status"] == "partial" || model["status"] == "stale";
}

bool oldWorker(int status, const QByteArray& body, const QByteArray& type)
{
    return status == 404 && type == "application/json" &&
        QJsonDocument::fromJson(body).object() == QJsonObject{{"error", "not_found"}};
}

bool isGallery(const QString& scene)
{
    return scene == "gallery" || scene.startsWith("gallery-");
}

QJsonObject withoutGalleryImages(QJsonObject model)
{
    auto works = model["artworks"].toArray();
    for (qsizetype index = 0; index < works.size(); ++index) {
        auto work = works[index].toObject();
        work.remove("imageDataUrl");
        works[index] = work;
    }
    if (model.contains("artworks"))
        model["artworks"] = works;
    model.remove("assetExpiresAt");
    return model;
}

QByteArray loadToken(const QString& path)
{
    if (path.isEmpty())
        return {};
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 256)
        return {};
    const auto text = file.read(257).trimmed();
    static const QRegularExpression tokenPattern("^[A-Za-z0-9_-]{43}$");
    return tokenPattern.match(QString::fromLatin1(text)).hasMatch() ? text : QByteArray{};
}

QJsonObject statusModel(const QString& reason)
{
    return {{"status", "unavailable"}, {"reasonCode", reason}};
}

void addRetryAt(QJsonObject& model, const SceneSchedule& state, qint64 tick, qint64 globalDue = 0)
{
    const auto remaining = std::max<qint64>(0, std::max(state.due, globalDue) - tick);
    model["retryAt"] = QDateTime::currentDateTimeUtc().addMSecs(remaining).toString(Qt::ISODateWithMs);
}

} // namespace

SceneFeed::SceneFeed(core::Service& service, const QUrl& origin, const QString& credentialPath, QObject* parent)
    : QObject(parent), service_(service), origin_(origin), token_(loadToken(credentialPath))
{
    connect(&timer_, &QTimer::timeout, this, &SceneFeed::work);
    connect(&service_, &core::Service::sceneSelected, this, &SceneFeed::select);
    connect(&service_, &core::Service::settingsChanged, this, &SceneFeed::updateSettings);
    settings_ = service_.snapshotState()["settings"].toObject();
    selected_ = service_.snapshotState()["selectedScene"].toString();
}

void SceneFeed::start()
{
    if (!origin_.isValid() || origin_.scheme() != "https" || origin_.host().isEmpty() ||
        origin_.port(443) != 443 || !origin_.userInfo().isEmpty() ||
        origin_.hasQuery() || origin_.hasFragment() ||
        (!origin_.path().isEmpty() && origin_.path() != "/") || token_.isEmpty()) {
        service_.setNetworkStatus("unconfigured");
        return;
    }
    openCache();
    elapsed_.start();
    timer_.start(1000);
    const auto initialSelection = selected_;
    selected_.clear();
    select(initialSelection);
    work();
}

SceneFeed::Schedule& SceneFeed::schedule(Channel channel)
{
    if (channel == Channel::Gallery)
        return gallery_;
    if (channel == Channel::Journey)
        return journey_;
    if (channel == Channel::MarketFavorites)
        return marketFavorites_;
    if (channel == Channel::Worker || channel == Channel::SpaceAlerts || channel == Channel::Astronomy ||
        channel == Channel::WeatherAlerts)
        return workers_[modelKey(channel)].refresh;
    return weather_;
}

QString SceneFeed::pathFor(Channel channel, bool legacy) const
{
    if (channel == Channel::Journey)
        return settings_["journeyExtras"] == true ? "/v2/pixovue/scenes/journey?extras=1"
                                                 : "/v2/pixovue/scenes/journey";
    if (channel == Channel::Gallery) {
        const auto artwork = selected_.startsWith("gallery-detail:") ? selected_.mid(15) : QString{};
        auto theme = settings_["galleryTheme"].toString("fine-art");
        if (theme == "all" || theme == "mixed-gallery")
            theme = "mixed";
        return galleryPath(theme, effectiveGalleryProviders(), artwork.isEmpty() ? selectedExhibition() : QString{},
                           artwork, settings_["galleryTranslation"].toBool(true),
                           settings_["galleryCommentary"].toBool(false));
    }
    return legacy ? "/v1/pixovue/scenes/weather" : "/v2/pixovue/scenes/weather";
}

bool SceneFeed::journeySelected() const
{
    return settings_["journeyConsent"] == true &&
        (selected_ == "journey" || selected_ == "journey-map" || selected_ == "journey-detail" ||
         selected_ == "journey-map-detail" || selected_ == "journey-history" || selected_ == "journey-logger" ||
         selected_ == "journey-history-detail" || selected_ == "journey-logger-detail");
}

QString SceneFeed::selectedExhibition() const
{
    if (selected_ == "gallery-masterpieces")
        return "masterpieces";
    const auto saved = settings_["galleryExhibition"].toString();
    if (!saved.isEmpty())
        return saved;
    return settings_["masterpieces"] == true ? QString("masterpieces") : QString{};
}

QStringList SceneFeed::effectiveGalleryProviders() const
{
    const int mask = settings_["galleryProviders"].toInt(255);
    if (selectedExhibition() == "masterpieces" || detailFromMasterpieces_)
        return galleryProviders();
    QStringList result;
    const auto& providers = galleryProviders();
    for (qsizetype index = 0; index < providers.size(); ++index) {
        if (mask & (1 << index))
            result.append(providers[index]);
    }
    return result;
}

void SceneFeed::cancelActive()
{
    if (!active_)
        return;
    disconnect(active_, nullptr, this, nullptr);
    active_->abort();
    active_->deleteLater();
    active_ = nullptr;
    activeGalleryArtwork_.clear();
    activeMarketTicker_.clear();
    historyPageActive_ = false;
}

void SceneFeed::updateSettings(const QJsonObject& settings)
{
    const auto changed = [&settings, this](const QString& key) { return settings[key] != settings_[key]; };
    const bool galleryChanged = changed("galleryTheme") || changed("galleryExhibition") ||
        changed("galleryProviders") || changed("masterpieces") ||
        changed("galleryTranslation") || changed("galleryCommentary");
    const bool journeyChanged = changed("journeyConsent") || changed("journeyExtras") || changed("journeyElevation");
    const bool spaceAlertsChanged = changed("spaceWeatherEnabled");
    const bool disasterConsentChanged = changed("disasterLocationConsent");
    settings_ = settings;
    if (disasterConsentChanged && settings_["disasterLocationConsent"] != true) {
        if (active_ && (activeChannel_ == Channel::WeatherAlerts ||
                        (activeChannel_ == Channel::Worker && scopedDisasterHistory(worker_.key))))
            cancelActive();
        workers_.remove(weatherAlertKey);
        workers_.remove("quake-history");
        workers_.remove("tsunami-history");
        service_.setSceneModel(weatherAlertKey, statusModel("consent_required"));
        service_.setSceneModel("quake-history", statusModel("consent_required"));
        service_.setSceneModel("tsunami-history", statusModel("consent_required"));
    }
    if (settings_["themeMode"] != "auto" && active_ && activeChannel_ == Channel::Astronomy)
        cancelActive();
    if (spaceAlertsChanged && settings_["spaceWeatherEnabled"] != true && selected_ != spaceAlertKey &&
        selected_ != "space-weather-alert-detail") {
        if (active_ && activeChannel_ == Channel::SpaceAlerts)
            cancelActive();
        workers_.remove(spaceAlertKey);
        service_.setSceneModel(spaceAlertKey, {});
    }
    if (galleryChanged) {
        if (active_ && activeChannel_ == Channel::Gallery)
            cancelActive();
        galleryView_ = {};
        gallerySelection_.clear();
        pendingGalleryArtwork_.clear();
        detailFromMasterpieces_ = false;
        gallery_ = {};
        service_.setSceneModel("gallery", statusModel("awaiting_selection"));
    }
    if (journeyChanged) {
        if (active_ && (activeChannel_ == Channel::Journey ||
                        (activeChannel_ == Channel::Worker && worker_.key == "journey-elevation")))
            cancelActive();
        clearPersonal();
        service_.setSceneModel("journey-elevation", statusModel("unconfirmed"));
        workers_.remove("journey-elevation");
        journey_ = {};
        if (selected_.startsWith("journey")) {
            const auto scene = selected_;
            selected_.clear();
            select(scene);
            return;
        }
    }
    if (disasterConsentChanged && scopedDisasterHistory(workerScene(selected_, QDateTime::currentDateTimeUtc()).key)) {
        const auto scene = selected_;
        selected_.clear();
        select(scene);
        return;
    }
    work();
}

void SceneFeed::select(const QString& sceneId)
{
    if (sceneId == "quake-history-next" || sceneId == "tsunami-history-next") {
        selectHistoryPage(sceneId.chopped(5));
        return;
    }
    const auto ticker = marketFavoriteTicker(sceneId);
    if (!ticker.isEmpty()) {
        if (worker_.key != "markets" || ticker == activeMarketTicker_)
            return;
        const auto market = workers_[worker_.key].model;
        const auto favorites = market["payload"].toObject()["favorites"].toArray();
        for (const auto& favorite : favorites) {
            const auto row = favorite.toObject();
            if (row["ticker"] != ticker || row.contains("series"))
                continue;
            if (active_ && activeChannel_ == Channel::MarketFavorites)
                cancelActive();
            pendingMarketTicker_ = ticker;
            work();
            break;
        }
        return;
    }
    static const QRegularExpression assetSelection("^gallery-artwork:([a-f0-9]{64})$");
    const auto asset = assetSelection.match(sceneId);
    if (asset.hasMatch()) {
        const auto now = QDateTime::currentDateTimeUtc();
        if (!isGallery(selected_) || gallerySelection_ != selected_ || !canDisplay(galleryView_) ||
            expires(galleryView_, now))
            return;
        const auto selectedId = asset.captured(1);
        const auto items = galleryView_["artworks"].toArray();
        for (const auto& value : items) {
            const auto item = value.toObject();
            if (item["id"] != selectedId || !item["imageDataUrl"].toString().isEmpty() ||
                selectedId == activeGalleryArtwork_)
                continue;
            if (!activeGalleryArtwork_.isEmpty())
                cancelActive();
            pendingGalleryArtwork_ = selectedId;
            work();
            break;
        }
        return;
    }
    if (selected_ == sceneId)
        return;
    pendingHistoryKey_.clear();
    pendingHistoryCursor_.clear();
    if (historyPageActive_)
        cancelActive();
    if (scopedDisasterHistory(worker_.key)) {
        auto& model = workers_[worker_.key].model;
        if (model["paginationStatus"] == "loading") {
            model.remove("paginationStatus");
            service_.setSceneModel(worker_.key, model);
        }
    }
    const auto now = QDateTime::currentDateTimeUtc();
    const auto previous = selected_;
    pendingGalleryArtwork_.clear();
    detailFromMasterpieces_ = sceneId.startsWith("gallery-detail:") && isGallery(previous) &&
        (detailFromMasterpieces_ || selectedExhibition() == "masterpieces");
    const bool previousJourney = journeySelected();
    selected_ = sceneId;
    auto next = workerScene(sceneId, now);
    if (next.key == weatherAlertKey) {
        if (settings_["disasterLocationConsent"] != true)
            service_.setSceneModel(weatherAlertKey, statusModel("consent_required"));
        next = {};
    }
    if (scopedDisasterHistory(next.key) && settings_["disasterLocationConsent"] != true) {
        service_.setSceneModel(next.key, statusModel("consent_required"));
        next = {};
    }
    if (next.key == spaceAlertKey)
        next = {};
    const bool spaceWasSelected = previous == spaceAlertKey || previous == "space-weather-alert-detail";
    const bool spaceIsSelected = sceneId == spaceAlertKey || sceneId == "space-weather-alert-detail";
    if (spaceWasSelected && !spaceIsSelected && settings_["spaceWeatherEnabled"] != true) {
        if (active_ && activeChannel_ == Channel::SpaceAlerts)
            cancelActive();
        workers_.remove(spaceAlertKey);
        service_.setSceneModel(spaceAlertKey, {});
    }
    if (next.key == "journey-elevation" &&
        (settings_["journeyConsent"] != true || settings_["journeyElevation"] != true)) {
        service_.setSceneModel(next.key, statusModel("not_enabled"));
        next = {};
    }
    if (active_ && ((activeChannel_ == Channel::Gallery && isGallery(previous)) ||
                    (activeChannel_ == Channel::MarketFavorites && next.key != "markets") ||
                    (activeChannel_ == Channel::Journey && !journeySelected()) ||
                    (activeChannel_ == Channel::Worker && next.path != worker_.path))) {
        cancelActive();
    }
    const auto tick = elapsed_.isValid() ? elapsed_.elapsed() : 0;
    const auto showWait = [this, tick](const QString& key, const Schedule& refresh) {
        if (authorized_ && (tick < refresh.due || tick < limitUntil_)) {
            auto model = statusModel(refresh.rateLimited || tick < limitUntil_
                ? "rate_limited" : "refresh_pending");
            if (key == "traffic" || key == "outdoor-conditions")
                addRetryAt(model, refresh, tick, limitUntil_);
            service_.setSceneModel(key, model);
        }
    };
    if (previousJourney && !journeySelected()) {
        journey_.modelDiscarded();
        journeyView_ = {};
        service_.setSceneModel("journey", {});
    }
    if (!previousJourney && journeySelected() && journeyView_.isEmpty())
        showWait("journey", journey_);
    if (sceneId.startsWith("journey") && settings_["journeyConsent"] != true)
        service_.setSceneModel("journey", statusModel("not_enabled"));
    if (isGallery(previous) && !isGallery(sceneId))
        service_.setSceneModel("gallery", withoutGalleryImages(galleryView_));
    if (isGallery(sceneId) && effectiveGalleryProviders().isEmpty())
        service_.setSceneModel("gallery", statusModel("not_enabled"));
    else if (isGallery(sceneId) && sceneId == gallerySelection_ && !galleryView_.isEmpty() &&
        !expires(galleryView_, now))
        service_.setSceneModel("gallery", galleryView_);
    else if (isGallery(sceneId) && gallerySelection_ != sceneId)
        service_.setSceneModel("gallery", statusModel("awaiting_selection"));
    if (isGallery(sceneId) && gallerySelection_ != sceneId && elapsed_.isValid() && gallery_.failures == 0)
        gallery_.due = std::min(gallery_.due, elapsed_.elapsed() + 5000);

    if (worker_.path != next.path) {
        const auto previousKey = worker_.key;
        if (!previousKey.isEmpty()) {
            if (previousKey != astronomyKey)
                service_.setSceneModel(previousKey, scopedDisasterHistory(previousKey) &&
                    settings_["disasterLocationConsent"] != true ? statusModel("consent_required") : QJsonObject{});
            auto& state = workers_[previousKey];
            if (previousKey == "markets") {
                pendingMarketTicker_.clear();
                auto payload = state.model["payload"].toObject();
                if (!payload.isEmpty()) {
                    payload.remove("favorites");
                    state.model["payload"] = payload;
                }
                state.model.remove("favoritesReceivedAt");
                state.model.remove("favoritesStatus");
            }
            // A requested page's long lifetime must not suppress the normal
            // feed after leaving it. A failed request still owns its backoff.
            if (worker_.selectionOnly && !state.refresh.failures)
                state.refresh.due = tick;
            if (worker_.privateData) {
                state.refresh.modelDiscarded();
                state.model = {};
                state.awaitingValidation = {};
                state.etag.clear();
                state.validatorPath.clear();
            }
        }
        worker_ = next;
        if (!worker_.key.isEmpty()) {
            auto& state = workers_[worker_.key];
            if (worker_.key == previousKey || worker_.selectionOnly) {
                state.model = {};
                state.awaitingValidation = {};
                state.etag.clear();
                state.validatorPath.clear();
                if (!state.refresh.failures)
                    state.refresh.due = std::min(state.refresh.due, tick);
            }
            expireWorker(now);
            if (!state.model.isEmpty())
                service_.setSceneModel(worker_.key, state.model);
            else
                showWait(worker_.key, state.refresh);
        }
    }
    work();
}

void SceneFeed::work()
{
    if (!elapsed_.isValid() || !authorized_)
        return;
    const auto now = QDateTime::currentDateTimeUtc();
    if (expires(galleryView_, now) && !expiredStatus(galleryView_))
        publish(Channel::Gallery, {{"status", "expired"}});
    const auto assetEnd = QDateTime::fromString(galleryView_["assetExpiresAt"].toString(), Qt::ISODate);
    if (assetEnd.isValid() && now >= assetEnd && galleryView_.contains("assetExpiresAt")) {
        auto model = withoutGalleryImages(galleryView_);
        model["imageStatus"] = "expired";
        galleryView_ = model;
        service_.setSceneModel("gallery", model);
    }
    if (expires(journeyView_, now) && !expiredStatus(journeyView_)) {
        journey_.modelDiscarded();
        publish(Channel::Journey, {{"status", "expired"}});
    }
    if (expires(weatherView_, now) && !expiredStatus(weatherView_)) {
        // A failed refresh cannot make an old forecast fresh. Use the existing
        // Worker's three-hour maximum age for the last confirmed model.
        const auto fetched = QDateTime::fromString(weatherView_["fetchedAt"].toString(), Qt::ISODate);
        if (!fetched.isValid() || fetched.secsTo(now) >= 3 * 60 * 60) {
            publish(Channel::Weather, {{"status", "expired"}});
        } else if (weatherView_["status"] == "ok" || weatherView_["status"] == "partial") {
            weatherView_["status"] = "stale";
            service_.setSceneModel("weather", weatherView_);
        }
    }
    expireWorker(now);
    expireRotationSignals(now);
    refreshIndoorComparison(now);
    if (workers_.contains(astronomyKey) && settings_["themeMode"] != "auto")
        workAstronomy(now);
    expireMarketFavorites(now);
    const auto tick = elapsed_.elapsed();
    if (!active_ && tick >= limitUntil_ && tick >= weather_.due) {
        const bool legacy = tick < weatherLegacyUntil_;
        request({Channel::Weather, pathFor(Channel::Weather, legacy), legacy});
        return;
    }
    if (active_ || tick < limitUntil_) {
        workBackground(now);
        return;
    }
    if (requestHistoryPage())
        return;
    if (journeySelected() && tick >= journey_.due) {
        request({Channel::Journey, pathFor(Channel::Journey)});
    } else if (isGallery(selected_) && tick >= gallery_.due && !effectiveGalleryProviders().isEmpty()) {
        request({Channel::Gallery, pathFor(Channel::Gallery)});
    } else if (requestGalleryArtwork() || requestSatellite()) {
        return;
    } else if (!worker_.key.isEmpty()) {
        auto& state = workers_[worker_.key];
        if (tick < state.refresh.due) {
            workBackground(now);
            if (!active_)
                requestMarketFavorites();
            return;
        }
        const bool legacy = tick < state.legacyUntil;
        Request step{Channel::Worker, legacy ? worker_.legacyPath : worker_.path, legacy};
        step.route = worker_;
        if (state.model.isEmpty() && state.awaitingValidation.isEmpty())
            loadCache(step.path, state);
        if (step.path == state.validatorPath && !expires(state.model, now) &&
            !expires(state.awaitingValidation, now))
            step.validator = state.etag;
        request(step);
    } else {
        workBackground(now);
    }
}

QString SceneFeed::modelKey(Channel channel) const
{
    if (channel == Channel::SpaceAlerts)
        return spaceAlertKey;
    if (channel == Channel::WeatherAlerts)
        return weatherAlertKey;
    return channel == Channel::Astronomy ? astronomyKey : worker_.key;
}

void SceneFeed::workBackground(const QDateTime& now)
{
    workWeatherAlerts(now);
    workSpaceAlerts(now);
    workAstronomy(now);
}

void SceneFeed::workWeatherAlerts(const QDateTime& now)
{
    if (settings_["disasterLocationConsent"] != true)
        return;
    auto& state = workers_[weatherAlertKey];
    if (expires(state.model, now) && !expiredStatus(state.model)) {
        state.model = {{"status", "expired"}, {"fetchedAt", state.model.value("fetchedAt")}};
        service_.setSceneModel(weatherAlertKey, state.model);
    }
    const auto tick = elapsed_.elapsed();
    if (active_ || tick < limitUntil_ || tick < state.refresh.due)
        return;
    const auto route = workerScene(weatherAlertKey, now);
    Request step{Channel::WeatherAlerts, route.path};
    step.route = route;
    request(step);
}

void SceneFeed::workAstronomy(const QDateTime& now)
{
    if (!workers_.contains(astronomyKey) && settings_["themeMode"] != "auto")
        return;
    auto& state = workers_[astronomyKey];
    const auto fresh = solarModel(state.model, now);
    if (fresh["status"] == "expired" || expires(state.model, now)) {
        if (!expiredStatus(state.model)) {
            state.refresh.modelDiscarded();
            state.model = {{"status", "expired"}};
            service_.setSceneModel(astronomyKey, state.model);
        }
    }
    const auto tick = elapsed_.elapsed();
    if (settings_["themeMode"] != "auto" || worker_.key == astronomyKey || active_ ||
        tick < limitUntil_ || tick < state.refresh.due)
        return;
    const auto route = workerScene(astronomyKey, now);
    Request step{Channel::Astronomy, route.path};
    step.route = route;
    request(step);
}

void SceneFeed::expireRotationSignals(const QDateTime& now)
{
    if (rotationSignals_.isEmpty())
        return;
    const auto keys = rotationSignals_.keys();
    for (const auto& key : keys)
        if (expires(rotationSignals_.value(key).toObject(), now))
            rotationSignals_.remove(key);
    if (rotationSignals_.size() != keys.size())
        service_.setSceneModel("rotationSignals", rotationSignals_);
}

void SceneFeed::updateRotationSignal(const QString& key, const QJsonObject& model)
{
    static const QStringList retained{"transit", "infra", "infra-world", "space-weather", "outdoor-conditions"};
    if (!retained.contains(key))
        return;
    if (model["status"] != "ok" && model["status"] != "partial") {
        if (rotationSignals_.contains(key)) {
            rotationSignals_.remove(key);
            service_.setSceneModel("rotationSignals", rotationSignals_);
        }
        return;
    }
    const auto payload = model["payload"].toObject();
    QJsonObject data;
    if (key == "infra") {
        data["services"] = projectedRows(payload["services"].toArray(),
            {"eventId", "quality", "severity", "lastSuccess"}, 12);
    } else if (key == "infra-world") {
        data["events"] = projectedRows(payload["events"].toArray(),
            {"id", "severity", "endedAt", "updatedAt"}, 20);
    } else if (key == "transit") {
        const auto eventKeys = {"status", "kind", "updatedAt", "lastFetchedAt", "validUntil"};
        const auto routes = payload["region"].toObject()["routes"].toArray();
        QJsonArray local;
        for (const auto& value : routes) {
            const auto event = value.toObject()["event"].toObject();
            if (event.isEmpty())
                continue;
            local.append(QJsonObject{{"event", projected(event, eventKeys)}});
            if (local.size() == 12)
                break;
        }
        data["region"] = QJsonObject{{"routes", local}};
        data["favoriteEvents"] = projectedRows(payload["favoriteEvents"].toArray(), eventKeys, 12);
    } else if (key == "space-weather") {
        data["kp"] = projected(payload["kp"].toObject(), {"status", "kind", "value", "observed_at"});
        data["xray"] = projected(payload["xray"].toObject(), {"status", "flux_w_m2", "observed_at"});
    } else {
        const auto observed = payload["wbgt"].toObject()["observed"].toObject();
        data["wbgt"] = QJsonObject{{"observed", QJsonObject{
            {"value", observed.value("value")},
            {"meta", projected(observed["meta"].toObject(), {"status", "observedAt", "expiresAt"})},
        }}};
    }
    auto light = projected(model, {"status", "observedAt", "fetchedAt", "expiresAt"});
    light["payload"] = data;
    rotationSignals_[key] = light;
    service_.setSceneModel("rotationSignals", rotationSignals_);
}

void SceneFeed::workSpaceAlerts(const QDateTime& now)
{
    const bool selected = selected_ == spaceAlertKey || selected_ == "space-weather-alert-detail";
    if (!selected && settings_["spaceWeatherEnabled"] != true)
        return;
    auto& state = workers_[spaceAlertKey];
    if (expires(state.model, now) && !expiredStatus(state.model)) {
        state.model = {{"status", "expired"}, {"fetchedAt", state.model["fetchedAt"]}};
        state.etag.clear();
        service_.setSceneModel(spaceAlertKey, state.model);
    }
    const auto tick = elapsed_.elapsed();
    if (active_ || tick < limitUntil_ || tick < state.refresh.due)
        return;
    const auto route = workerScene(spaceAlertKey, now);
    Request step{Channel::SpaceAlerts, route.path};
    step.route = route;
    if (!expires(state.model, now) && !state.model.isEmpty())
        step.validator = state.etag;
    request(step);
}

void SceneFeed::request(Request step)
{
    const bool image = step.mime != "application/json";
    const qsizetype limit = image ? imageLimit : step.channel == Channel::SpaceAlerts ? spaceAlertLimit : jsonLimit;
    const auto relative = QUrl(step.path, QUrl::StrictMode);
    if (!relative.isValid() || !relative.isRelative() || !step.path.startsWith("/v") || !relative.host().isEmpty() ||
        relative.hasFragment()) {
        if (step.historyCursor.isEmpty())
            failed(step.channel, {}, "invalid_path");
        else
            failedHistoryPage({});
        return;
    }
    QNetworkRequest request(origin_.resolved(relative));
    request.setTransferTimeout(15000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    // Qt's backend need not read OpenSSL's SSL_CERT_FILE environment entry.
    // Trust that administrator-supplied bundle without disabling peer checks.
    const auto trustPath = qEnvironmentVariable("SSL_CERT_FILE");
    if (!trustPath.isEmpty()) {
        auto configuration = request.sslConfiguration();
        const auto additional = QSslCertificate::fromPath(trustPath);
        configuration.setCaCertificates(configuration.caCertificates() + additional);
        request.setSslConfiguration(configuration);
    }
    request.setRawHeader("Authorization", "Bearer " + token_);
    request.setRawHeader("Accept", step.mime);
    request.setRawHeader("Accept-Encoding", "identity");
    if (!step.validator.isEmpty())
        request.setRawHeader("If-None-Match", step.validator);
    // A selection change aborts the reply without a completion callback.
    // Reserve a deadline before dispatch so repeated navigation cannot
    // continuously restart a slow private request.
    if (!image && step.historyCursor.isEmpty() && (step.channel == Channel::Journey ||
        (step.channel == Channel::Worker && step.route.privateData && !step.route.selectionOnly))) {
        const auto minimum = step.route.key == "traffic" ? step.route.intervalMs : 60'000;
        schedule(step.channel).started(elapsed_.elapsed(), minimum);
    }
    QNetworkReply* reply = network_.get(request);
    active_ = reply;
    activeChannel_ = step.channel;
    activeGalleryArtwork_ = step.artworkId;
    activeMarketTicker_ = step.marketTicker;
    historyPageActive_ = !step.historyCursor.isEmpty();
    reply->setReadBufferSize(limit + 1);
    const auto buffer = std::make_shared<QByteArray>();
    const auto append = [reply, buffer, limit]() {
        const auto remaining = limit - buffer->size();
        const auto incoming = reply->read(remaining + 1);
        if (incoming.size() > remaining)
            return false;
        buffer->append(incoming);
        return true;
    };
    connect(reply, &QIODevice::readyRead, this, [reply, append] {
        if (!append()) {
            reply->setProperty("pixovueExceededLimit", true);
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, step, append, buffer] {
        const bool bounded = !reply->property("pixovueExceededLimit").toBool() && append();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto contentType = reply->rawHeader("Content-Type").split(';').first().trimmed().toLower();
        const auto retry = reply->rawHeader("Retry-After");
        active_ = nullptr;
        activeGalleryArtwork_.clear();
        activeMarketTicker_.clear();
        historyPageActive_ = false;
        if (!bounded) {
            if (step.historyCursor.isEmpty())
                failed(step.channel, {}, "response_too_large");
            else
                failedHistoryPage({});
        } else {
            receive(step, status, *buffer, contentType, retry, reply->error() == QNetworkReply::NoError,
                    reply->rawHeader("ETag"), reply->rawHeader("Cache-Control"));
        }
        reply->deleteLater();
    });
    // setTransferTimeout bounds inactivity. Also bound the total request time
    // for a server that streams tiny chunks indefinitely.
    QTimer::singleShot(20000, reply, [reply] {
        if (!reply->isFinished())
            reply->abort();
    });
}

void SceneFeed::receive(const Request& step, int status, const QByteArray& body, const QByteArray& contentType,
                        const QByteArray& retryAfter, bool successfulTransport, const QByteArray& etag,
                        const QByteArray& cacheControl)
{
    if ((status == 401 || status == 403) && scopedDisasterHistory(step.route.key)) {
        // History has an owner-only authorization boundary. A device token
        // can still be entitled to the other, general Worker feeds.
        publishWorker(statusModel("authentication"));
        completed(step.channel, 24 * 60 * 60'000);
        return;
    }
    if (status == 401 || status == 403) {
        authorized_ = false;
        clearCache();
        rotationSignals_ = {};
        service_.setSceneModel("rotationSignals", {});
        token_.clear();
        clearPersonal();
        for (auto it = workers_.cbegin(); it != workers_.cend(); ++it)
            service_.setSceneModel(it.key(), statusModel("authentication"));
        workers_.clear();
        publish(Channel::Gallery, statusModel("authentication"));
        publish(Channel::Weather, statusModel("authentication"));
        service_.setNetworkStatus("authentication");
        return;
    }
    if (step.channel == Channel::Weather && !step.legacy && oldWorker(status, body, contentType)) {
        weatherLegacyUntil_ = elapsed_.elapsed() + 6 * 60 * 60'000;
        request({Channel::Weather, pathFor(Channel::Weather, true), true});
        return;
    }
    if (step.channel == Channel::Worker && !step.legacy && !step.route.legacyPath.isEmpty() &&
        oldWorker(status, body, contentType)) {
        workers_[worker_.key].legacyUntil = elapsed_.elapsed() + 6 * 60 * 60'000;
        auto fallback = step;
        fallback.legacy = true;
        fallback.path = step.route.legacyPath;
        fallback.validator.clear();
        request(fallback);
        return;
    }
    if ((step.channel == Channel::Worker || step.channel == Channel::SpaceAlerts) &&
        status == 304 && successfulTransport && !step.validator.isEmpty() &&
        etag == step.validator && body.isEmpty()) {
        auto& state = workers_[modelKey(step.channel)];
        if (!state.awaitingValidation.isEmpty()) {
            auto validated = std::move(state.awaitingValidation);
            state.awaitingValidation = {};
            publishWorker(std::move(validated));
        }
        if (step.channel == Channel::Worker)
            expireWorker(QDateTime::currentDateTimeUtc());
        if (cacheControl.toLower().contains("no-store")) {
            updateCache(step, {}, state.model, {}, cacheControl);
            state.etag.clear();
        }
        completed(step.channel, step.channel == Channel::SpaceAlerts ? spaceAlertInterval : step.route.intervalMs);
        if (step.channel != Channel::SpaceAlerts)
            service_.setNetworkStatus("online");
        return;
    }
    if (status != 200 || !successfulTransport || contentType != step.mime) {
        if (!step.historyCursor.isEmpty()) {
            failedHistoryPage(retryAfter);
        } else if (status == 429 && !step.model.isEmpty()) {
            failed(step.channel, retryAfter, "rate_limited");
        } else if (!step.model.isEmpty()) {
            auto metadataOnly = step.model;
            metadataOnly["imageStatus"] = status == 404 ? "unavailable" : "unconfirmed";
            publish(step.channel, metadataOnly);
            completed(step.channel, step.channel == Channel::Worker ? step.route.intervalMs :
                      step.channel == Channel::Journey ? journeyInterval : galleryInterval);
        } else if (step.route.key == "news" && step.route.selectionOnly && status == 404) {
            publishWorker(statusModel("article_expired"));
            completed(step.channel, 24 * 60 * 60'000);
        } else {
            const auto reason = status == 429 ? QStringLiteral("rate_limited") :
                (step.channel == Channel::Worker && step.route.key == "markets" && status == 503
                    ? QStringLiteral("upstream_unavailable") : QStringLiteral("network"));
            failed(step.channel, retryAfter, reason);
        }
        return;
    }
    if (step.mime != "application/json") {
        const bool signature = step.mime == "image/jpeg" ? body.startsWith(QByteArray::fromHex("ffd8ff"))
                                                        : body.startsWith(QByteArray::fromHex("89504e470d0a1a0a"));
        const bool digestMatches = step.expectedDigest.isEmpty() ||
            QCryptographicHash::hash(body, QCryptographicHash::Sha256).toHex() == step.expectedDigest;
        const auto now = QDateTime::currentDateTimeUtc();
        auto model = step.model;
        const auto headerExpiry = cacheControlExpiry(cacheControl, now);
        const auto expiry = step.assetExpiry.isValid() && headerExpiry.isValid()
            ? std::min(step.assetExpiry, headerExpiry) : step.assetExpiry.isValid() ? step.assetExpiry : headerExpiry;
        if (signature && digestMatches && !expires(model, now) && (!expiry.isValid() || now < expiry)) {
            model.remove("imageStatus");
            if (expiry.isValid())
                model["assetExpiresAt"] = expiry.toUTC().toString(Qt::ISODate);
            const auto data = QString::fromLatin1("data:" + step.mime + ";base64," + body.toBase64());
            if (step.channel == Channel::Journey) {
                model["mapDataUrl"] = data;
            } else if (step.channel == Channel::Worker) {
                model["imageDataUrl"] = data;
            } else {
                auto works = model["artworks"].toArray();
                for (qsizetype index = 0; index < works.size(); ++index) {
                    auto item = works[index].toObject();
                    if (item["id"] == step.artworkId) {
                        item["imageDataUrl"] = data;
                        works[index] = item;
                        break;
                    }
                }
                model["artworks"] = works;
            }
        } else {
            model["imageStatus"] = "unconfirmed";
        }
        publish(step.channel, model);
        completed(step.channel, step.channel == Channel::Worker ? step.route.intervalMs :
                  step.channel == Channel::Journey ? journeyInterval : galleryInterval);
        return;
    }
    QJsonParseError error;
    const auto reply = QJsonDocument::fromJson(body, &error);
    if (error.error != QJsonParseError::NoError || !reply.isObject()) {
        if (step.historyCursor.isEmpty())
            failed(step.channel, retryAfter, "invalid_response");
        else
            failedHistoryPage(retryAfter);
        return;
    }
    const auto envelope = reply.object();
    if (step.channel == Channel::Worker) {
        receiveWorker(step, envelope, etag, retryAfter, cacheControl);
        return;
    }
    if (step.channel == Channel::MarketFavorites) {
        receiveMarketFavorites(step, envelope);
        return;
    }
    if (step.channel == Channel::WeatherAlerts) {
        if (settings_["disasterLocationConsent"] != true)
            return;
        auto model = normalizeWorkerScene(step.route, envelope, QDateTime::currentDateTimeUtc());
        if (model["status"] == "invalid") {
            failed(step.channel, {}, "invalid_response");
            return;
        }
        if (model["status"] == "stale")
            model.remove("payload");
        workers_[weatherAlertKey].model = model;
        service_.setSceneModel(weatherAlertKey, model);
        completed(step.channel, step.route.intervalMs);
        return;
    }
    if (step.channel == Channel::Astronomy) {
        const auto now = QDateTime::currentDateTimeUtc();
        auto model = solarModel(normalizeWorkerScene(step.route, envelope, now), now);
        if (model["status"] == "invalid") {
            failed(step.channel, {}, "invalid_response");
            return;
        }
        workers_[astronomyKey].model = model;
        service_.setSceneModel(astronomyKey, model);
        completed(step.channel, step.route.intervalMs);
        return;
    }
    if (step.channel == Channel::SpaceAlerts) {
        auto model = normalizeWorkerScene(step.route, envelope, QDateTime::currentDateTimeUtc());
        if (model["status"] == "invalid") {
            failed(step.channel, {}, "invalid_response");
            return;
        }
        auto& state = workers_[spaceAlertKey];
        state.etag = validEtag(etag) && !cacheControl.toLower().contains("no-store") ? etag : QByteArray{};
        state.model = std::move(model);
        service_.setSceneModel(spaceAlertKey, state.model);
        completed(step.channel, spaceAlertInterval);
        return;
    }
    service_.setNetworkStatus("online");
    if (step.channel == Channel::Weather) {
        const auto times = normalizeWorkerScene(WorkerScene{"weather", step.path}, envelope,
                                                QDateTime::currentDateTimeUtc());
        if (times["status"] == "invalid") {
            failed(step.channel, {}, "invalid_weather");
            return;
        }
        if (times["status"] == "expired") {
            publish(Channel::Weather, times);
            completed(step.channel, weatherInterval);
            return;
        }
        QString errorMessage;
        if (!service_.ingestWeather(envelope, &errorMessage)) {
            failed(step.channel, retryAfter, "invalid_weather");
            return;
        }
        weatherView_ = service_.snapshotState()["weather"].toObject();
        weatherView_["fetchedAt"] = envelope["fetchedAt"];
        weatherView_["expiresAt"] = envelope["expiresAt"];
        weatherView_["wireVersion"] = step.legacy ? 1 : 2;
        const auto incomingLocation = envelope["payload"].toObject()["location"].toObject();
        auto location = weatherView_["location"].toObject();
        location["observedAt"] = incomingLocation["observed_at"];
        static const QRegularExpression siteId("^[a-f0-9]{16}$");
        const auto site = incomingLocation["site_id"].toString();
        if (!step.legacy && siteId.match(site).hasMatch())
            location["siteId"] = site;
        weatherView_["location"] = location;
        service_.setSceneModel("weather", weatherView_);
        refreshIndoorComparison(QDateTime::currentDateTimeUtc());
        completed(step.channel, weatherInterval);
        if (!step.legacy && envelope["status"] == "unavailable")
            delayForUnavailable(weather_, retryAfter, weatherInterval);
        else
            weather_.quickRetries = 0;
        return;
    }

    const auto now = QDateTime::currentDateTimeUtc();
    auto model = step.channel == Channel::Journey ? normalizeJourney(envelope, now)
        : normalizeGallery(envelope, now, effectiveGalleryProviders(),
                           selectedExhibition() == "masterpieces" || selected_.startsWith("gallery-detail:"));
    publish(step.channel, model);
    if (model["status"] == "invalid") {
        failed(step.channel, {}, "invalid_response");
        return;
    }
    if (step.channel == Channel::Journey) {
        const auto asset = model["mapPath"].toString();
        // The map can still be in flight when the user leaves.
        completed(step.channel, journeyInterval);
        if (!asset.isEmpty())
            request({step.channel, asset, false, "image/png", model});
        return;
    }
    completed(step.channel, galleryInterval);
    const auto works = model["artworks"].toArray();
    if (!works.isEmpty()) {
        pendingGalleryArtwork_ = works.first().toObject()["id"].toString();
        requestGalleryArtwork();
    }
}

bool SceneFeed::requestGalleryArtwork()
{
    if (pendingGalleryArtwork_.isEmpty() || !isGallery(selected_) || gallerySelection_ != selected_ ||
        !canDisplay(galleryView_) || expires(galleryView_, QDateTime::currentDateTimeUtc()))
        return false;
    const auto selectedId = pendingGalleryArtwork_;
    pendingGalleryArtwork_.clear();
    const auto works = galleryView_["artworks"].toArray();
    for (const auto& value : works) {
        const auto item = value.toObject();
        if (item["id"] != selectedId)
            continue;
        const auto asset = item["imagePath"].toString();
        if (asset.isEmpty())
            return false;
        auto metadata = withoutGalleryImages(galleryView_);
        metadata["imageStatus"] = "loading";
        publish(Channel::Gallery, metadata);
        Request image{Channel::Gallery, asset, false, "image/jpeg", metadata};
        image.expectedDigest = asset.section('/', -1).section('.', 0, 0).toLatin1();
        image.artworkId = selectedId;
        request(image);
        return true;
    }
    return false;
}

void SceneFeed::publishWorker(QJsonObject model)
{
    if (worker_.key.isEmpty())
        return;
    auto& state = workers_[worker_.key];
    state.model = std::move(model);
    updateRotationSignal(worker_.key, state.model);
    service_.setSceneModel(worker_.key, state.model);
}

void SceneFeed::refreshIndoorComparison(const QDateTime& now)
{
    if (worker_.key != "indoor")
        return;
    auto model = workers_[worker_.key].model;
    if (!model["payload"].isObject())
        return;
    auto payload = model["payload"].toObject();
    auto result = indoorComparison(model, weatherView_, settings_, now);
    if (payload["comparison"] == result)
        return;
    payload["comparison"] = std::move(result);
    model["payload"] = payload;
    publishWorker(std::move(model));
}

void SceneFeed::expireWorker(const QDateTime& now)
{
    if (worker_.key.isEmpty())
        return;
    const auto& state = workers_[worker_.key];
    if (expires(state.model, now) && !expiredStatus(state.model)) {
        workers_[worker_.key].refresh.modelDiscarded();
        auto model = state.model;
        model["status"] = "expired";
        model.remove("payload");
        model.remove("points");
        model.remove("imageDataUrl");
        model.remove("nictReport");
        model.remove("paginationStatus");
        model.remove("historyPageCount");
        workers_[worker_.key].etag.clear();
        publishWorker(std::move(model));
        return;
    }
    const auto assetEnd = QDateTime::fromString(state.model["assetExpiresAt"].toString(), Qt::ISODate);
    if (state.model.contains("imageDataUrl") && assetEnd.isValid() && now >= assetEnd) {
        auto model = state.model;
        model.remove("imageDataUrl");
        model["imageStatus"] = "expired";
        publishWorker(std::move(model));
    }
}

void SceneFeed::delayForUnavailable(Schedule& state, const QByteArray& retryAfter, qint64 normalMs,
                                    bool retryWithoutHeader)
{
    const auto seconds = retrySeconds(retryAfter);
    const auto tick = elapsed_.elapsed();
    if (seconds > 0) {
        const auto delaySeconds = std::max<qint64>(seconds, 5);
        if (delaySeconds * 1000 < normalMs && state.quickRetries >= 2) {
            state.quickRetries = 0;
            return;
        }
        state.quickRetries = delaySeconds * 1000 < normalMs ? state.quickRetries + 1 : 0;
        state.due = tick + delaySeconds * 1000;
        return;
    }
    if (!retryWithoutHeader || state.quickRetries >= 2) {
        state.quickRetries = 0;
        return;
    }
    const auto delaySeconds = 30LL << state.quickRetries;
    if (delaySeconds * 1000 >= normalMs) {
        state.quickRetries = 0;
        return;
    }
    ++state.quickRetries;
    state.due = tick + delaySeconds * 1000;
}

void SceneFeed::receiveWorker(const Request& step, const QJsonObject& response, const QByteArray& etag,
                              const QByteArray& retryAfter, const QByteArray& cacheControl)
{
    const auto now = QDateTime::currentDateTimeUtc();
    auto model = normalizeWorkerScene(step.route, response, now);
    if (!step.historyCursor.isEmpty()) {
        receiveHistoryPage(step, model);
        return;
    }
    if (scopedDisasterHistory(step.route.key)) {
        historyCursors_.clear();
        historyRetryAt_ = 0;
    }
    if (step.route.key == astronomyKey)
        model = solarModel(std::move(model), now);
    if (model["status"] == "invalid") {
        failed(Channel::Worker, {}, "invalid_response");
        return;
    }
    service_.setNetworkStatus("online");
    auto& state = workers_[worker_.key];
    state.etag = validEtag(etag) && !cacheControl.toLower().contains("no-store") ? etag : QByteArray{};
    state.awaitingValidation = {};
    state.validatorPath = step.path;
    if (worker_.key == "markets" && canDisplay(model) && state.model.contains("favoritesReceivedAt")) {
        const auto previous = state.model["payload"].toObject();
        auto payload = model["payload"].toObject();
        payload["favorites"] = previous["favorites"];
        model["payload"] = payload;
        model["favoritesReceivedAt"] = state.model["favoritesReceivedAt"];
        model["favoritesStatus"] = state.model["favoritesStatus"];
    }
    if (worker_.key == "indoor" && model["payload"].isObject()) {
        auto payload = model["payload"].toObject();
        payload["comparison"] = indoorComparison(model, weatherView_, settings_, now);
        model["payload"] = payload;
    }
    updateCache(step, response, model, state.etag, cacheControl);
    publishWorker(model);

    qint64 interval = step.route.intervalMs;
    if (scopedDisasterHistory(step.route.key))
        interval = 60'000;
    if (step.route.key == "news" && step.route.selectionOnly) {
        // A deliberate page selection may read Sifto directly. Stay on this
        // response until another page is requested or its original expiry.
        interval = 24 * 60 * 60'000;
    } else if (step.route.key == "traffic") {
        const auto next = QDateTime::fromString(response["next_fetch_at"].toString(), Qt::ISODate);
        if (next.isValid())
            interval = std::clamp<qint64>(now.msecsTo(next), 30 * 60'000, 24 * 60 * 60'000);
    } else if (step.route.key == "markets") {
        interval = std::max<qint64>(interval, response["poll_s"].toInt() * 1000LL);
    }
    completed(Channel::Worker, interval);
    if (step.route.key == "outdoor-conditions" && model["status"] == "unavailable") {
        delayForUnavailable(state.refresh, retryAfter, interval, true);
        addRetryAt(state.model, state.refresh, elapsed_.elapsed(), limitUntil_);
        service_.setSceneModel(worker_.key, state.model);
    } else {
        state.refresh.quickRetries = 0;
    }

}

void SceneFeed::selectHistoryPage(const QString& key)
{
    if (!authorized_ || !elapsed_.isValid() || selected_ != key || worker_.key != key ||
        settings_["disasterLocationConsent"] != true || historyPageActive_ || !pendingHistoryKey_.isEmpty() ||
        elapsed_.elapsed() < historyRetryAt_)
        return;
    auto model = workers_[key].model;
    const auto now = QDateTime::currentDateTimeUtc();
    const auto cursor = model["payload"].toObject()["nextCursor"].toString();
    if (!canDisplay(model) || expires(model, now) || !validHistoryCursor(cursor) ||
        historyCursors_.contains(cursor) || model["historyPageCount"].toInt(1) >= historyPageLimit)
        return;
    pendingHistoryKey_ = key;
    pendingHistoryCursor_ = cursor;
    model["paginationStatus"] = "loading";
    publishWorker(std::move(model));
    work();
}

bool SceneFeed::requestHistoryPage()
{
    if (pendingHistoryKey_.isEmpty())
        return false;
    const auto key = pendingHistoryKey_;
    const auto requestedCursor = pendingHistoryCursor_;
    pendingHistoryKey_.clear();
    pendingHistoryCursor_.clear();
    if (selected_ != key || worker_.key != key || settings_["disasterLocationConsent"] != true)
        return false;
    const auto model = workers_[key].model;
    const auto now = QDateTime::currentDateTimeUtc();
    const auto cursor = model["payload"].toObject()["nextCursor"].toString();
    if (!canDisplay(model) || expires(model, now) || cursor != requestedCursor || !validHistoryCursor(cursor) ||
        historyCursors_.contains(cursor) || model["historyPageCount"].toInt(1) >= historyPageLimit)
        return false;
    Request step{Channel::Worker, worker_.path + "&cursor=" + cursor};
    step.route = worker_;
    step.historyCursor = cursor;
    request(step);
    return true;
}

void SceneFeed::failedHistoryPage(const QByteArray& retryAfter)
{
    if (!scopedDisasterHistory(worker_.key) || selected_ != worker_.key || settings_["disasterLocationConsent"] != true)
        return;
    auto model = workers_[worker_.key].model;
    if (!canDisplay(model) || expires(model, QDateTime::currentDateTimeUtc()))
        return;
    historyRetryAt_ = elapsed_.elapsed() + std::max<qint64>(5, retrySeconds(retryAfter)) * 1000;
    model["paginationStatus"] = "unavailable";
    publishWorker(std::move(model));
}

void SceneFeed::receiveHistoryPage(const Request& step, const QJsonObject& page)
{
    if (selected_ != step.route.key || worker_.key != step.route.key || settings_["disasterLocationConsent"] != true)
        return;
    auto model = workers_[worker_.key].model;
    auto payload = model["payload"].toObject();
    const auto extra = page["payload"].toObject();
    const auto expiry = QDateTime::fromString(model["expiresAt"].toString(), Qt::ISODate);
    const auto newExpiry = QDateTime::fromString(page["expiresAt"].toString(), Qt::ISODate);
    const auto now = QDateTime::currentDateTimeUtc();
    if (!canDisplay(model) || !canDisplay(page) || !expiry.isValid() || !newExpiry.isValid() ||
        now >= expiry || now >= newExpiry || payload["nextCursor"] != step.historyCursor ||
        payload["asOf"] != extra["asOf"] || payload["kind"] != extra["kind"] || payload["days"] != extra["days"]) {
        failedHistoryPage({});
        return;
    }

    const bool tsunami = worker_.key == "tsunami-history";
    const qsizetype maxItems = tsunami ? 30 : 60;
    auto items = payload["items"].toArray();
    const auto previousSize = items.size();
    QSet<QString> seen;
    for (const auto& value : items)
        seen.insert(historyIdentity(value.toObject(), tsunami));

    bool truncated = false;
    for (const auto& value : extra["items"].toArray()) {
        const auto id = historyIdentity(value.toObject(), tsunami);
        if (id.isEmpty() || seen.contains(id))
            continue;
        if (items.size() == maxItems) {
            truncated = true;
            break;
        }
        seen.insert(id);
        items.append(value);
    }
    payload["items"] = items;
    while (items.size() > previousSize && QJsonDocument(payload).toJson(QJsonDocument::Compact).size() > historySizeLimit) {
        items.removeLast();
        payload["items"] = items;
        truncated = true;
    }

    if (payload["coverage"] != "unknown" && extra["coverage"] == "unknown")
        payload["coverage"] = "unknown";
    else if (payload["coverage"] == "complete" && extra["coverage"] == "partial")
        payload["coverage"] = "partial";
    if (payload["coverage"] != "complete")
        model["status"] = "partial";

    historyCursors_.insert(step.historyCursor);
    historyRetryAt_ = 0;
    auto next = extra["nextCursor"].toString();
    const auto pageCount = model["historyPageCount"].toInt(1) + 1;
    const bool capped = truncated || ((pageCount >= historyPageLimit || items.size() >= maxItems) && !next.isEmpty());
    if (capped || items.size() == previousSize || !validHistoryCursor(next) || historyCursors_.contains(next))
        next.clear();
    payload["nextCursor"] = next.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(next);
    model["historyPageCount"] = pageCount;
    model["paginationStatus"] = capped ? "limit" : next.isEmpty() ? "complete" : "ready";
    model["payload"] = payload;
    model["expiresAt"] = std::min(expiry, newExpiry).toUTC().toString(Qt::ISODate);
    publishWorker(std::move(model));
}

bool SceneFeed::requestMarketFavorites()
{
    if (worker_.key != "markets")
        return false;
    const auto& board = workers_[worker_.key].model;
    const auto now = QDateTime::currentDateTimeUtc();
    if (!canDisplay(board) || expires(board, now))
        return false;
    const auto tick = elapsed_.elapsed();
    if (tick < marketFavorites_.due && (pendingMarketTicker_.isEmpty() || marketFavorites_.failures > 0))
        return false;
    Request step{Channel::MarketFavorites, "/v1/favorites/summary"};
    if (!pendingMarketTicker_.isEmpty() &&
        board["payload"].toObject()["favorites"].isArray()) {
        step.marketTicker = pendingMarketTicker_;
        step.path = "/v1/favorites/" + pendingMarketTicker_;
        pendingMarketTicker_.clear();
    }
    request(step);
    return true;
}

void SceneFeed::receiveMarketFavorites(const Request& step, const QJsonObject& response)
{
    if (worker_.key != "markets")
        return;
    const auto now = QDateTime::currentDateTimeUtc();
    auto board = workers_[worker_.key].model;
    if (!canDisplay(board) || expires(board, now))
        return;
    auto payload = board["payload"].toObject();
    if (step.marketTicker.isEmpty()) {
        QJsonArray favorites;
        if (!normalizeMarketFavorites(response, now, favorites)) {
            failed(step.channel, {}, "invalid_response");
            return;
        }
        QJsonObject previousChart;
        for (const auto& item : payload["favorites"].toArray()) {
            const auto row = item.toObject();
            const auto fetched = QDateTime::fromString(row["seriesFetchedAt"].toString(), Qt::ISODate);
            if (row["series"].isArray() && fetched.isValid() && fetched <= now && fetched.secsTo(now) < 1800) {
                previousChart = row;
                break;
            }
        }
        for (qsizetype index = 0; !previousChart.isEmpty() && index < favorites.size(); ++index) {
            auto row = favorites[index].toObject();
            if (row["ticker"] == previousChart["ticker"] && row["day"] == previousChart["day"]) {
                row["series"] = previousChart.value("series");
                row["seriesFetchedAt"] = previousChart.value("seriesFetchedAt");
                favorites[index] = row;
                break;
            }
        }
        payload["favorites"] = favorites;
        board["favoritesReceivedAt"] = now.toString(Qt::ISODate);
        board["favoritesStatus"] = "ok";
        completed(step.channel, marketFavoritesInterval);
    } else {
        const auto chart = normalizeMarketFavoriteQuote(response, step.marketTicker, now);
        if (chart.isEmpty()) {
            failed(step.channel, {}, "invalid_response");
            return;
        }
        auto favorites = payload["favorites"].toArray();
        for (qsizetype index = 0; index < favorites.size(); ++index) {
            auto row = favorites[index].toObject();
            row.remove("series");
            row.remove("seriesFetchedAt");
            if (row["ticker"] == step.marketTicker && row["day"] == chart["day"]) {
                row["series"] = chart["series"];
                row["seriesFetchedAt"] = chart["fetched_at"];
            }
            favorites[index] = row;
        }
        payload["favorites"] = favorites;
        board["favoritesStatus"] = "ok";
        marketFavorites_.failures = 0;
    }
    board["payload"] = payload;
    publishWorker(std::move(board));
}

void SceneFeed::expireMarketFavorites(const QDateTime& now)
{
    if (worker_.key != "markets")
        return;
    auto board = workers_[worker_.key].model;
    const auto received = QDateTime::fromString(board["favoritesReceivedAt"].toString(), Qt::ISODate);
    if (!received.isValid() || received.secsTo(now) < marketFavoritesInterval / 1000)
        return;
    auto payload = board["payload"].toObject();
    if (payload.isEmpty())
        return;
    payload.remove("favorites");
    board["payload"] = payload;
    board.remove("favoritesReceivedAt");
    board["favoritesStatus"] = "expired";
    publishWorker(std::move(board));
}

bool SceneFeed::requestSatellite()
{
    if (worker_.key != "earth" || !(selected_ == "satellite" || selected_ == "satellite-detail") ||
        satelliteDue_ > elapsed_.elapsed())
        return false;
    const auto& model = workers_[worker_.key].model;
    if (!canDisplay(model) || model.contains("imageDataUrl"))
        return false;
    const auto now = QDateTime::currentDateTimeUtc();
    const auto satellite = model["payload"].toObject()["satellite"].toObject();
    const auto deadline = QDateTime::fromString(satellite["expires_at"].toString(), Qt::ISODate);
    const auto id = satellite["asset_id"].toString();
    static const QRegularExpression digest("^[a-f0-9]{64}$");
    if ((satellite["status"] != "fresh" && satellite["status"] != "stale") ||
        !deadline.isValid() || deadline <= now || !digest.match(id).hasMatch())
        return false;
    satelliteDue_ = elapsed_.elapsed() + 5 * 60'000;
    Request image{Channel::Worker, "/v1/pixovue/earth/assets/" + id + ".png", false, "image/png", model};
    image.route = worker_;
    image.assetExpiry = deadline;
    image.expectedDigest = id.toLatin1();
    request(image);
    return true;
}

SceneFeed::~SceneFeed()
{
    if (!cache_.isValid())
        return;
    const auto name = cache_.connectionName();
    cache_.close();
    cache_ = QSqlDatabase{};
    QSqlDatabase::removeDatabase(name);
}

void SceneFeed::openCache()
{
    cacheScope_ = QCryptographicHash::hash(origin_.toEncoded() + QByteArray(1, '\0') + token_,
                                          QCryptographicHash::Sha256).toHex();
    cache_ = QSqlDatabase::addDatabase("QSQLITE", "pixovue-scene-cache");
    cache_.setDatabaseName(service_.databasePath());
    cache_.setConnectOptions("QSQLITE_BUSY_TIMEOUT=100");
    if (!cache_.open())
        return;
    QSqlQuery query(cache_);
    if (!query.exec("CREATE TABLE IF NOT EXISTS worker_scene_cache ("
                    "path TEXT PRIMARY KEY, scope TEXT NOT NULL, etag BLOB NOT NULL, "
                    "expiry INTEGER NOT NULL, response BLOB NOT NULL)")) {
        cache_.close();
        return;
    }
    query.prepare("DELETE FROM worker_scene_cache WHERE scope <> ? OR expiry <= ?");
    query.addBindValue(cacheScope_);
    query.addBindValue(QDateTime::currentSecsSinceEpoch());
    query.exec();
}

void SceneFeed::loadCache(const QString& path, WorkerState& state)
{
    if (!cache_.isOpen() || worker_.privateData)
        return;
    QSqlQuery query(cache_);
    query.prepare("SELECT etag, response FROM worker_scene_cache WHERE path = ? AND scope = ? AND expiry > ?");
    query.addBindValue(path);
    query.addBindValue(cacheScope_);
    const auto now = QDateTime::currentDateTimeUtc();
    query.addBindValue(now.toSecsSinceEpoch());
    if (!query.exec() || !query.next())
        return;
    const auto etag = query.value(0).toByteArray();
    const auto response = query.value(1).toByteArray();
    if (!validEtag(etag) || response.size() > jsonLimit)
        return;
    auto model = normalizeWorkerScene(worker_, QJsonDocument::fromJson(response).object(), now);
    if (!canDisplay(model) || expires(model, now))
        return;
    state.awaitingValidation = std::move(model);
    state.etag = etag;
    state.validatorPath = path;
}

void SceneFeed::updateCache(const Request& step, const QJsonObject& response, const QJsonObject& model,
                            const QByteArray& etag, const QByteArray& cacheControl)
{
    if (!cache_.isOpen())
        return;
    // These routes describe externally published observations. All account,
    // device location, media, licensed traffic and notification data stay out.
    static const QStringList publicModels{"earth", "infra", "infra-world", "space-weather"};
    if (!publicModels.contains(step.route.key))
        return;
    QSqlQuery query(cache_);
    const auto policy = cacheControl.toLower().split(',');
    const auto expiry = QDateTime::fromString(model["expiresAt"].toString(), Qt::ISODate);
    const auto now = QDateTime::currentDateTimeUtc();
    if (cacheControl.toLower().contains("no-store") || !validEtag(etag) ||
        !canDisplay(model) || !expiry.isValid() || expiry <= now) {
        query.prepare("DELETE FROM worker_scene_cache WHERE path = ? AND scope = ?");
        query.addBindValue(step.path);
        query.addBindValue(cacheScope_);
    } else if (policy.contains(" no-cache") || policy.contains("no-cache")) {
        query.prepare("INSERT OR REPLACE INTO worker_scene_cache(path, scope, etag, expiry, response) "
                      "VALUES (?, ?, ?, ?, ?)");
        query.addBindValue(step.path);
        query.addBindValue(cacheScope_);
        query.addBindValue(etag);
        query.addBindValue(expiry.toSecsSinceEpoch());
        query.addBindValue(QJsonDocument(response).toJson(QJsonDocument::Compact));
    } else {
        return;
    }
    query.exec();
}

void SceneFeed::clearCache()
{
    if (!cache_.isOpen())
        return;
    QSqlQuery query(cache_);
    query.prepare("DELETE FROM worker_scene_cache WHERE scope = ?");
    query.addBindValue(cacheScope_);
    query.exec();
}


void SceneFeed::publish(Channel channel, QJsonObject model)
{
    if (channel == Channel::Journey)
        service_.setSceneModel("journey", journeyView_ = std::move(model));
    else if (channel == Channel::Worker)
        publishWorker(std::move(model));
    else if (channel == Channel::Gallery) {
        gallerySelection_ = selected_;
        service_.setSceneModel("gallery", galleryView_ = std::move(model));
    }
    else
        service_.setSceneModel("weather", weatherView_ = std::move(model));
}

void SceneFeed::failed(Channel channel, const QByteArray& retryAfter, QString reason)
{
    auto& state = schedule(channel);
    state.rateLimited = reason == "rate_limited";
    state.failures = std::min(state.failures + 1, 8);
    const auto retry = retrySeconds(retryAfter);
    const auto delaySeconds = retry > 0 ? std::max<qint64>(retry, 30)
                                       : std::min<qint64>(30LL << (state.failures - 1), 900);
    state.due = elapsed_.elapsed() + delaySeconds * 1000 + QRandomGenerator::global()->bounded(3000);
    if (channel == Channel::WeatherAlerts) {
        auto& alerts = workers_[weatherAlertKey].model;
        alerts = statusModel(reason);
        service_.setSceneModel(weatherAlertKey, alerts);
        return;
    }
    if (channel == Channel::Astronomy) {
        auto& astronomy = workers_[astronomyKey].model;
        if (!canDisplay(astronomy) || expires(astronomy, QDateTime::currentDateTimeUtc())) {
            astronomy = statusModel(reason);
            service_.setSceneModel(astronomyKey, astronomy);
        }
        return;
    }
    if (channel == Channel::MarketFavorites) {
        auto board = workers_[worker_.key].model;
        if (canDisplay(board)) {
            board["favoritesStatus"] = reason;
            publishWorker(std::move(board));
        }
        return;
    }
    if (channel == Channel::SpaceAlerts) {
        auto& space = workers_[spaceAlertKey];
        space.etag.clear();
        space.model = statusModel(reason);
        service_.setSceneModel(spaceAlertKey, space.model);
        return;
    }
    if (reason == "rate_limited" && !(channel == Channel::Worker && worker_.key == "traffic"))
        limitUntil_ = std::max(limitUntil_, state.due);
    const bool trafficRateLimit = reason == "rate_limited" && channel == Channel::Worker && worker_.key == "traffic";
    if (reason == "network" || (reason == "rate_limited" && !trafficRateLimit))
        service_.setNetworkStatus(reason);
    if (channel == Channel::Worker) {
        auto& current = workers_[worker_.key];
        if (worker_.privateData || current.model.isEmpty() || expires(current.model, QDateTime::currentDateTimeUtc())) {
            current.etag.clear();
            auto model = statusModel(reason);
            if (worker_.key == "traffic" || worker_.key == "outdoor-conditions" ||
                (worker_.key == "markets" && reason == "upstream_unavailable"))
                addRetryAt(model, state, elapsed_.elapsed(), limitUntil_);
            publishWorker(std::move(model));
        }
        return;
    }
    if (channel == Channel::Journey) {
        clearPersonal();
        service_.setSceneModel("journey", statusModel(reason));
    }
    else if (channel == Channel::Gallery && galleryView_.isEmpty())
        publish(channel, statusModel(reason));
    else if (channel == Channel::Weather && weatherView_.isEmpty())
        publish(channel, statusModel(reason));
}

void SceneFeed::completed(Channel channel, qint64 delayMs)
{
    // Only a successfully displayed feed may be replaced sooner when
    // discarded or expired. Keep explicit poll, page and denial deadlines.
    const bool replaceable = channel == Channel::Journey ? canDisplay(journeyView_) :
        channel == Channel::Astronomy ? canDisplay(workers_[astronomyKey].model) :
        channel == Channel::Worker && !worker_.selectionOnly && worker_.key != "traffic" &&
            worker_.key != "markets" && canDisplay(workers_[worker_.key].model);
    schedule(channel).completed(elapsed_.elapsed(), delayMs, replaceable);
}

void SceneFeed::clearPersonal()
{
    journeyView_ = {};
    service_.setSceneModel("journey", statusModel("unconfirmed"));
}

} // namespace pixovue::linuxapp
