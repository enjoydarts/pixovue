#include "SceneFeed.hpp"

#include "SceneContracts.hpp"
#include "core/service.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSslCertificate>
#include <QSslConfiguration>

#include <algorithm>
#include <memory>

namespace pixovue::linuxapp {
namespace {

constexpr qsizetype jsonLimit = 64 * 1024;
constexpr qsizetype imageLimit = 512 * 1024;
constexpr qint64 weatherInterval = 30 * 60'000;
constexpr qint64 journeyInterval = 5 * 60'000;
constexpr qint64 galleryInterval = 15 * 60'000;
constexpr qint64 boundedRetryMaxSeconds = 900;

bool expires(const QJsonObject& model, const QDateTime& now)
{
    const auto end = QDateTime::fromString(model["expiresAt"].toString(), Qt::ISODate);
    return end.isValid() && now >= end;
}

bool expiredStatus(const QJsonObject& model)
{
    return model["status"] == "expired";
}

bool isGallery(const QString& scene)
{
    return scene == "gallery" || scene == "gallery-masterpieces" ||
        scene.startsWith("gallery-detail:");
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

} // namespace

SceneFeed::SceneFeed(core::Service& service, const QUrl& origin, const QString& credentialPath, QObject* parent)
    : QObject(parent), service_(service), origin_(origin), token_(loadToken(credentialPath))
{
    connect(&timer_, &QTimer::timeout, this, &SceneFeed::work);
    connect(&service_, &core::Service::sceneSelected, this, &SceneFeed::select);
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
    elapsed_.start();
    timer_.start(1000);
    work();
}

SceneFeed::Schedule& SceneFeed::schedule(Channel channel)
{
    if (channel == Channel::Gallery)
        return gallery_;
    if (channel == Channel::Journey)
        return journey_;
    return weather_;
}

QString SceneFeed::pathFor(Channel channel, bool legacy) const
{
    if (channel == Channel::Journey)
        return "/v2/pixovue/scenes/journey";
    if (channel == Channel::Gallery) {
        const auto artwork = selected_.startsWith("gallery-detail:") ? selected_.mid(15) : QString{};
        return galleryPath("fine-art", {}, selected_ == "gallery-masterpieces" ? "masterpieces" : QString{}, artwork);
    }
    return legacy ? "/v1/pixovue/scenes/weather" : "/v2/pixovue/scenes/weather";
}

void SceneFeed::select(const QString& sceneId)
{
    if (selected_ == sceneId)
        return;
    const bool galleryChanged = isGallery(sceneId) && isGallery(selected_);
    const auto previous = selected_;
    selected_ = sceneId;
    if (active_ && ((activeChannel_ == Channel::Gallery && (galleryChanged || !isGallery(sceneId))) ||
                    (activeChannel_ == Channel::Journey && sceneId != "journey"))) {
        disconnect(active_, nullptr, this, nullptr);
        active_->abort();
        active_->deleteLater();
        active_ = nullptr;
    }
    if (previous == "journey" && sceneId != "journey") {
        auto summary = journeyView_;
        summary.remove("mapDataUrl");
        service_.setSceneModel("journey", summary);
    }
    if (sceneId == "journey" && !expires(journeyView_, QDateTime::currentDateTimeUtc()) && !journeyView_.isEmpty())
        service_.setSceneModel("journey", journeyView_);
    if (isGallery(previous) && !isGallery(sceneId)) {
        auto summary = galleryView_;
        auto works = summary["artworks"].toArray();
        if (!works.isEmpty()) {
            auto first = works[0].toObject();
            first.remove("imageDataUrl");
            works[0] = first;
            summary["artworks"] = works;
        }
        service_.setSceneModel("gallery", summary);
    }
    if (isGallery(sceneId) && sceneId == gallerySelection_ && !galleryView_.isEmpty() &&
        !expires(galleryView_, QDateTime::currentDateTimeUtc()))
        service_.setSceneModel("gallery", galleryView_);
    else if (isGallery(sceneId) && gallerySelection_ != sceneId)
        service_.setSceneModel("gallery", statusModel("awaiting_selection"));
    if (isGallery(sceneId) && gallerySelection_ != sceneId && elapsed_.isValid() && gallery_.failures == 0)
        gallery_.due = std::min(gallery_.due, elapsed_.elapsed() + 5000);
    work();
}

void SceneFeed::work()
{
    if (!elapsed_.isValid() || !authorized_)
        return;
    const auto now = QDateTime::currentDateTimeUtc();
    if (expires(galleryView_, now) && !expiredStatus(galleryView_))
        publish(Channel::Gallery, {{"status", "expired"}});
    if (expires(journeyView_, now) && !expiredStatus(journeyView_))
        publish(Channel::Journey, {{"status", "expired"}});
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
    if (active_)
        return;
    const auto tick = elapsed_.elapsed();
    if (tick >= weather_.due) {
        const bool legacy = tick < weatherLegacyUntil_;
        request({Channel::Weather, pathFor(Channel::Weather, legacy), legacy});
    } else if (selected_ == "journey" && tick >= journey_.due) {
        request({Channel::Journey, pathFor(Channel::Journey)});
    } else if (isGallery(selected_) && tick >= gallery_.due) {
        request({Channel::Gallery, pathFor(Channel::Gallery)});
    }
}

void SceneFeed::request(Request step)
{
    const bool image = step.mime != "application/json";
    const qsizetype limit = image ? imageLimit : jsonLimit;
    const auto relative = QUrl(step.path, QUrl::StrictMode);
    if (!relative.isValid() || !relative.isRelative() || !step.path.startsWith("/v")) {
        failed(step.channel, {}, "invalid_path");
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
    QNetworkReply* reply = network_.get(request);
    active_ = reply;
    activeChannel_ = step.channel;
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
        if (!bounded)
            failed(step.channel, {}, "response_too_large");
        else
            receive(step, status, *buffer, contentType, retry, reply->error() == QNetworkReply::NoError);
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
                        const QByteArray& retryAfter, bool successfulTransport)
{
    if (status == 401 || status == 403) {
        authorized_ = false;
        token_.clear();
        clearPersonal();
        publish(Channel::Gallery, statusModel("authentication"));
        publish(Channel::Weather, statusModel("authentication"));
        service_.setNetworkStatus("authentication");
        return;
    }
    if (step.channel == Channel::Weather && !step.legacy && status == 404 &&
        QJsonDocument::fromJson(body).object() == QJsonObject{{"error", "not_found"}}) {
        weatherLegacyUntil_ = elapsed_.elapsed() + 6 * 60 * 60'000;
        request({Channel::Weather, pathFor(Channel::Weather, true), true});
        return;
    }
    if (status != 200 || !successfulTransport || contentType != step.mime) {
        if (!step.model.isEmpty()) {
            auto metadataOnly = step.model;
            metadataOnly["imageStatus"] = status == 404 ? "unavailable" : "unconfirmed";
            publish(step.channel, metadataOnly);
            completed(step.channel, step.channel == Channel::Journey ? journeyInterval : galleryInterval);
        } else {
            failed(step.channel, retryAfter, status == 429 ? "rate_limited" : "network");
        }
        return;
    }
    if (step.mime != "application/json") {
        const bool validImage = step.mime == "image/jpeg" ? body.startsWith(QByteArray::fromHex("ffd8ff"))
                                                        : body.startsWith(QByteArray::fromHex("89504e470d0a1a0a"));
        auto model = step.model;
        if (validImage && !expires(model, QDateTime::currentDateTimeUtc())) {
            const auto data = QString::fromLatin1("data:" + step.mime + ";base64," + body.toBase64());
            if (step.channel == Channel::Journey) {
                model["mapDataUrl"] = data;
            } else {
                auto works = model["artworks"].toArray();
                if (!works.isEmpty()) {
                    auto first = works[0].toObject();
                    first["imageDataUrl"] = data;
                    works[0] = first;
                    model["artworks"] = works;
                }
            }
        }
        publish(step.channel, model);
        completed(step.channel, step.channel == Channel::Journey ? journeyInterval : galleryInterval);
        return;
    }
    QJsonParseError error;
    const auto reply = QJsonDocument::fromJson(body, &error);
    if (error.error != QJsonParseError::NoError || !reply.isObject()) {
        failed(step.channel, retryAfter, "invalid_response");
        return;
    }
    const auto envelope = reply.object();
    service_.setNetworkStatus("online");
    if (step.channel == Channel::Weather) {
        QString errorMessage;
        if (!service_.ingestWeather(envelope, &errorMessage)) {
            failed(step.channel, retryAfter, "invalid_weather");
            return;
        }
        weatherView_ = service_.snapshotState()["weather"].toObject();
        weatherView_["fetchedAt"] = envelope["fetchedAt"];
        weatherView_["expiresAt"] = envelope["expiresAt"];
        completed(step.channel, weatherInterval);
        bool delayValid = false;
        const int seconds = retryAfter.toInt(&delayValid);
        if (envelope["status"] == "unavailable" && delayValid)
            weather_.due = elapsed_.elapsed() + std::clamp(seconds, 30, 900) * 1000LL;
        return;
    }

    const auto now = QDateTime::currentDateTimeUtc();
    auto model = step.channel == Channel::Journey ? normalizeJourney(envelope, now)
        : normalizeGallery(envelope, now, {}, selected_ != "gallery");
    publish(step.channel, model);
    if (model["status"] == "invalid") {
        failed(step.channel, {}, "invalid_response");
        return;
    }
    QString asset;
    if (step.channel == Channel::Journey) {
        asset = model["mapPath"].toString();
    } else {
        const auto works = model["artworks"].toArray();
        if (!works.isEmpty())
            asset = works.first().toObject()["imagePath"].toString();
    }
    if (!asset.isEmpty()) {
        const QByteArray mime = step.channel == Channel::Journey ? "image/png" : "image/jpeg";
        request({step.channel, asset, false, mime, model});
    } else {
        completed(step.channel, step.channel == Channel::Journey ? journeyInterval : galleryInterval);
    }
}

void SceneFeed::publish(Channel channel, QJsonObject model)
{
    if (channel == Channel::Journey)
        service_.setSceneModel("journey", journeyView_ = std::move(model));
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
    state.failures = std::min(state.failures + 1, 8);
    bool explicitDelay = false;
    const auto retry = retryAfter.toInt(&explicitDelay);
    const auto delaySeconds = explicitDelay ? std::clamp<qint64>(retry, 30, boundedRetryMaxSeconds)
                                            : std::min<qint64>(30LL << (state.failures - 1), boundedRetryMaxSeconds);
    state.due = elapsed_.elapsed() + delaySeconds * 1000 + QRandomGenerator::global()->bounded(3000);
    if (reason == "network" || reason == "rate_limited")
        service_.setNetworkStatus(reason);
    if (channel == Channel::Journey)
        clearPersonal();
    else if (channel == Channel::Gallery && galleryView_.isEmpty())
        publish(channel, statusModel(reason));
    else if (channel == Channel::Weather && weatherView_.isEmpty())
        publish(channel, statusModel(reason));
}

void SceneFeed::completed(Channel channel, qint64 delayMs)
{
    auto& state = schedule(channel);
    state.failures = 0;
    state.due = elapsed_.elapsed() + delayMs;
}

void SceneFeed::clearPersonal()
{
    journeyView_ = {};
    service_.setSceneModel("journey", statusModel("unconfirmed"));
}

} // namespace pixovue::linuxapp
