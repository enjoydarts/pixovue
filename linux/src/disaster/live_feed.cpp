#include "live_feed.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkProxy>
#include <QNetworkInformation>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTimeZone>
#include <QUrlQuery>
#include <QWebSocketHandshakeOptions>
#include <algorithm>
#include <cmath>
#include <memory>
#ifdef Q_OS_LINUX
#include <sys/timex.h>
#endif

namespace pixovue::disaster {
namespace {

constexpr int FrameLimit = 512 * 1024;
constexpr int StartWindowMs = 1000;

QString stamp(const QDateTime& time = QDateTime::currentDateTimeUtc())
{
    return time.toString(Qt::ISODateWithMs);
}

QJsonValue optionallyStamp(const QDateTime& time)
{
    return time.isValid() ? QJsonValue(stamp(time)) : QJsonValue(QJsonValue::Null);
}

bool synchronizedClock()
{
#ifdef Q_OS_LINUX
    struct timex state{};
    const int result = adjtimex(&state);
    return result >= 0 && result != TIME_ERROR && !(state.status & STA_UNSYNC) && state.maxerror <= 1000000;
#else
    return false;
#endif
}

QUrl ticketEndpoint(const QJsonObject& ticket, const QDateTime& now)
{
    static const QRegularExpression host("^ws(?:[0-9]{3}|-tokyo|-osaka)?\\.api\\.dmdata\\.jp$");
    static const QRegularExpression token("^[A-Za-z0-9._~-]{8,512}$");
    static const QRegularExpression id("^[0-9]{1,20}$");
    const QUrl url(ticket["url"].toString(), QUrl::StrictMode);
    const auto query = QUrlQuery(url).queryItems();
    const auto expiry = utcStamp(ticket["expiresAt"]);
    if (ticket["protocol"].toString() != "dmdata.v2" || !validSubscription(ticket) ||
        !id.match(ticket["connectionId"].toString()).hasMatch() || !expiry.isValid() ||
        expiry <= now || expiry > now.addSecs(300) || !url.isValid() || url.scheme() != "wss" ||
        !host.match(url.host()).hasMatch() || url.port() != -1 || url.authority().contains('@') ||
        url.path() != "/v2/websocket" || url.hasFragment() || query.size() != 1 ||
        query.first().first != "ticket" || !token.match(query.first().second).hasMatch())
        return {};
    return url;
}

QString kindName(eew::Kind kind)
{
    return kind == eew::Kind::Warning ? "eew-warning" : "eew-forecast";
}

} // namespace

LiveFeed::LiveFeed(QUrl workerOrigin, QByteArray deviceToken, QString ledgerPath, QObject* parent)
    : QObject(parent), workerOrigin_(std::move(workerOrigin)), deviceToken_(std::move(deviceToken)),
      ledger_(std::move(ledgerPath))
{
    timer_.setInterval(250);
    connect(&timer_, &QTimer::timeout, this, &LiveFeed::tick);
}

bool LiveFeed::enabled() const
{
    return policy_["eewEnabled"] == true || policy_["tsunamiEnabled"] == true;
}

bool LiveFeed::locationConsent() const
{
    return policy_["disasterLocationConsent"] == true;
}

QString LiveFeed::effectiveEewCode(const QDateTime& now) const
{
    if (locationConsent())
        return clockTrusted_ && monitoringArea_.validUntil > now ? monitoringArea_.eewCode : QString{};
    const auto code = policy_["regionCode"].toString();
    static const QRegularExpression digits("^[0-9]{3}$");
    return digits.match(code).hasMatch() ? code : QString{};
}

QString LiveFeed::effectiveTsunamiCode(const QDateTime& now) const
{
    if (locationConsent())
        return clockTrusted_ && monitoringArea_.validUntil > now ? monitoringArea_.tsunamiCode : QString{};
    const auto code = policy_["tsunamiAreaCode"].toString();
    return validTsunamiCode(code) ? code : QString{};
}

LiveFeed::MonitoringArea LiveFeed::decodeMonitoringArea(const QJsonObject& envelope, const QDateTime& now)
{
    MonitoringArea decoded;
    if (envelope["source"].toString() != "jma")
        return decoded;
    const auto fetched = utcStamp(envelope["fetchedAt"]);
    const auto expires = utcStamp(envelope["expiresAt"]);
    if (!fetched.isValid() || fetched > now || !expires.isValid() || expires <= now ||
        expires > fetched.addSecs(300) || expires <= fetched) {
        decoded.status = "stale";
        return decoded;
    }
    const auto payload = envelope["payload"].toObject();
    const auto area = payload["area"].toObject();
    if (payload["version"].toInt() != 1)
        return decoded;
    if (payload["reason"].toString() == "location_disabled") {
        decoded.status = "consent-required";
        return decoded;
    }
    if (payload["reason"].toString() == "ambiguous_area") {
        decoded.status = "ambiguous";
        return decoded;
    }
    const auto basis = payload["locationBasis"].toString();
    if (basis == "last_known") {
        decoded.status = "stale";
        return decoded;
    }
    if (envelope["status"].toString() != "ok" || area.isEmpty())
        return decoded;
    const auto mode = payload["mode"].toString();
    if ((basis != "current" || mode != "current") && (basis != "fixed" || mode != "fixed"))
        return decoded;
    static const QRegularExpression revisionFormat("^[A-Za-z0-9_.:-]{1,128}$");
    static const QRegularExpression municipality("^[0-9]{7}$");
    const auto revision = payload["areaRevision"].toString();
    if (!revisionFormat.match(revision).hasMatch() || area["revision"].toString() != revision ||
        area["mode"].toString() != mode || area["locationBasis"].toString() != basis ||
        !municipality.match(area["code"].toString()).hasMatch())
        return decoded;
    const auto validUntil = utcStamp(payload["validUntil"]);
    if (!validUntil.isValid() || validUntil <= now || validUntil > expires) {
        decoded.status = "stale";
        return decoded;
    }
    const auto envelopeObservation = utcStamp(envelope["observedAt"]);
    if (basis == "current") {
        const auto observed = utcStamp(payload["locationObservedAt"]);
        if (!observed.isValid() || observed > fetched || observed != envelopeObservation ||
            observed != utcStamp(area["locationObservedAt"]) || validUntil > observed.addSecs(3600)) {
            decoded.status = "stale";
            return decoded;
        }
    } else if (!payload["locationObservedAt"].isNull() || !area["locationObservedAt"].isNull() ||
               envelopeObservation != fetched) {
        return decoded;
    }

    static const QRegularExpression seismicCode("^[0-9]{3}$");
    static const QRegularExpression observedCode("^(?:[0-9]{3}|[0-9]{7})$");
    for (const auto& key : {"weather", "eew", "observed", "tsunami"}) {
        const auto scope = payload[key].toObject();
        const auto scopeState = scope["state"].toString();
        const auto codes = scope["codes"].toArray();
        QString state = "unavailable";
        if (scopeState == "resolved" && codes.size() == 1) {
            const auto code = codes.first().toString();
            const QString name = QString::fromLatin1(key);
            if (name == "eew" && seismicCode.match(code).hasMatch()) {
                decoded.eewCode = code;
                state = "resolved";
            } else if (name == "tsunami" && validTsunamiCode(code)) {
                decoded.tsunamiCode = code;
                state = "resolved";
            } else if ((name == "weather" && code == area["code"].toString()) ||
                       (name == "observed" && observedCode.match(code).hasMatch())) {
                state = "resolved";
            }
        } else if (scopeState == "not_applicable" && codes.isEmpty() && scope["codes"].isArray()) {
            state = "not_applicable";
        } else if (scopeState == "ambiguous" && codes.size() > 1) {
            state = "ambiguous";
        }
        decoded.scopeStates[key] = state;
    }
    decoded.validUntil = validUntil;
    decoded.status = basis;
    return decoded;
}

void LiveFeed::invalidateEewLocation()
{
    stopSounds({}, "eew-");
    for (auto& event : eew_.events) {
        if (!event.used)
            continue;
        event.warning.target = eew::Target::Unknown;
        event.forecast.target = eew::Target::Unknown;
        event.forecast.forecastIntensity.clear();
        event.forecast.reliable = false;
    }
}

void LiveFeed::setMonitoringArea(MonitoringArea area)
{
    if (area.eewCode != monitoringArea_.eewCode)
        invalidateEewLocation();
    if (area.tsunamiCode != monitoringArea_.tsunamiCode)
        stopSounds({}, "tsunami-advisory");
    monitoringArea_ = std::move(area);
}

void LiveFeed::cancelAreaRequest()
{
    ++areaRequestEpoch_;
    if (auto* reply = areaRequest_.data()) {
        areaRequest_.clear();
        reply->abort();
    }
}

void LiveFeed::fetchMonitoringArea()
{
    const auto nowMs = mono_.elapsed();
    if (!locationConsent() || !enabled() || !validConfiguration() || !clockTrusted_ || areaRequest_ ||
        nowMs < nextAreaRequestMs_ || nowMs < areaRetryAfterMs_)
        return;
    const auto epoch = areaRequestEpoch_;
    areaRequest_ = networkRequest("/v1/pixovue/disaster-area", 16384, false,
        [this, epoch](int status, int retryAfter, const QJsonObject& envelope) {
            if (epoch != areaRequestEpoch_)
                return;
            areaRequest_.clear();
            if (!locationConsent() || !enabled() || !clockTrusted_)
                return;
            const auto now = QDateTime::currentDateTimeUtc();
            MonitoringArea next;
            if (status == 200)
                next = decodeMonitoringArea(envelope, now);
            else if (status == 401 || status == 403)
                next.status = "authorization-required";
            const auto elapsed = mono_.elapsed();
            if (retryAfter > 0)
                areaRetryAfterMs_ = elapsed + 1000LL * retryAfter;
            if (next.validUntil.isValid()) {
                nextAreaRequestMs_ = elapsed + std::max<qint64>(20000, now.msecsTo(next.validUntil) - 60000);
                areaBackoffSeconds_ = 20;
            } else {
                const int delay = next.status == "authorization-required" ? 300 : areaBackoffSeconds_;
                nextAreaRequestMs_ = elapsed + 1000LL * delay;
                areaBackoffSeconds_ = std::min(300, areaBackoffSeconds_ * 2);
            }
            setMonitoringArea(std::move(next));
            publish();
        });
}

bool LiveFeed::validConfiguration() const
{
    static const QRegularExpression token("^[\\x21-\\x7e]{1,2048}$");
    return workerOrigin_.isValid() && workerOrigin_.scheme() == "https" &&
        !workerOrigin_.host().isEmpty() && !workerOrigin_.authority().contains('@') &&
        !workerOrigin_.hasQuery() && !workerOrigin_.hasFragment() &&
        (workerOrigin_.path().isEmpty() || workerOrigin_.path() == "/") &&
        token.match(QString::fromLatin1(deviceToken_)).hasMatch();
}

void LiveFeed::start()
{
    if (started_)
        return;
    started_ = true;
    mono_.start();
    ledgerHealthy_ = ledger_.open();
    if (ledgerHealthy_) {
        QString error;
        const auto recovery = ledger_.loadTsunami(&error);
        ledgerHealthy_ = error.isEmpty() && tsunami_.restoreRecovery(recovery);
    }
    network_.setProxy(QNetworkProxy::NoProxy);
    if (QNetworkInformation::loadDefaultBackend()) {
        auto* information = QNetworkInformation::instance();
        const auto networkChanged = [this] {
            if (socket_) {
                stopSounds();
                reconnect("network-changed");
            }
        };
        if (information) {
            connect(information, &QNetworkInformation::reachabilityChanged, this, networkChanged);
            connect(information, &QNetworkInformation::transportMediumChanged, this, networkChanged);
        }
    }
    timer_.start();
    tick();
}

void LiveFeed::setPolicy(const QJsonObject& policy)
{
    const bool wasEnabled = enabled();
    const bool hadTsunami = policy_["tsunamiEnabled"] == true;
    if (policy_ == policy)
        return;
    const bool consentChanged = locationConsent() != (policy["disasterLocationConsent"] == true);
    const auto now = QDateTime::currentDateTimeUtc();
    const auto priorRegion = effectiveEewCode(now);
    const auto priorTsunamiRegion = effectiveTsunamiCode(now);
    if (policy_["spaceWeatherEnabled"] != policy["spaceWeatherEnabled"]) {
        spaceSnapshot_ = {};
        lastSpaceSnapshotMs_ = -1;
    }
    policy_ = policy;
    if (!started_)
        return;
    if (consentChanged || (wasEnabled && !enabled())) {
        cancelAreaRequest();
        setMonitoringArea({});
        nextAreaRequestMs_ = 0;
        areaBackoffSeconds_ = 20;
    }
    if (priorRegion != effectiveEewCode(now))
        invalidateEewLocation();
    if (priorTsunamiRegion != effectiveTsunamiCode(now))
        stopSounds({}, "tsunami-advisory");
    for (const auto& sound : {"eew-warning", "eew-forecast", "tsunami-warning", "tsunami-advisory", "space-weather"})
        if (!soundEnabled(sound))
            stopSounds({}, sound);
    if (wasEnabled && !enabled()) {
        reconnect("disabled");
        eew_.clear();
        notice_ = {};
        eewDetails_.clear();
    }
    if (policy_["eewEnabled"] != true) {
        notice_ = {};
        eewDetails_.clear();
    }
    if (hadTsunami && policy_["tsunamiEnabled"] != true)
        tsunami_.markGap();
    if (!hadTsunami && policy_["tsunamiEnabled"] == true)
        nextSnapshotMs_ = 0;
    tick();
}

void LiveFeed::mute(const QString& eventKey)
{
    const auto events = priorStatus_["events"].toArray();
    for (const auto& value : events) {
        const auto event = value.toObject();
        if (event["eventKey"].toString() != eventKey)
            continue;
        const auto slash = eventKey.indexOf('/');
        const auto id = eventKey.mid(slash + 1);
        const auto family = event["kind"].toString() == "eew" ? "eew-" : "tsunami-";
        const auto key = family + id;
        if (muted_.size() < 512 || muted_.contains(key))
            muted_[key] = QDateTime::currentDateTimeUtc();
        if (QString(family) == "eew-")
            eew_.mute(id.toStdString());
        stopSounds(id, family);
        publish();
        return;
    }
}

void LiveFeed::setAlertAvailable(bool available)
{
    alertAvailable_ = available;
    if (!available) {
        alertSounds_.clear();
        stopSounds();
    }
    publish();
}

bool LiveFeed::night() const
{
    if (policy_["nightEnabled"] != true)
        return false;
    const auto start = QTime::fromString(policy_["nightStart"].toString(), "HH:mm");
    const auto end = QTime::fromString(policy_["nightEnd"].toString(), "HH:mm");
    if (!start.isValid() || !end.isValid() || start == end)
        return false;
    const auto now = QDateTime::currentDateTimeUtc().toTimeZone(QTimeZone("Asia/Tokyo")).time();
    return start < end ? now >= start && now < end : now >= start || now < end;
}

bool LiveFeed::soundEnabled(const QString& sound) const
{
    if (sound == "eew-warning")
        return policy_["eewEnabled"] == true && policy_["warningSound"] == true;
    if (sound == "eew-forecast")
        return policy_["eewEnabled"] == true && policy_["forecastSound"] == true && !night();
    if (sound == "tsunami-warning")
        return policy_["tsunamiEnabled"] == true && policy_["tsunamiWarningSound"] == true;
    if (sound == "tsunami-advisory")
        return policy_["tsunamiEnabled"] == true && policy_["tsunamiAdvisorySound"] == true;
    return sound == "space-weather" && policy_["spaceWeatherEnabled"] == true &&
           policy_["spaceWeatherSound"] == true;
}

void LiveFeed::tick()
{
    const auto current = QDateTime::currentDateTimeUtc();
    const auto elapsed = mono_.elapsed();
    if (lastClock_.isValid() && std::abs(lastClock_.msecsTo(current) - (elapsed - lastClockMs_)) > 1000)
        stableClockAfter_ = elapsed + 60000;
    lastClock_ = current;
    lastClockMs_ = elapsed;
    const bool trusted = elapsed >= stableClockAfter_ && synchronizedClock();
    if (clockTrusted_ && !trusted) {
        stopSounds();
        cancelAreaRequest();
        setMonitoringArea({});
        nextAreaRequestMs_ = 0;
    }
    clockTrusted_ = trusted;
    if (monitoringArea_.validUntil.isValid() && monitoringArea_.validUntil <= current) {
        MonitoringArea stale;
        stale.status = "stale";
        setMonitoringArea(std::move(stale));
    }
    if (ledgerHealthy_ && elapsed >= ledgerCountRefreshMs_) {
        QString error;
        status_["ledgerCounts"] = ledger_.notificationCounts(&error);
        ledgerCountRefreshMs_ = elapsed + 5000;
        if (!error.isEmpty())
            ledgerHealthy_ = false;
    }
    for (auto it = muted_.begin(); it != muted_.end();) {
        if (it.value().secsTo(current) > 7 * 86400)
            it = muted_.erase(it);
        else
            ++it;
    }
    for (auto it = pending_.begin(); it != pending_.end();) {
        const auto notice = it.value();
        if ((!notice.started && (notice.deadline <= current || elapsed - notice.sentMs >= StartWindowMs)) ||
            elapsed - notice.sentMs >= 30000) {
            const auto key = it.key();
            it = pending_.erase(it);
            ledger_.transition(key, Ledger::State::Uncertain);
            emit notificationCancelled(key);
        } else {
            ++it;
        }
    }

    if (!enabled() || !validConfiguration()) {
        status_["connection"] = enabled() ? "configuration-required" : "disabled";
        publish();
        return;
    }
    if (!ticketPending_ && !socket_ && elapsed >= nextTicketMs_)
        fetchTicket();
    fetchMonitoringArea();
    if (policy_["tsunamiEnabled"] == true && !snapshotPending_ && elapsed >= nextSnapshotMs_ &&
        elapsed >= snapshotRetryAfterMs_ && elapsed - lastSnapshotRequestMs_ >= 20000)
        fetchSnapshot();
    if (socket_) {
        if (!subscribed_ && elapsed - openedMs_ >= 15000) {
            reconnect("subscribe-timeout");
        } else if (subscribed_) {
            if ((!controlPing_.isEmpty() && elapsed - controlPingMs_ >= 60000) ||
                (!appPing_.isEmpty() && elapsed - appPingMs_ >= 60000)) {
                reconnect("pong-timeout");
            } else {
                if (controlPing_.isEmpty() && elapsed - controlPingMs_ >= 10000) {
                    controlPing_ = QByteArray::number(elapsed);
                    controlPingMs_ = elapsed;
                    socket_->ping(controlPing_);
                }
                if (appPing_.isEmpty() && elapsed - appPingMs_ >= 30000) {
                    appPing_ = "pixovue-" + QString::number(elapsed);
                    appPingMs_ = elapsed;
                    const auto ping = QJsonDocument(QJsonObject{{"type", "ping"}, {"pingId", appPing_}});
                    if (socket_->sendTextMessage(QString::fromUtf8(ping.toJson(QJsonDocument::Compact))) < 0)
                        reconnect("ping-failed");
                }
            }
        }
    }
    publish();
}

QNetworkReply* LiveFeed::networkRequest(const QString& path, int limit, bool post,
                              std::function<void(int, int, const QJsonObject&)> finished)
{
    auto endpoint = workerOrigin_;
    endpoint.setPath(path);
    QNetworkRequest request(endpoint);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setRawHeader("Authorization", QByteArray("Bearer ") + deviceToken_);
    request.setRawHeader("Accept", "application/json");
    if (path == "/v1/pixovue/disaster-area")
        request.setRawHeader("Cache-Control", "no-store");
    request.setTransferTimeout(8000);
    if (post)
        request.setHeader(QNetworkRequest::ContentTypeHeader, "application/octet-stream");
    auto* reply = post ? network_.post(request, QByteArray{}) : network_.get(request);
    auto body = std::make_shared<QByteArray>();
    auto oversized = std::make_shared<bool>(false);
    const auto read = [reply, body, oversized, limit] {
        if (*oversized)
            return;
        body->append(reply->read(limit + 1 - body->size()));
        if (body->size() > limit) {
            *oversized = true;
            reply->abort();
        }
    };
    auto* deadline = new QTimer(reply);
    deadline->setSingleShot(true);
    connect(deadline, &QTimer::timeout, reply, &QNetworkReply::abort);
    deadline->start(10000);
    connect(reply, &QNetworkReply::readyRead, this, read);
    connect(reply, &QNetworkReply::finished, this, [reply, body, oversized, read, deadline, finished] {
        deadline->stop();
        if (!*oversized && reply->bytesAvailable() > 0)
            read();
        const auto code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        bool valid = false;
        const auto after = reply->rawHeader("Retry-After").toInt(&valid);
        const int delay = valid && after > 0 ? std::min(after, 86400) : 0;
        QJsonObject object;
        if (reply->error() == QNetworkReply::NoError && !*oversized)
            object = QJsonDocument::fromJson(*body).object();
        reply->deleteLater();
        finished(code, delay, object);
    });
    return reply;
}

void LiveFeed::fetchTicket()
{
    ticketPending_ = true;
    nextTicketMs_ = mono_.elapsed() + 20000;
    status_["connection"] = "requesting-ticket";
    networkRequest("/v1/pixovue/dmdata/socket", 16384, true,
        [this](int status, int retryAfter, const QJsonObject& value) {
            ticketPending_ = false;
            if (!enabled())
                return;
            if (status != 200) {
                reconnect(status == 401 || status == 403 ? "authorization-required" : "ticket-unavailable",
                          status == 401 || status == 403 ? std::max(retryAfter, 300) : retryAfter);
                publish();
                return;
            }
            openSocket(value);
        });
}

void LiveFeed::fetchSnapshot()
{
    snapshotPending_ = true;
    lastSnapshotRequestMs_ = mono_.elapsed();
    const auto requestedGap = gapAt_;
    const int requestedGeneration = generation_;
    networkRequest("/v2/pixovue/seismic-snapshot", 32768, false,
        [this, requestedGap, requestedGeneration](int status, int retryAfter, const QJsonObject& value) {
            snapshotPending_ = false;
            if (policy_["tsunamiEnabled"] != true)
                return;
            const bool sameGap = requestedGap == gapAt_ && requestedGeneration == generation_;
            const bool ok = status == 200 && tsunami_.applySnapshot(value, QDateTime::currentDateTimeUtc());
            const bool newerThanGap = !gapAt_.isValid() || tsunami_.lastRecoverySuccess() >= gapAt_;
            const bool complete = ok && sameGap && newerThanGap &&
                tsunami_.state()["coverage"] == QString("complete");
            if (!complete)
                tsunami_.markGap();
            if (ok && ledgerHealthy_)
                ledgerHealthy_ = ledger_.saveTsunami(tsunami_.recoveryState());
            const auto nowMs = mono_.elapsed();
            if (retryAfter > 0)
                snapshotRetryAfterMs_ = nowMs + 1000LL * retryAfter;
            const int delay = complete ? 60 : std::max(snapshotRetrySeconds_, retryAfter);
            nextSnapshotMs_ = nowMs + 1000LL * delay;
            snapshotRetrySeconds_ = complete ? 20 : std::min(300, snapshotRetrySeconds_ * 2);
            recheckTsunamiSounds();
            publish();
        });
}

void LiveFeed::openSocket(const QJsonObject& ticket)
{
    const auto url = ticketEndpoint(ticket, QDateTime::currentDateTimeUtc());
    if (url.isEmpty()) {
        reconnect("invalid-ticket");
        return;
    }
    connectSocket(url, ticket["connectionId"].toString(), QSslConfiguration::defaultConfiguration());
}

void LiveFeed::connectSocket(const QUrl& endpoint, const QString& connectionId, const QSslConfiguration& tls)
{
    auto* socket = new QWebSocket(QString{}, QWebSocketProtocol::VersionLatest, this);
    socket_ = socket;
    connectionId_ = connectionId;
    socket->setSslConfiguration(tls);
    socket->setProxy(QNetworkProxy::NoProxy);
    socket->setMaxAllowedIncomingFrameSize(FrameLimit);
    socket->setMaxAllowedIncomingMessageSize(FrameLimit);
    socket->setReadBufferSize(FrameLimit);
    connect(socket, &QWebSocket::connected, this, [this, socket] {
        if (socket_ != socket)
            return;
        if (socket->subprotocol() != "dmdata.v2") {
            reconnect("invalid-subprotocol");
            return;
        }
        status_["connection"] = "validating-subscription";
        connectedAt_ = QDateTime::currentDateTimeUtc();
        publish();
    });
    connect(socket, &QWebSocket::disconnected, this, [this, socket] {
        if (socket_ == socket)
            reconnect("disconnected");
    });
    connect(socket, &QWebSocket::stateChanged, this, [this, socket](QAbstractSocket::SocketState state) {
        if (socket_ == socket && state == QAbstractSocket::UnconnectedState)
            reconnect("disconnected");
    });
    connect(socket, &QWebSocket::textFrameReceived, this, [this] {
        status_["lastFrameAt"] = stamp();
    });
    connect(socket, &QWebSocket::binaryMessageReceived, this, [this] {
        reconnect("invalid-binary-frame");
    });
    connect(socket, &QWebSocket::textMessageReceived, this, &LiveFeed::socketMessage);
    connect(socket, &QWebSocket::pong, this, [this](quint64, const QByteArray& payload) {
        status_["lastFrameAt"] = stamp();
        if (!controlPing_.isEmpty() && payload == controlPing_) {
            controlPing_.clear();
            status_["lastControlPongAt"] = stamp();
        }
    });
    openedMs_ = mono_.elapsed();
    status_["connection"] = "connecting";
    QWebSocketHandshakeOptions options;
    options.setSubprotocols({"dmdata.v2"});
    socket->open(endpoint, options);
}

void LiveFeed::reconnect(const QString& reason, int afterSeconds)
{
    if (socket_) {
        auto* socket = socket_.data();
        socket_.clear();
        QObject::disconnect(socket, nullptr, this, nullptr);
        if (socket->state() == QAbstractSocket::ConnectedState) {
            connect(socket, &QWebSocket::disconnected, socket, &QObject::deleteLater);
            socket->close();
            QTimer::singleShot(1000, socket, [socket] {
                socket->abort();
                socket->deleteLater();
            });
        } else {
            socket->abort();
            socket->deleteLater();
        }
    }
    if (!gapAt_.isValid() || subscribed_)
        gapAt_ = QDateTime::currentDateTimeUtc();
    subscribed_ = false;
    connectionId_.clear();
    appPing_.clear();
    controlPing_.clear();
    tsunami_.markGap();
    nextSnapshotMs_ = std::min(nextSnapshotMs_, std::max(mono_.elapsed(), lastSnapshotRequestMs_ + 20000));
    status_["connection"] = reason;
    nextTicketMs_ = std::max<qint64>(nextTicketMs_, mono_.elapsed() +
        1000LL * std::max({20, afterSeconds, backoffSeconds_}) +
        QRandomGenerator::global()->bounded(1000));
    backoffSeconds_ = std::min(300, backoffSeconds_ * 2);
    publish();
}

void LiveFeed::socketMessage(const QString& frame)
{
    if (!socket_)
        return;
    const auto document = QJsonDocument::fromJson(frame.toUtf8());
    if (!document.isObject()) {
        reconnect("invalid-message");
        return;
    }
    const auto message = document.object();
    const auto type = message["type"].toString();
    if (type == "ping") {
        const auto id = message["pingId"].toString();
        if (id.isEmpty() || id.toUtf8().size() > 64) {
            reconnect("invalid-ping");
            return;
        }
        const auto pong = QJsonDocument(QJsonObject{{"type", "pong"}, {"pingId", id}});
        if (socket_->sendTextMessage(QString::fromUtf8(pong.toJson(QJsonDocument::Compact))) < 0)
            reconnect("pong-failed");
        return;
    }
    if (type == "pong") {
        if (!appPing_.isEmpty() && message["pingId"].toString() == appPing_) {
            appPing_.clear();
            status_["lastAppPongAt"] = stamp();
        }
        return;
    }
    if (type == "start") {
        const auto formats = message["formats"].toArray();
        const bool supported = std::all_of(formats.begin(), formats.end(), [](const QJsonValue& value) {
            const auto item = value.toString();
            return item == "xml" || item == "a/n" || item == "binary";
        });
        const auto socketIdValue = message["socketId"];
        const auto socketId = socketIdValue.isString() ? socketIdValue.toString()
            : QString::number(socketIdValue.toInteger(-1));
        if (subscribed_ || socketId != connectionId_ || message["test"].toString() != "no" ||
            !supported || !formats.contains(QJsonValue(QStringLiteral("xml"))) || !validSubscription(message)) {
            reconnect("subscription-incomplete");
            return;
        }
        subscribed_ = true;
        backoffSeconds_ = 20;
        ++generation_;
        controlPingMs_ = appPingMs_ = mono_.elapsed();
        nextSnapshotMs_ = std::max(nextSnapshotMs_, mono_.elapsed());
        status_["connection"] = "receiving";
        if (gapAt_.isValid())
            status_["lastEewGapEndedAt"] = stamp();
        publish();
        return;
    }
    if (type == "error") {
        reconnect("upstream-error", message["code"].toInt() == 4409 ? 60 : 20);
        return;
    }
    if (type != "data" || !subscribed_ || !enabled())
        return;

    QString telegramType;
    QString telegramId;
    QByteArray xml;
    if (!decodeWireTelegram(message, xml, telegramType, telegramId)) {
        const auto head = message["head"].toObject();
        if (head["test"].isBool() && !head["test"].toBool() && message["format"].toString() == "xml")
            reconnect("invalid-telegram");
        return;
    }
    const auto now = QDateTime::currentDateTimeUtc();
    const auto region = effectiveEewCode(now);
    const QSet<QString> eewCodes = region.isEmpty() ? QSet<QString>{} : QSet<QString>{region};
    auto telegram = parseTelegram(xml, telegramType, telegramId, eewCodes, now);
    if (telegram.id.isEmpty()) {
        status_["rejectedCount"] = status_["rejectedCount"].toInteger() + 1;
        if (telegramType.startsWith("VTSE")) {
            tsunami_.markGap();
            nextSnapshotMs_ = std::min(nextSnapshotMs_, std::max(mono_.elapsed(), lastSnapshotRequestMs_ + 20000));
        } else if (telegramType == "VXSE43" || telegramType == "VXSE45") {
            if (!gapAt_.isValid() || utcStamp(status_["lastEewGapEndedAt"]) >= gapAt_)
                gapAt_ = QDateTime::currentDateTimeUtc();
        }
        publish();
        return;
    }
    status_["lastTelegramAt"] = stamp();
    processTelegram(std::move(telegram), xml);
    publish();
}

void LiveFeed::processTelegram(Telegram telegram, const QByteArray& payload)
{
    const auto now = QDateTime::currentDateTimeUtc();
    const auto lag = telegram.reported.msecsTo(now);
    const auto hash = QCryptographicHash::hash(payload, QCryptographicHash::Sha256);
    const auto record = [this, &telegram, &hash](const QString& kind, qint64 revision) {
        if (!ledgerHealthy_)
            return false;
        QString error;
        const auto accepted = ledger_.ingest({telegram.id, kind, revision, telegram.reported,
                                              telegram.cancelled, hash}, &error);
        if (!error.isEmpty())
            ledgerHealthy_ = false;
        return accepted;
    };
    if (telegram.type.startsWith("VTSE")) {
        if (policy_["tsunamiEnabled"] != true || lag > 7LL * 86400 * 1000)
            return;
        const auto revision = telegram.reported.toMSecsSinceEpoch();
        const bool authoritative = telegram.type == "VTSE41";
        if (ledgerHealthy_ && !telegram.cancelled && ledger_.eventCancelled(telegram.id, "tsunami"))
            return;
        const bool stored = authoritative && record("tsunami", revision);
        const int rank = tsunami_.applyLive(telegram, effectiveTsunamiCode(now));
        if (ledgerHealthy_)
            ledgerHealthy_ = ledger_.saveTsunami(tsunami_.recoveryState());
        if (authoritative)
            recheckTsunamiSounds();
        if (stored && !telegram.cancelled && lag <= 15000 && rank > 0) {
            stopSounds({}, "space-weather");
            const QString sound = rank >= 2 ? "tsunami-warning" : "tsunami-advisory";
            requestSound(telegram, "tsunami", revision, sound, rank,
                         policy_[night() ? "nightVolume" : "dayVolume"].toInt(night() ? 25 : 40));
        }
        if (telegram.partial)
            nextSnapshotMs_ = std::min<qint64>(nextSnapshotMs_, mono_.elapsed() + 20000);
        return;
    }

    if (telegram.eew.eventId.empty()) {
        if (lag > 86400 * 1000)
            return;
        const auto key = telegram.id + '/' + telegram.type;
        if (utcStamp(liveQuakes_.value(key)["reportedAt"]) >= telegram.reported)
            return;
        if (liveQuakes_.size() < 32 || liveQuakes_.contains(key))
            liveQuakes_[key] = telegram.seismic;
        return;
    }

    if (policy_["eewEnabled"] != true)
        return;
    auto& update = telegram.eew;
    update.trusted = clockTrusted_;
    update.receivedMs = static_cast<uint32_t>(mono_.elapsed());
    const QString kind = kindName(update.kind);
    const QString key = kind + '/' + telegram.id;
    const auto revision = static_cast<qint64>(update.serial) * 8589934592LL +
        update.reportEpoch * 2 + update.correction;

    eew::Preferences prefs;
    prefs.warning = soundEnabled("eew-warning");
    prefs.forecast = soundEnabled("eew-forecast");
    prefs.night = night();
    prefs.unknownWarning = policy_["unknownWarningSound"].toBool(true);
    prefs.nationwideWarning = policy_["nationwideWarningSound"].toBool(false);
    prefs.warningDay = std::clamp(policy_["dayVolume"].toInt(40), 0, 100);
    prefs.warningNight = std::clamp(policy_["nightVolume"].toInt(25), 0, 100);
    prefs.forecastDay = std::clamp(policy_["dayVolume"].toInt(20), 0, 100);
    prefs.forecastThreshold = std::clamp(policy_["forecastThreshold"].toInt(4), 0, 9);

    if (update.cancel) {
        const bool recorded = record(kind, revision);
        const auto cancelled = eew_.apply(update, update.receivedMs, now.toSecsSinceEpoch(), prefs);
        eewDetails_.remove(key);
        stopSounds(telegram.id, kind);
        if (clockTrusted_ && cancelled.accepted && (recorded || !ledgerHealthy_) &&
            subscribed_ && connectedAt_.isValid() && telegram.reported >= connectedAt_ &&
            lag >= 0 && lag <= 15000) {
            noticeExpires_ = now.addSecs(10);
            notice_ = {{"eventKey", key}, {"kind", "earthquake-cancel"}, {"cancelled", true},
                {"title", "緊急地震速報　取消"}, {"revision", static_cast<qint64>(update.serial)},
                {"reportedAt", stamp(telegram.reported)}, {"receivedAt", stamp(now)},
                {"expiresAt", stamp(noticeExpires_)}};
        }
        return;
    }
    if (!clockTrusted_ || lag > 30000)
        return;
    if (ledgerHealthy_) {
        bool found = false;
        const auto storedRevision = ledger_.latestRevision(telegram.id, kind, &found);
        if ((found && storedRevision >= revision) || ledger_.eventCancelled(telegram.id, kind))
            return;
    }
    const auto decision = eew_.apply(update, update.receivedMs, now.toSecsSinceEpoch(), prefs);
    if (decision.code == eew::ApplyCode::Conflict || decision.code == eew::ApplyCode::Capacity) {
        if (!gapAt_.isValid() || utcStamp(status_["lastEewGapEndedAt"]) >= gapAt_)
            gapAt_ = now;
        status_["lastEewConflictAt"] = stamp(now);
    }
    if (!decision.accepted)
        return;
    auto details = telegram.seismic;
    details["revision"] = static_cast<qint64>(update.serial);
    details["receivedAt"] = stamp(now);
    eewDetails_.insert(key, details);
    if (update.kind == eew::Kind::Warning) {
        stopSounds(telegram.id, "eew-forecast");
        stopSounds({}, "space-weather");
    }
    const bool stored = record(kind, revision);
    if (!stored || decision.sound == eew::Sound::None)
        return;
    const int rank = update.kind == eew::Kind::Warning ? (update.target == eew::Target::In ? 2 : 1)
        : eew::intensityRank(update.forecastIntensity);
    requestSound(telegram, kind, revision, kind, rank, decision.volume);
}

void LiveFeed::ingestSpaceWeather(const QJsonObject& snapshot)
{
    if (!started_)
        return;
    const auto now = QDateTime::currentDateTimeUtc();
    const auto epoch = now.toSecsSinceEpoch();
    const auto revision = snapshot["revision"].toInteger(-1);
    const auto priorRevision = spaceSnapshot_["revision"].toInteger(-1);
    const auto snapshotAt = snapshot["snapshotAt"].toInteger();
    const auto coverage = snapshot["coverage"].toString();
    const auto events = snapshot["active"].toArray();
    const auto recent = snapshot["recent"].toArray();
    const auto health = snapshot["sourceHealth"].toArray();
    const auto elapsed = mono_.elapsed();
    if (snapshot["schemaVersion"].toInt() != 1 || snapshot["synthetic"] != false ||
        snapshot["truncated"] != false || !snapshot["active"].isArray() ||
        !snapshot["sourceHealth"].isArray() || !snapshot["recent"].isArray() ||
        events.size() > 16 || recent.size() > 8 || health.size() > 8 ||
        (coverage != "fresh" && coverage != "partial") || snapshotAt <= 0 ||
        snapshotAt > epoch || epoch - snapshotAt > 180 || revision < priorRevision) {
        lastSpaceSnapshotMs_ = -1;
        stopSounds({}, "space-weather");
        return;
    }
    static const QRegularExpression safeId("^[A-Za-z0-9:._-]{1,96}$");
    QSet<QString> ids;
    for (const auto& value : events) {
        const auto event = value.toObject();
        const auto id = event["id"].toString();
        if (!safeId.match(id).hasMatch() || ids.contains(id) || event["revision"].toInteger(-1) < 0 ||
            event["revision"].toInteger() > revision || event["level"].toInt(-1) < 0 ||
            event["level"].toInt() > 5) {
            lastSpaceSnapshotMs_ = -1;
            stopSounds({}, "space-weather");
            return;
        }
        ids.insert(id);
    }
    const bool sequential = priorRevision >= 0 && revision == priorRevision + 1 &&
        lastSpaceSnapshotMs_ >= 0 && elapsed - lastSpaceSnapshotMs_ <= 90000;
    const auto prior = spaceSnapshot_["active"].toArray();
    spaceSnapshot_ = snapshot;
    lastSpaceSnapshotMs_ = elapsed;
    for (const auto& value : recent) {
        const auto terminal = value.toObject();
        const auto lifecycle = terminal["lifecycle"].toString();
        if (lifecycle != "canceled" && lifecycle != "ended" && lifecycle != "expired")
            continue;
        const auto id = terminal["id"].toString();
        const auto correlation = terminal["correlationId"].toString();
        for (const auto& old : prior) {
            const auto event = old.toObject();
            if (id == event["id"].toString() || (!correlation.isEmpty() && correlation == event["correlationId"].toString())) {
                stopSounds(QString::fromLatin1(QCryptographicHash::hash(
                    (event["correlationId"].toString(id)).toUtf8(), QCryptographicHash::Sha256).toHex()), "space-weather");
            }
        }
    }
    if (!sequential || !clockTrusted_ || !ledgerHealthy_ || !soundEnabled("space-weather") ||
        !priorStatus_["events"].toArray().isEmpty())
        return;
    for (const auto& value : events) {
        const auto event = value.toObject();
        const auto id = event["id"].toString();
        const auto family = event["family"].toString();
        const auto origin = event["origin"].toString();
        const auto lifecycle = event["lifecycle"].toString();
        const auto kind = event["kind"].toString();
        const auto level = event["level"].toInt();
        const bool official = origin == "official" && kind == "published" && lifecycle == "alert";
        const bool observed = origin == "derived" && kind == "observed" && lifecycle == "observed";
        const auto evidence = event[official ? "issuedAt" : "evidenceAt"].toInteger();
        if ((!official && !observed) || level < 3 || evidence <= 0 || evidence > epoch ||
            epoch - evidence >= 120 || event["notificationEligibleUntil"].toInteger() <= epoch ||
            (family != "flare" && family != "radio" && family != "radiation" && family != "geomagnetic"))
            continue;
        const QString source = official ? "noaa-alerts" : family == "flare" ? "noaa-xray" :
            family == "radiation" ? "noaa-protons" : family == "geomagnetic" ? "noaa-kp" : "noaa-scales";
        const int maximumAge = official ? 180 : family == "flare" ? 300 :
            family == "radiation" ? 1200 : family == "geomagnetic" ? 14400 : 900;
        const bool goodSource = std::any_of(health.cbegin(), health.cend(), [&](const QJsonValue& item) {
            const auto feed = item.toObject();
            const auto at = feed[official ? "lastSuccessAt" : "observedAt"].toInteger();
            return feed["source"].toString() == source && feed["state"].toString() == "fresh" &&
                at > 0 && at <= epoch && epoch - at <= maximumAge;
        });
        if (!goodSource)
            continue;
        const bool unchanged = std::any_of(prior.cbegin(), prior.cend(), [&](const QJsonValue& item) {
            const auto old = item.toObject();
            return old["id"].toString() == id && old["kind"] == event["kind"] && old["lifecycle"] == event["lifecycle"] &&
                old["level"].toInt() >= level && old["notificationEligibleUntil"].toInteger() > 0;
        });
        if (unchanged)
            continue;
        const auto episode = QCryptographicHash::hash(event["correlationId"].toString(id).toUtf8(),
                                                     QCryptographicHash::Sha256).toHex();
        Telegram telegram;
        telegram.id = QString::fromLatin1(episode);
        telegram.reported = QDateTime::fromSecsSinceEpoch(evidence).toUTC();
        const auto hash = QCryptographicHash::hash(QJsonDocument(event).toJson(QJsonDocument::Compact),
                                                   QCryptographicHash::Sha256);
        QString error;
        if (ledger_.ingest({telegram.id, "space-weather", revision, telegram.reported, false, hash}, &error))
            requestSound(telegram, "space-weather", revision, "space-weather", level,
                         policy_[night() ? "nightVolume" : "dayVolume"].toInt(night() ? 25 : 40));
        if (!error.isEmpty()) {
            ledgerHealthy_ = false;
            return;
        }
    }
}

void LiveFeed::requestSound(const Telegram& telegram, const QString& kind, qint64 revision,
                            const QString& sound, int rank, int volume)
{
    const QString family = kind == "tsunami" ? "tsunami-" : kind == "space-weather" ? "space-" : "eew-";
    if (!clockTrusted_ || !ledgerHealthy_ || !alertAvailable_ || !alertSounds_.contains(sound) ||
        muted_.contains(family + telegram.id) || !soundEnabled(sound) || volume < 1 || volume > 100)
        return;
    if (pending_.size() >= 8) {
        status_["queueOverflow"] = status_["queueOverflow"].toInteger() + 1;
        return;
    }
    const auto now = QDateTime::currentDateTimeUtc();
    if (kind != "space-weather" && (!subscribed_ || !connectedAt_.isValid() || telegram.reported < connectedAt_))
        return;
    const int maxAgeMs = kind == "space-weather" ? 120000 : 15000;
    if (telegram.reported.msecsTo(now) >= maxAgeMs)
        return;
    const QString prefix = kind + '/' + telegram.id + '/';
    QString error;
    if (ledger_.hasNotificationAtOrAbove(prefix, rank, &error)) {
        status_["duplicateCount"] = status_["duplicateCount"].toInteger() + 1;
        return;
    }
    if (!error.isEmpty()) {
        ledgerHealthy_ = false;
        return;
    }
    const auto deadline = std::min(now.addMSecs(StartWindowMs), telegram.reported.addMSecs(maxAgeMs));
    const QString key = prefix + QString::number(rank);
    const bool reserved = ledger_.reserve({telegram.id, kind, revision, key, deadline}, &error);
    if (!reserved || !ledger_.transition(key, Ledger::State::Sent, QDateTime::currentDateTimeUtc(), &error)) {
        if (!error.isEmpty())
            ledgerHealthy_ = false;
        return;
    }
    pending_.insert(key, {telegram.id, sound, deadline, false, mono_.elapsed()});
    status_["lastNotificationState"] = "sent";
    emit notificationRequested(QJsonObject{{"type", "alert.play"}, {"eventKey", key},
        {"sound", sound}, {"volume", volume}, {"expiresUtc", stamp(deadline)}});
}

void LiveFeed::handleAlertStatus(const QJsonObject& message)
{
    if (message["type"].toString() == "alert.ready") {
        alertSounds_.clear();
        for (const auto& value : message["sounds"].toArray())
            alertSounds_.insert(value.toString());
        publish();
        return;
    }
    if (message["type"].toString() != "alert.status")
        return;
    const auto key = message["eventKey"].toString();
    auto it = pending_.find(key);
    if (it == pending_.end())
        return;
    const auto state = message["state"].toString();
    QString error;
    if (state == "started" && !it->started) {
        if (ledger_.transition(key, Ledger::State::Started, QDateTime::currentDateTimeUtc(), &error)) {
            it->started = true;
            status_["lastNotificationState"] = state;
        } else {
            stopSounds(it->id, it->sound);
        }
    } else if (state == "finished" || state == "uncertain" || state == "cancelled") {
        const auto target = state == "finished" && it->started ? Ledger::State::Finished
            : state == "cancelled" ? Ledger::State::Cancelled : Ledger::State::Uncertain;
        if (ledger_.transition(key, target, QDateTime::currentDateTimeUtc(), &error))
            status_["lastNotificationState"] = Ledger::stateName(target);
        pending_.erase(it);
    }
    if (!error.isEmpty())
        ledgerHealthy_ = false;
    publish();
}

void LiveFeed::recheckTsunamiSounds()
{
    const auto state = tsunami_.state();
    const auto rows = state["current"].toArray();
    const auto region = effectiveTsunamiCode(QDateTime::currentDateTimeUtc());
    QList<QPair<QString, QString>> stop;
    for (const auto& notice : pending_) {
        if (!notice.sound.startsWith("tsunami-"))
            continue;
        const bool active = std::any_of(rows.cbegin(), rows.cend(), [&](const QJsonValue& value) {
            const auto row = value.toObject();
            if (row["eventId"].toString() != notice.id || row["conflict"] == true)
                return false;
            const int severity = tsunamiSeverity(row["kindCode"].toString());
            return notice.sound == "tsunami-warning" ? severity >= 2 :
                severity > 0 && !region.isEmpty() && row["code"].toString() == region;
        });
        if (!active)
            stop.append({notice.id, notice.sound});
    }
    for (const auto& [id, sound] : stop)
        stopSounds(id, sound);
}

void LiveFeed::stopSounds(QString eventId, QString sound)
{
    QStringList keys;
    for (auto it = pending_.begin(); it != pending_.end();) {
        if ((eventId.isEmpty() || it->id == eventId) && (sound.isEmpty() || it->sound.startsWith(sound))) {
            keys.append(it.key());
            it = pending_.erase(it);
        } else {
            ++it;
        }
    }
    for (const auto& key : keys) {
        QString error;
        if (ledger_.transition(key, Ledger::State::Uncertain, QDateTime::currentDateTimeUtc(), &error))
            status_["lastNotificationState"] = "uncertain";
        if (!error.isEmpty())
            ledgerHealthy_ = false;
        emit notificationCancelled(key);
    }
}

void LiveFeed::publish()
{
    auto state = status_;
    state["connected"] = subscribed_;
    state["cooldownSeconds"] = started_ && enabled() && !socket_ && !ticketPending_
        ? static_cast<int>(std::max<qint64>(0, nextTicketMs_ - mono_.elapsed() + 999) / 1000) : 0;
    state["connectedAt"] = optionallyStamp(connectedAt_);
    state["subscriptionGeneration"] = generation_;
    state["eewGapSince"] = optionallyStamp(gapAt_);
    state["eewGap"] = enabled() && gapAt_.isValid() &&
        (!subscribed_ || utcStamp(status_["lastEewGapEndedAt"]) < gapAt_);
    state["clockTrusted"] = clockTrusted_;
    state["ledgerHealthy"] = ledgerHealthy_;
    state["alertAvailable"] = alertAvailable_ && !alertSounds_.isEmpty();
    state["tsunami"] = tsunami_.state();
    QJsonArray events;
    const auto now = QDateTime::currentDateTimeUtc();
    if (locationConsent()) {
        const QString areaStatus = !enabled() ? "disabled" : !clockTrusted_ ? "clock-untrusted" : monitoringArea_.status;
        state["monitoringArea"] = QJsonObject{{"mode", "worker"}, {"status", areaStatus},
            {"scopes", monitoringArea_.scopeStates}, {"validUntil", optionallyStamp(monitoringArea_.validUntil)}};
    } else {
        const bool hasEew = !effectiveEewCode(now).isEmpty();
        const bool hasTsunami = !effectiveTsunamiCode(now).isEmpty();
        state["monitoringArea"] = QJsonObject{{"mode", "manual"},
            {"status", hasEew || hasTsunami ? "fixed" : "unavailable"},
            {"scopes", QJsonObject{{"eew", hasEew ? "resolved" : "unavailable"},
                                   {"tsunami", hasTsunami ? "resolved" : "unavailable"}}}};
    }
    if (started_ && clockTrusted_ && policy_["eewEnabled"] == true) {
        const auto elapsed = static_cast<uint32_t>(mono_.elapsed());
        const auto selected = eew_.select(now.toSecsSinceEpoch(), elapsed);
        auto item = selected;
        while (item.valid && events.size() < 32) {
            const auto kind = kindName(item.kind);
            const auto id = QString::fromStdString(item.eventId);
            const auto issued = QDateTime::fromSecsSinceEpoch(item.reportEpoch).toUTC();
            const auto target = item.target == eew::Target::In ? "in" : item.target == eew::Target::Out ? "out" : "unknown";
            const QString key = kind + '/' + id;
            const auto details = eewDetails_.value(key);
            QJsonObject event{{"eventKey", key}, {"kind", "eew"},
                {"category", kind}, {"title", item.kind == eew::Kind::Warning ? "緊急地震速報（警報）" : "緊急地震速報（予報）"},
                {"major", item.kind == eew::Kind::Warning}, {"training", false}, {"target", target},
                {"muted", muted_.contains("eew-" + id)},
                {"expiresAt", stamp(issued.addSecs(30))}, {"reportedAt", stamp(issued)},
                {"forecastIntensity", QString::fromStdString(item.intensity)},
                {"hypocenter", QString::fromStdString(item.hypocenter)}};
            for (const auto& field : {"revision", "receivedAt", "latitude", "longitude"})
                if (details.contains(field))
                    event[field] = details[field];
            events.append(event);
            item = eew_.selectNext(now.toSecsSinceEpoch(), elapsed, item.eventId, item.kind);
            if (item.eventId == selected.eventId && item.kind == selected.kind)
                break;
        }
    }
    if (policy_["tsunamiEnabled"] == true) {
        const auto rows = state["tsunami"].toObject()["current"].toArray();
        QMap<QString, QJsonObject> strongest;
        QSet<QString> monitoredEvents;
        const auto region = effectiveTsunamiCode(now);
        for (const auto& value : rows) {
            const auto row = value.toObject();
            const auto id = row["eventId"].toString();
            const auto issued = utcStamp(row["reportedAt"]);
            if (!row["live"].toBool() || row["conflict"] == true || issued.msecsTo(now) > 30000)
                continue;
            if (!region.isEmpty() && row["code"].toString() == region)
                monitoredEvents.insert(id);
            const auto previous = strongest.value(id);
            const auto severity = tsunamiSeverity(row["kindCode"].toString());
            const auto previousSeverity = tsunamiSeverity(previous["kindCode"].toString());
            if (severity > previousSeverity || (severity == previousSeverity &&
                    issued > utcStamp(previous["reportedAt"])))
                strongest[id] = row;
        }
        for (auto candidate = strongest.cbegin(); candidate != strongest.cend() && events.size() < 32; ++candidate) {
            const auto& row = candidate.value();
            const auto id = candidate.key();
            const auto issued = utcStamp(row["reportedAt"]);
            const bool major = tsunamiSeverity(row["kindCode"].toString()) >= 2;
            const QString target = monitoredEvents.contains(id) ? "in" : !region.isEmpty() ? "out" :
                monitoringArea_.validUntil > now && clockTrusted_ &&
                monitoringArea_.scopeStates["tsunami"].toString() == "not_applicable" ? "not_applicable" : "unknown";
            const QJsonObject event{{"eventKey", "tsunami/" + id}, {"kind", "tsunami"},
                {"target", target}, {"title", row["kind"]}, {"major", major}, {"training", false},
                {"muted", muted_.contains("tsunami-" + id)},
                {"reportedAt", row["reportedAt"]}, {"expiresAt", stamp(issued.addSecs(30))}};
            if (major)
                events.prepend(event);
            else
                events.append(event);
        }
    }
    QJsonArray quakes;
    for (auto it = liveQuakes_.begin(); it != liveQuakes_.end();) {
        if (utcStamp(it.value()["reportedAt"]).secsTo(now) > 86400)
            it = liveQuakes_.erase(it);
        else {
            quakes.append(it.value());
            ++it;
        }
    }
    state["earthquakes"] = quakes;
    for (auto detail = eewDetails_.begin(); detail != eewDetails_.end();) {
        if (utcStamp(detail.value()["receivedAt"]).secsTo(now) > 35)
            detail = eewDetails_.erase(detail);
        else
            ++detail;
    }
    if (!clockTrusted_ || noticeExpires_ <= now)
        notice_ = {};
    state["notice"] = notice_.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(notice_);
    state["events"] = events;
    state["active"] = events.isEmpty() ? QJsonValue(QJsonValue::Null) : events.first();
    if (state != priorStatus_) {
        priorStatus_ = state;
        emit stateChanged(state);
    }
}

} // namespace pixovue::disaster
