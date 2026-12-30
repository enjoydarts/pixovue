#pragma once

#include "ledger.h"
#include "tsunami.h"

#include <QElapsedTimer>
#include <functional>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QSslConfiguration>
#include <QTimer>
#include <QWebSocket>

namespace pixovue::disaster {

class LiveFeed final : public QObject {
    Q_OBJECT
public:
    explicit LiveFeed(QUrl workerOrigin, QByteArray deviceToken, QString ledgerPath, QObject* parent = nullptr);
    void start();
    void setPolicy(const QJsonObject& policy);
    void mute(const QString& eventKey);
    void ingestSpaceWeather(const QJsonObject& snapshot);
    void setAlertAvailable(bool available);
    void handleAlertStatus(const QJsonObject& message);

signals:
    void stateChanged(const QJsonObject& state);
    void notificationRequested(const QJsonObject& message);
    void notificationCancelled(const QString& key);

private:
    friend class LiveFeedTest;

    struct Notice {
        QString id;
        QString sound;
        QDateTime deadline;
        bool started = false;
        qint64 sentMs = 0;
    };

    struct MonitoringArea {
        QString status = "unavailable";
        QString eewCode;
        QString tsunamiCode;
        QJsonObject scopeStates;
        QDateTime validUntil;
    };

    bool enabled() const;
    bool locationConsent() const;
    QString effectiveEewCode(const QDateTime& now) const;
    QString effectiveTsunamiCode(const QDateTime& now) const;
    static MonitoringArea decodeMonitoringArea(const QJsonObject& envelope, const QDateTime& now);
    void setMonitoringArea(MonitoringArea area);
    void invalidateEewLocation();
    void cancelAreaRequest();
    void fetchMonitoringArea();
    bool validConfiguration() const;
    bool night() const;
    bool soundEnabled(const QString& sound) const;
    void tick();
    void fetchTicket();
    void fetchSnapshot();
    QNetworkReply* networkRequest(const QString& path, int limit, bool post,
                        std::function<void(int, int, const QJsonObject&)> finished);
    void openSocket(const QJsonObject& ticket);
    void connectSocket(const QUrl& endpoint, const QString& connectionId, const QSslConfiguration& tls);
    void socketMessage(const QString& frame);
    void reconnect(const QString& reason, int afterSeconds = 20);
    void processTelegram(Telegram telegram, const QByteArray& payload);
    void requestSound(const Telegram& telegram, const QString& kind, qint64 revision,
                      const QString& sound, int rank, int volume);
    void recheckTsunamiSounds();
    void stopSounds(QString eventId = {}, QString sound = {});
    void publish();

    QUrl workerOrigin_;
    QByteArray deviceToken_;
    Ledger ledger_;
    TsunamiState tsunami_;
    eew::State eew_;
    QJsonObject policy_;
    QJsonObject status_;
    QJsonObject priorStatus_;
    QJsonObject notice_;
    QDateTime noticeExpires_;
    QHash<QString, QJsonObject> eewDetails_;
    MonitoringArea monitoringArea_;
    QPointer<QNetworkReply> areaRequest_;
    qint64 nextAreaRequestMs_ = 0;
    qint64 areaRetryAfterMs_ = 0;
    quint64 areaRequestEpoch_ = 0;
    int areaBackoffSeconds_ = 20;
    QJsonObject spaceSnapshot_;
    qint64 lastSpaceSnapshotMs_ = -1;
    QHash<QString, Notice> pending_;
    QSet<QString> alertSounds_;
    QHash<QString, QDateTime> muted_;
    QHash<QString, QJsonObject> liveQuakes_;
    QNetworkAccessManager network_;
    QPointer<QWebSocket> socket_;
    QElapsedTimer mono_;
    QTimer timer_;
    QDateTime lastClock_;
    QDateTime gapAt_;
    QDateTime connectedAt_;
    qint64 lastClockMs_ = 0;
    qint64 stableClockAfter_ = 0;
    qint64 nextTicketMs_ = 0;
    qint64 lastSnapshotRequestMs_ = -20000;
    qint64 snapshotRetryAfterMs_ = 0;
    qint64 nextSnapshotMs_ = 0;
    qint64 ledgerCountRefreshMs_ = 0;
    qint64 openedMs_ = 0;
    qint64 controlPingMs_ = 0;
    qint64 appPingMs_ = 0;
    int backoffSeconds_ = 20;
    int snapshotRetrySeconds_ = 20;
    int generation_ = 0;
    bool started_ = false;
    bool ledgerHealthy_ = false;
    bool clockTrusted_ = false;
    bool ticketPending_ = false;
    bool snapshotPending_ = false;
    bool subscribed_ = false;
    bool alertAvailable_ = false;
    QString connectionId_;
    QByteArray controlPing_;
    QString appPing_;
};

} // namespace pixovue::disaster
