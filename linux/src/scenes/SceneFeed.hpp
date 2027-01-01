#pragma once

#include "SceneContracts.hpp"
#include "SceneSchedule.hpp"

#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSet>
#include <QSqlDatabase>
#include <QTimer>
#include <QUrl>

namespace pixovue::core { class Service; }

namespace pixovue::linuxapp {

class SceneFeed final : public QObject {
public:
    SceneFeed(core::Service& service, const QUrl& origin, const QString& credentialPath, QObject* parent = nullptr);
    ~SceneFeed() override;
    void start();

private:
    enum class Channel { Weather, Journey, Gallery, Worker, SpaceAlerts, MarketFavorites, Astronomy, WeatherAlerts };
    struct Request {
        Channel channel;
        QString path;
        bool legacy = false;
        QByteArray mime = "application/json";
        QJsonObject model;
        WorkerScene route;
        QDateTime assetExpiry;
        QByteArray expectedDigest;
        QByteArray validator;
        QString artworkId;
        QString marketTicker;
        QString historyCursor;
    };
    using Schedule = SceneSchedule;

    struct WorkerState {
        Schedule refresh;
        qint64 legacyUntil = 0;
        QJsonObject model;
        QByteArray etag;
        QString validatorPath;
        QJsonObject awaitingValidation;
    };

    void select(const QString& sceneId);
    void updateSettings(const QJsonObject& settings);
    void cancelActive();
    void publishWorker(QJsonObject model);
    void receiveWorker(const Request& step, const QJsonObject& response, const QByteArray& etag,
                       const QByteArray& retryAfter, const QByteArray& cacheControl);
    void openCache();
    void loadCache(const QString& path, WorkerState& state);
    void updateCache(const Request& step, const QJsonObject& response, const QJsonObject& model,
                     const QByteArray& etag, const QByteArray& cacheControl);
    void clearCache();
    bool requestSatellite();
    bool requestHistoryPage();
    void selectHistoryPage(const QString& key);
    void receiveHistoryPage(const Request& step, const QJsonObject& model);
    void failedHistoryPage(const QByteArray& retryAfter);
    bool requestGalleryArtwork();
    bool requestMarketFavorites();
    void receiveMarketFavorites(const Request& request, const QJsonObject& response);
    void expireMarketFavorites(const QDateTime& now);
    void workBackground(const QDateTime& now);
    void workSpaceAlerts(const QDateTime& now);
    void workAstronomy(const QDateTime& now);
    void workWeatherAlerts(const QDateTime& now);
    void updateRotationSignal(const QString& key, const QJsonObject& model);
    void expireRotationSignals(const QDateTime& now);
    QString modelKey(Channel channel) const;
    void expireWorker(const QDateTime& now);
    void refreshIndoorComparison(const QDateTime& now);
    void delayForUnavailable(Schedule& state, const QByteArray& retryAfter, qint64 normalMs,
                             bool retryWithoutHeader = false);
    bool journeySelected() const;
    QStringList effectiveGalleryProviders() const;
    QString selectedExhibition() const;
    void work();
    void request(Request request);
    void receive(const Request& request, int status, const QByteArray& body, const QByteArray& contentType,
                 const QByteArray& retryAfter, bool successfulTransport, const QByteArray& etag,
                 const QByteArray& cacheControl);
    void publish(Channel channel, QJsonObject model);
    void failed(Channel channel, const QByteArray& retryAfter, QString reason);
    void completed(Channel channel, qint64 delayMs);
    void clearPersonal();
    Schedule& schedule(Channel channel);
    QString pathFor(Channel channel, bool legacy = false) const;

    core::Service& service_;
    QUrl origin_;
    QByteArray token_;
    QNetworkAccessManager network_;
    QTimer timer_;
    QElapsedTimer elapsed_;
    QNetworkReply* active_ = nullptr;
    Channel activeChannel_ = Channel::Weather;
    Schedule weather_, journey_, gallery_, marketFavorites_;
    WorkerScene worker_;
    QHash<QString, WorkerState> workers_;
    QJsonObject settings_;
    QJsonObject rotationSignals_;
    QSqlDatabase cache_;
    QByteArray cacheScope_;
    QJsonObject weatherView_, journeyView_, galleryView_;
    QString selected_;
    QString gallerySelection_;
    QString pendingGalleryArtwork_;
    QString activeGalleryArtwork_;
    QString pendingHistoryKey_;
    QString pendingHistoryCursor_;
    QSet<QString> historyCursors_;
    bool historyPageActive_ = false;
    qint64 historyRetryAt_ = 0;
    QString pendingMarketTicker_;
    QString activeMarketTicker_;
    bool authorized_ = true;
    bool detailFromMasterpieces_ = false;
    qint64 weatherLegacyUntil_ = 0;
    qint64 limitUntil_ = 0;
    qint64 satelliteDue_ = 0;
};

} // namespace pixovue::linuxapp
