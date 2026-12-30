#pragma once

#include <QElapsedTimer>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QTimer>
#include <QUrl>

namespace pixovue::core { class Service; }

namespace pixovue::linuxapp {

class SceneFeed final : public QObject {
public:
    SceneFeed(core::Service& service, const QUrl& origin, const QString& credentialPath, QObject* parent = nullptr);
    void start();

private:
    enum class Channel { Weather, Journey, Gallery };
    struct Request {
        Channel channel;
        QString path;
        bool legacy = false;
        QByteArray mime = "application/json";
        QJsonObject model;
    };
    struct Schedule {
        qint64 due = 0;
        int failures = 0;
    };

    void select(const QString& sceneId);
    void work();
    void request(Request request);
    void receive(const Request& request, int status, const QByteArray& body, const QByteArray& contentType,
                 const QByteArray& retryAfter, bool successfulTransport);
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
    Schedule weather_, journey_, gallery_;
    QJsonObject weatherView_, journeyView_, galleryView_;
    QString selected_;
    QString gallerySelection_;
    bool authorized_ = true;
    qint64 weatherLegacyUntil_ = 0;
};

} // namespace pixovue::linuxapp
