#include "service.h"
#include "WeatherVisual.hpp"
#include "ledger.h"
#include "settings.h"
#include <QTimeZone>
#include <QFileInfo>

#include <QCryptographicHash>
#include <QPointer>
#include <algorithm>
#include <QFile>
#include <sys/stat.h>
#include <sys/timex.h>

#ifdef PIXOVUE_HAS_RUNTIME_WATCHDOG
#include "ServiceWatchdog.hpp"
#endif

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>
#include <utility>
#include <QUuid>

#ifdef Q_OS_LINUX
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace pixovue::core {
namespace {

// Keep the compact icon category separate from the localized label. The WMO
// code distinguishes conditions such as partly cloudy and overcast.
QString iconCategory(WeatherKind kind) {
    using K = WeatherKind;
    switch (kind) {
    case K::Clear:
    case K::MostlyClear: return QStringLiteral("clear");
    case K::PartlyCloudy:
    case K::Overcast: return QStringLiteral("cloudy");
    case K::Fog:
    case K::IceFog: return QStringLiteral("fog");
    case K::Drizzle:
    case K::FreezingDrizzle:
    case K::Rain:
    case K::FreezingRain:
    case K::RainShower: return QStringLiteral("rain");
    case K::Snow:
    case K::SnowGrains:
    case K::SnowShower: return QStringLiteral("snow");
    case K::Thunder:
    case K::Hail: return QStringLiteral("thunderstorm");
    case K::Unknown: return QStringLiteral("unknown");
    }
    return QStringLiteral("unknown");
}

void setCondition(QJsonObject &item, const QJsonValue &code) {
    if (!code.isDouble()) {
        item["condition"] = QJsonValue::Null;
        item["conditionLabel"] = QJsonValue::Null;
        return;
    }
    const auto visual = weatherVisual(code.toInt(-1));
    item["condition"] = iconCategory(visual.kind);
    item["conditionLabel"] = QString::fromUtf8(visual.label);
}

QJsonValue numberOrNull(const QJsonObject &object, const QString &key) {
    const QJsonValue value = object.value(key);
    return value.isDouble() ? value : QJsonValue(QJsonValue::Null);
}

bool clockSynchronized()
{
    struct timex status {};
    const auto result = ::adjtimex(&status);
    return result >= 0 && result != TIME_ERROR && (status.status & STA_UNSYNC) == 0;
}

} // namespace

Service::Service(QString socketPath, QString databasePath, bool fixtureOnly,
                 QVector<quint32> allowedUids, QObject *parent)
    : QObject(parent), socketPath_(std::move(socketPath)),
      databasePath_(std::move(databasePath)), fixtureOnly_(fixtureOnly),
      allowedUids_(std::move(allowedUids)),
      generation_(QUuid::createUuid().toString(QUuid::WithoutBraces)) {
#ifdef Q_OS_LINUX
    const quint32 ownUid = static_cast<quint32>(::geteuid());
    if (!allowedUids_.contains(ownUid)) allowedUids_.append(ownUid);
#endif
    state_ = {{QStringLiteral("core"), QJsonObject{
                  {QStringLiteral("ready"), false},
                  {QStringLiteral("fixtureMode"), fixtureOnly_},
                  {QStringLiteral("networkState"), QStringLiteral("offline")},
                  {QStringLiteral("connected"), false},
                  {QStringLiteral("lastSyncUtc"), QJsonValue(QJsonValue::Null)}}},
              {QStringLiteral("clock"), QJsonObject{
                  {QStringLiteral("utc"), QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},
                  {QStringLiteral("timezone"), QStringLiteral("Asia/Tokyo")},
                  {QStringLiteral("ntpSynced"), QJsonValue(QJsonValue::Null)}}},
              {QStringLiteral("weather"), QJsonObject{
                  {QStringLiteral("status"), QStringLiteral("unavailable")},
                  {QStringLiteral("source"), QJsonObject{
                      {QStringLiteral("name"), QStringLiteral("none")},
                      {QStringLiteral("observedAt"), QJsonValue(QJsonValue::Null)},
                      {QStringLiteral("fetchedAt"), QJsonValue(QJsonValue::Null)},
                      {QStringLiteral("expiresAt"), QJsonValue(QJsonValue::Null)}}},
                  {QStringLiteral("current"), QJsonObject{
                      {QStringLiteral("temperatureC"), QJsonValue(QJsonValue::Null)},
                      {QStringLiteral("humidityPercent"), QJsonValue(QJsonValue::Null)},
                      {QStringLiteral("weatherCode"), QJsonValue(QJsonValue::Null)},
                      {QStringLiteral("condition"), QJsonValue(QJsonValue::Null)},
                      {QStringLiteral("conditionLabel"), QJsonValue(QJsonValue::Null)}}},
                  {QStringLiteral("forecast"), QJsonArray{}},
                  {QStringLiteral("daily"), QJsonArray{}}}}};

    connect(&server_, &QLocalServer::newConnection, this, &Service::acceptConnections);
    server_.setSocketOptions(QLocalServer::UserAccessOption | QLocalServer::GroupAccessOption);
    state_.insert(QStringLiteral("selectedScene"), QStringLiteral("clock_weather"));
    state_["settings"] = defaultSettings();
    state_["disasters"] = QJsonObject{{"phase", "disabled"}, {"active", QJsonValue::Null}};
    state_["audio"] = QJsonObject{{"connected", false}, {"available", false}};
    clockTimer_.setInterval(1000);
    connect(&clockTimer_, &QTimer::timeout, this, &Service::tickClock);
}

Service::~Service() {
    clockTimer_.stop();
    server_.close();
    for (auto *peer : clients_.keys()) {
        disconnect(peer, nullptr, this, nullptr);
        peer->abort();
    }
    clients_.clear();
    if (database_.isValid()) {
        const QString connectionName = database_.connectionName();
        database_.close();
        database_ = QSqlDatabase{};
        QSqlDatabase::removeDatabase(connectionName);
    }
}

bool Service::initializeDatabase(QString *error) {
    const QString connectionName = QStringLiteral("pixovue-core-%1").arg(generation_);
    database_ = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
    database_.setDatabaseName(databasePath_);
    if (!database_.open()) {
        if (error) *error = database_.lastError().text();
        return false;
    }
    QSqlQuery query(database_);
    if (!query.exec(QStringLiteral("PRAGMA journal_mode=WAL")) ||
        !query.exec(QStringLiteral("PRAGMA synchronous=FULL")) ||
        !query.exec(QStringLiteral("CREATE TABLE IF NOT EXISTS meta (key TEXT PRIMARY KEY, value TEXT NOT NULL)")) ||
        !query.exec(QStringLiteral("CREATE TABLE IF NOT EXISTS state (id INTEGER PRIMARY KEY CHECK(id=1), json TEXT NOT NULL, revision INTEGER NOT NULL)")) ||
        !query.exec(QStringLiteral("CREATE TABLE IF NOT EXISTS alert_ledger (event_key TEXT PRIMARY KEY, status TEXT NOT NULL, updated_at TEXT NOT NULL)"))) {
        if (error) *error = query.lastError().text();
        return false;
    }
    if (!query.exec(QStringLiteral("INSERT OR IGNORE INTO meta(key,value) VALUES('schema_version','1')")) ||
        !query.exec(QStringLiteral("SELECT value FROM meta WHERE key='schema_version'")) ||
        !query.next() || query.value(0).toString() != QStringLiteral("1")) {
        if (error) *error = query.lastError().isValid()
            ? query.lastError().text() : QStringLiteral("unsupported_database_schema");
        return false;
    }
    return true;
}

bool Service::start(QString *error) {
    if (!initializeDatabase(error))
        return false;
    if (fixtureOnly_) {
        fixtureLedger_ = std::make_unique<disaster::Ledger>(databasePath_ + ".fixture-ledger");
        if (!fixtureLedger_->open(error))
            return false;
    }
    socketLock_ = std::make_unique<QLockFile>(socketPath_ + ".lock");
    socketLock_->setStaleLockTime(0);
    if (!socketLock_->tryLock()) {
        if (error) *error = QStringLiteral("socket_in_use");
        return false;
    }
    QSqlQuery stored(database_);
    if (stored.exec(QStringLiteral("SELECT json, revision FROM state WHERE id=1")) && stored.next()) {
        QJsonParseError parseError{};
        const QJsonDocument doc = QJsonDocument::fromJson(stored.value(0).toByteArray(), &parseError);
        if (parseError.error == QJsonParseError::NoError && doc.isObject()) {
            const QJsonObject restored = doc.object();
            if (fixtureOnly_ && restored.value(QStringLiteral("core")).toObject().value(QStringLiteral("fixtureMode")) == true &&
                restored.contains(QStringLiteral("clock")) && restored.contains(QStringLiteral("weather"))) {
                state_["clock"] = restored["clock"];
                state_["weather"] = restored["weather"];
                state_["core"] = restored["core"];
                state_.insert(QStringLiteral("selectedScene"), QStringLiteral("clock_weather"));
                revision_ = qMax<quint64>(1, stored.value(1).toULongLong());
                QJsonObject core = state_.value(QStringLiteral("core")).toObject();
                core.insert(QStringLiteral("ready"), true);
                state_.insert(QStringLiteral("core"), core);
            }
        }
    }
    QJsonObject settings = defaultSettings();
    stored.prepare("SELECT value FROM meta WHERE key=?");
    stored.addBindValue(fixtureOnly_ ? "settings.fixture.v1" : "settings.live.v1");
    if (!stored.exec()) {
        if (error) *error = "settings_query_failed";
        return false;
    }
    if (stored.next() && !applySettings(settings, QJsonDocument::fromJson(stored.value(0).toByteArray()).object()))
        state_["settingsError"] = "invalid_stored_settings";
    state_["settings"] = settings;
    stored.finish();
    const auto socketBytes = QFile::encodeName(socketPath_);
    struct stat existing {};
    if (::lstat(socketBytes.constData(), &existing) == 0 && S_ISSOCK(existing.st_mode) &&
        existing.st_uid == ::geteuid()) {
        QLocalSocket existingServer;
        existingServer.connectToServer(socketPath_);
        if (!existingServer.waitForConnected(100) &&
            existingServer.error() == QLocalSocket::ConnectionRefusedError)
            QLocalServer::removeServer(socketPath_);
    }
    if (!server_.listen(socketPath_)) {
        if (error) *error = server_.errorString();
        return false;
    }
    QJsonObject core = state_.value(QStringLiteral("core")).toObject();
    core.insert(QStringLiteral("ready"), true);
    core.insert(QStringLiteral("fixtureMode"), fixtureOnly_);
    core["version"] = PIXOVUE_LINUX_VERSION;
    core["commit"] = PIXOVUE_LINUX_COMMIT;
    core["ipc"] = ipc::kVersion;
    core["schema"] = 1;
    core["database"] = "ready";
    core["uiConnected"] = false;
    core["alertConnected"] = false;
    state_.insert(QStringLiteral("core"), core);
    ++revision_;
    updateDisplay();
    tickClock();
    persistState();
#ifdef PIXOVUE_HAS_RUNTIME_WATCHDOG
    pixovue::linuxapp::announceServiceReady(this);
#endif
    clockTimer_.start();
    return true;
}

QJsonObject Service::normalizedWeather(const QJsonObject &fixture, QString *error) const {
    const QJsonObject payload = fixture.value(QStringLiteral("payload")).toObject();
    if (!fixture.value(QStringLiteral("status")).isString()) {
        if (error) *error = QStringLiteral("weather_fixture_missing_status");
        return {};
    }
    const auto sourceStatus = fixture.value("status").toString();
    const auto status = sourceStatus == "ok" ? payload.value("status").toString(sourceStatus) : sourceStatus;
    if (status != QStringLiteral("ok") && status != QStringLiteral("partial") &&
        status != QStringLiteral("stale") && status != QStringLiteral("unavailable")) {
        if (error) *error = QStringLiteral("weather_fixture_invalid_status");
        return {};
    }
    if (status != QStringLiteral("unavailable") && payload.isEmpty()) {
        if (error) *error = QStringLiteral("weather_fixture_missing_payload");
        return {};
    }
    const QJsonObject current = payload.value(QStringLiteral("current")).toObject();
    QJsonObject currentView{
        {QStringLiteral("temperatureC"), numberOrNull(current, QStringLiteral("temperature_c"))},
        {QStringLiteral("humidityPercent"), numberOrNull(current, QStringLiteral("humidity_pct"))},
        {QStringLiteral("weatherCode"), numberOrNull(current, QStringLiteral("weather_code"))}};
    const auto metrics = payload["metrics"].toObject()["current"].toObject();
    currentView["apparentTemperatureC"] = numberOrNull(metrics, "feels_like_c");
    if (qAbs(currentView["apparentTemperatureC"].toDouble()) > 120.0)
        currentView["apparentTemperatureC"] = QJsonValue::Null;
    currentView["windMps"] = metrics["wind_mps_x10"].isDouble()
        && metrics["wind_mps_x10"].toDouble() >= 0 && metrics["wind_mps_x10"].toDouble() <= 1500
        ? QJsonValue(metrics["wind_mps_x10"].toDouble() / 10.0) : QJsonValue(QJsonValue::Null);
    setCondition(currentView, currentView.value(QStringLiteral("weatherCode")));

    QJsonArray forecast;
    const QJsonArray hourly = payload.value(QStringLiteral("hourly")).toArray();
    if (hourly.size() > 168) {
        if (error) *error = QStringLiteral("weather_fixture_hourly_limit_exceeded");
        return {};
    }
    for (const QJsonValue &rowValue : hourly) {
        if (!rowValue.isObject()) continue;
        const QJsonObject row = rowValue.toObject();
        const QJsonValue code = numberOrNull(row, QStringLiteral("weather_code"));
        const QString timestamp = row.value(QStringLiteral("time")).toString();
        if (timestamp.isEmpty()) continue;
        QJsonObject item{
            {QStringLiteral("date"), timestamp.left(10)},
            {QStringLiteral("time"), timestamp},
            {QStringLiteral("conditionCode"), code},
            {QStringLiteral("temperatureC"), numberOrNull(row, QStringLiteral("temperature_c"))},
            {QStringLiteral("rainChancePercent"), numberOrNull(row, QStringLiteral("precipitation_pct"))}};
        setCondition(item, code);
        forecast.append(item);
    }

    QJsonArray daily;
    const QJsonArray dailyRows = payload.value(QStringLiteral("daily")).toArray();
    if (dailyRows.size() > 7) {
        if (error) *error = QStringLiteral("weather_fixture_daily_limit_exceeded");
        return {};
    }
    for (const QJsonValue &rowValue : dailyRows) {
        if (!rowValue.isObject()) continue;
        const QJsonObject row = rowValue.toObject();
        const QString date = row.value(QStringLiteral("date")).toString();
        if (date.isEmpty()) continue;
        const QJsonValue code = numberOrNull(row, QStringLiteral("weather_code"));
        QJsonObject item{
            {QStringLiteral("date"), date},
            {QStringLiteral("conditionCode"), code},
            {QStringLiteral("minTemperatureC"), numberOrNull(row, QStringLiteral("min_c"))},
            {QStringLiteral("maxTemperatureC"), numberOrNull(row, QStringLiteral("max_c"))},
            {QStringLiteral("rainChancePercent"), numberOrNull(row, QStringLiteral("precipitation_pct"))}};
        setCondition(item, code);
        daily.append(item);
    }

    return {{QStringLiteral("status"), status},
            {QStringLiteral("source"), QJsonObject{
                {QStringLiteral("name"), fixture.value(QStringLiteral("source"))},
                {QStringLiteral("observedAt"), fixture.value(QStringLiteral("observedAt"))},
                {QStringLiteral("fetchedAt"), fixture.value(QStringLiteral("fetchedAt"))},
                {QStringLiteral("expiresAt"), fixture.value(QStringLiteral("expiresAt"))}}},
            {"location", QJsonObject{{"label", payload["location"].toObject()["label"].toString().left(120)},
                                      {"siteId", payload["location"].toObject()["site_id"].toString().left(16)}}},
            {QStringLiteral("current"), currentView},
            {QStringLiteral("forecast"), forecast},
            {QStringLiteral("daily"), daily}};
}

bool Service::loadWeatherFixture(const QJsonObject &fixture, QString *error) {
    const QJsonObject weather = normalizedWeather(fixture, error);
    if (weather.isEmpty()) return false;
    state_.insert(QStringLiteral("weather"), weather);
    const QDateTime fetched = QDateTime::fromString(
        fixture.value(QStringLiteral("fetchedAt")).toString(), Qt::ISODateWithMs);
    QJsonObject core = state_.value(QStringLiteral("core")).toObject();
    core.insert(QStringLiteral("lastSyncUtc"), fetched.isValid()
        ? QJsonValue(fetched.toUTC().toString(Qt::ISODateWithMs))
        : QJsonValue(QJsonValue::Null));
    state_.insert(QStringLiteral("core"), core);
    ++revision_;
    persistState();
    publishState();
    return true;
}

bool Service::ingestWeather(const QJsonObject &envelope, QString *error) {
    return loadWeatherFixture(envelope, error);
}

void Service::setSceneModel(const QString &sceneId, QJsonObject model) {
    static const QStringList supported{
        "weather", "gallery", "journey", "disasters", "indoor", "markets", "news", "astronomy",
        "earth", "outdoor-conditions", "air-quality", "space-weather", "traffic", "transit",
        "fuel-prices", "cost-of-living", "cost", "my-infra", "internet-health", "infra",
        "infra-regions", "infra-event", "journey-elevation", "infra-world", "internet-health-world", "satellite", "day-night",
        "weather-alert", "typhoon", "quake-history", "tsunami-history", "space-weather-alert", "reports", "rotationSignals"
    };
    if (!supported.contains(sceneId) || model.size() > 128 || state_.value(sceneId) == model)
        return;
    // An oversized provider response may not evict an alert or disconnect every UI client.
    auto candidate = state_;
    candidate.insert(sceneId, model);
    if (QJsonDocument(candidate).toJson(QJsonDocument::Compact).size() > ipc::kMaxFrameBytes - 32768) {
        for (const auto &key : {"gallery", "earth", "satellite"}) {
            if (sceneId == key) continue;
            auto prior = candidate.value(key).toObject();
            if (!prior.isEmpty()) candidate[key] = QJsonObject{{"status","unavailable"},{"reasonCode","memory_limit"}};
        }
        if (sceneId != "disasters" &&
            QJsonDocument(candidate).toJson(QJsonDocument::Compact).size() > ipc::kMaxFrameBytes - 32768)
            candidate[sceneId] = QJsonObject{{"status","unavailable"},{"reasonCode","ipc_limit"}};
    }
    state_ = candidate;
    ++revision_;
    publishState();
    if (sceneId == "space-weather-alert")
        emit spaceWeatherReceived(candidate[sceneId].toObject()["payload"].toObject());
}

void Service::setNetworkStatus(const QString &status) {
    static const QStringList allowed{QStringLiteral("online"), QStringLiteral("offline"),
        QStringLiteral("connecting"), QStringLiteral("degraded"), QStringLiteral("unknown"),
        QStringLiteral("authentication"), QStringLiteral("unconfigured"), QStringLiteral("rate_limited"),
        QStringLiteral("network")};
    if (!allowed.contains(status)) return;
    QJsonObject core = state_.value(QStringLiteral("core")).toObject();
    if (core.value(QStringLiteral("networkState")) == status) return;
    core.insert(QStringLiteral("networkState"), status);
    core.insert(QStringLiteral("connected"), status == QStringLiteral("online"));
    state_.insert(QStringLiteral("core"), core);
    ++revision_;
    persistState();
    publishState();
}

void Service::acceptConnections() {
    while (QLocalSocket *socket = server_.nextPendingConnection()) {
        if (clients_.size() >= 32 || !checkPeer(socket)) {
            socket->abort();
            socket->deleteLater();
            continue;
        }
        socket->setReadBufferSize(static_cast<qint64>(ipc::kMaxFrameBytes) + 4);
        clients_.insert(socket, Client{});
        QTimer::singleShot(5000, socket, [this, socket] {
            const auto it = clients_.constFind(socket);
            if (it != clients_.cend() && !it.value().welcomed) socket->abort();
        });
        connect(socket, &QLocalSocket::readyRead, this, &Service::readClient);
        connect(socket, &QLocalSocket::disconnected, this, &Service::closeClient);
    }
}

bool Service::checkPeer(QLocalSocket *socket) const {
#ifdef Q_OS_LINUX
    struct ucred credentials {};
    socklen_t length = sizeof(credentials);
    if (::getsockopt(static_cast<int>(socket->socketDescriptor()), SOL_SOCKET, SO_PEERCRED,
                     &credentials, &length) != 0)
        return false;
    return allowedUids_.contains(static_cast<quint32>(credentials.uid));
#else
    Q_UNUSED(socket)
    return false;
#endif
}

void Service::readClient() {
    auto *socket = qobject_cast<QLocalSocket *>(sender());
    if (!socket || !clients_.contains(socket)) return;
    Client &client = clients_[socket];
    if (!client.decoder.append(socket->readAll())) {
        socket->abort();
        return;
    }
    for (const QJsonObject &message : client.decoder.takeFrames()) {
        if (!clients_.contains(socket)) break;
        if (!client.window.isValid() || client.window.elapsed() >= 1000) {
            client.window.start();
            client.messages = 0;
        }
        if (++client.messages > 64 || !processMessage(socket, client, message)) {
            socket->disconnectFromServer();
            return;
        }
    }
}

bool Service::processMessage(QLocalSocket *socket, Client &client,
                             const QJsonObject &message) {
    if (message.value(QStringLiteral("v")).toInt() != ipc::kVersion)
        return false;
    const QString type = message.value(QStringLiteral("type")).toString();
    if (!client.welcomed) {
        const QString role = message.value(QStringLiteral("role")).toString();
        const QString clientId = message.value(QStringLiteral("clientId")).toString();
        if (type != QStringLiteral("hello") || clientId.isEmpty() || clientId.size() > 128 ||
            (role != QStringLiteral("ui") && role != QStringLiteral("alert") &&
             role != QStringLiteral("cli")))
            return false;
        if (role == "alert" && alert_ && alert_ != socket) return false;
        if (role == "alert") alert_ = socket;
        client.role = role;
        client.welcomed = true;
        if (role != "cli") QTimer::singleShot(0, this, &Service::updatePeers);
        sendMessage(socket, ipc::makeSnapshot(generation_, revision_, stateFor(client.role)));
        return true;
    }
    if (type == QStringLiteral("snapshot")) {
        sendMessage(socket, ipc::makeSnapshot(generation_, revision_, stateFor(client.role)));
        return true;
    }
    if (type == "settings.update" && client.role == "ui") {
        const auto patch = message["data"].toObject()["patch"].toObject();
        auto next = state_["settings"].toObject();
        const bool reset = patch.size() == 1 && patch.value("reset") == true;
        if (reset) next = defaultSettings();
        const bool valid = reset || applySettings(next, patch);
        const bool saved = valid && storeSettings(next);
        if (saved) {
            state_["settings"] = next;
            state_.remove("settingsError");
            if (!next["journeyConsent"].toBool()) {
                state_.remove("journey");
                state_.remove("journey-elevation");
            }
            updateDisplay();
            ++revision_;
            publishState();
            emit settingsChanged(next);
        }
        sendMessage(socket, {{"v", ipc::kVersion}, {"type", "settings.result"}, {"ok", saved},
            {"code", saved ? "saved" : valid ? "storage_failed" : "invalid_settings"}});
        return true;
    }
    if (type == "alert.mute" && client.role == "ui") {
        auto disaster = state_["disasters"].toObject();
        auto active = disaster["active"].toObject();
        const auto key = message["eventKey"].toString();
        if (!fixtureOnly_) {
            for (const auto &event : disaster["events"].toArray()) {
                if (!key.isEmpty() && key == event.toObject()["eventKey"].toString()) {
                    emit alertMuted(key);
                    break;
                }
            }
        } else if (!key.isEmpty() && key == active["eventKey"].toString()) {
            active["muted"] = true;
            disaster["active"] = active;
            setSceneModel("disasters", disaster);
        }
        return true;
    }
    if ((type == "alert.status" || type == "alert.ready") && socket == alert_ && !fixtureOnly_) {
        if (QJsonDocument(message).toJson(QJsonDocument::Compact).size() > 4096) return false;
        auto audio = state_["audio"].toObject();
        if (type == "alert.ready") {
            const auto sounds = message["sounds"].toArray();
            audio["chimeReady"] = sounds.contains("chime");
            audio["available"] = sounds.size() > (sounds.contains("chime") ? 1 : 0);
            audio["connected"] = true;
            emit alertAvailable(audio["available"].toBool());
        } else {
            audio["lastDelivery"] = message["state"].toString().left(24);
        }
        state_["audio"] = audio;
        ++revision_;
        publishState();
        emit alertStatus(message);
        return true;
    }
    if (type == QStringLiteral("scene.select")) {
        if (client.role != QStringLiteral("ui")) return false;
        const QString sceneId = message.value(QStringLiteral("sceneId")).toString();
        static const QRegularExpression safeId(QStringLiteral("^[a-z0-9][a-z0-9_-]{0,63}$"));
        const bool galleryDetail = QRegularExpression(QStringLiteral("^gallery-(?:detail|artwork):[0-9a-f]{64}$")).match(sceneId).hasMatch();
        static const QRegularExpression newsPart("^news-part:[0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12}:(?:0|[1-9][0-9]{0,9}):[a-f0-9]{64}$");
        static const QRegularExpression elevation("^journey-elevation:[0-9]{4}-[0-9]{2}-[0-9]{2}$");
        static const QRegularExpression infraEvent("^infra-event:[A-Za-z0-9:_-]{1,190}(?:~[A-Za-z0-9_-]{1,192})?$");
        static const QRegularExpression favorite("^market-favorite:[A-Z0-9][A-Z0-9._-]{0,31}\\.[A-Z0-9]{2,8}$");
        if (!favorite.match(sceneId).hasMatch() && !infraEvent.match(sceneId).hasMatch() &&
            !safeId.match(sceneId).hasMatch() && !galleryDetail &&
            !newsPart.match(sceneId).hasMatch() && !elevation.match(sceneId).hasMatch()) return false;
        if (sceneId == "quake-history-next" || sceneId == "tsunami-history-next" ||
            sceneId.startsWith("gallery-artwork:") || sceneId.startsWith("market-favorite:")) {
            emit sceneSelected(sceneId);
            return true;
        }
        state_.insert(QStringLiteral("selectedScene"), sceneId);
        ++revision_;
        publishState();
        emit sceneSelected(sceneId);
        return true;
    }
    if (type == QStringLiteral("fixture.replay")) {
        if (!fixtureOnly_ || client.role != QStringLiteral("cli")) return false;
        QString error;
        const auto fixture = message.value(QStringLiteral("fixture")).toObject();
        const bool applied = fixture.contains("trainingEvent") ? replayDisaster(fixture, &error)
                                                                 : loadWeatherFixture(fixture, &error);
        if (!applied) {
            sendMessage(socket, QJsonObject{{QStringLiteral("type"), QStringLiteral("error")},
                                            {QStringLiteral("v"), ipc::kVersion},
                                            {QStringLiteral("code"), error}});
            return true;
        }
        return true;
    }
    if (type == "fixture.alert-ack" && fixtureOnly_ && client.role == "alert" && fixtureLedger_) {
        const auto key = message["eventKey"].toString();
        if (key.isEmpty() || key.size() > 160)
            return false;
        const auto now = QDateTime::currentDateTimeUtc();
        using State = disaster::Ledger::State;
        if (fixtureLedger_->transition(key, State::Started, now) &&
            fixtureLedger_->transition(key, State::Finished, now)) {
            const auto current = state_.value("disasters").toObject();
            setSceneModel("disasters", QJsonObject{{"active", current["active"]},
                                                   {"simulatedDelivery", "finished"}});
        }
        return true;
    }
    return false;
}

bool Service::replayDisaster(const QJsonObject& fixture, QString* error)
{
    constexpr int maximumSeconds = 180;
    const auto fail = [error](const QString& reason) {
        if (error) *error = reason;
        return false;
    };
    const auto event = fixture.value("trainingEvent").toObject();
    const auto id = event["id"].toString();
    const auto kind = event["kind"].toString();
    const auto revision = event["revision"].toInt(-1);
    const int duration = event["durationSeconds"].toInt();
    static const QRegularExpression idPattern("^[a-zA-Z0-9._-]{1,64}$");
    if (!fixtureLedger_ || event["synthetic"] != true || !idPattern.match(id).hasMatch() ||
        (kind != "eew" && kind != "tsunami" && kind != "space-weather") ||
        revision < 0 || duration < 1 || duration > maximumSeconds)
        return fail("invalid_training_event");
    const auto now = QDateTime::currentDateTimeUtc();
    const auto cancelled = event["cancelled"] == true;
    const auto hash = QCryptographicHash::hash(QJsonDocument(event).toJson(QJsonDocument::Compact),
                                               QCryptographicHash::Sha256);
    if (!fixtureLedger_->ingest({id, kind, revision, now, cancelled, hash}))
        return fail("training_revision_ignored_or_ledger_unavailable");
    const auto key = kind + ":" + id;
    const auto expires = now.addSecs(duration);
    const auto title = kind == "eew" ? QStringLiteral("緊急地震速報（訓練）")
        : kind == "tsunami" ? QStringLiteral("津波情報（訓練）") : QStringLiteral("宇宙天気速報（訓練）");
    const auto active = QJsonObject{{"eventKey", key}, {"kind", kind}, {"title", title},
                                   {"major", kind != "space-weather"}, {"training", true}, {"synthetic", true},
                                   {"expiresAt", expires.toString(Qt::ISODateWithMs)}};
    const auto prior = state_.value("disasters").toObject()["active"].toObject();
    if (cancelled) {
        if (prior["eventKey"] == key)
            setSceneModel("disasters", QJsonObject{{"active", QJsonValue::Null}, {"simulatedDelivery", "cancelled"}});
        else {
            ++revision_;
            publishState();
        }
        return true;
    }
    const auto alert = std::find_if(clients_.cbegin(), clients_.cend(), [](const auto& c) {
        return c.welcomed && c.role == "alert";
    });
    QPointer<QLocalSocket> alertSocket = alert == clients_.cend() ? nullptr : alert.key();
    auto delivered = QStringLiteral("not_dispatched");
    if (alertSocket && fixtureLedger_->reserve({id, kind, revision, key, expires}) &&
        fixtureLedger_->transition(key, disaster::Ledger::State::Sent))
        delivered = QStringLiteral("sent");
    setSceneModel("disasters", QJsonObject{{"active", active}, {"simulatedDelivery", delivered}});
    if (alertSocket && delivered == "sent")
        sendMessage(alertSocket, QJsonObject{{"v", ipc::kVersion}, {"type", "fixture.alert"},
                                             {"eventKey", key}, {"synthetic", true}});
    return true;
}

QJsonObject Service::stateFor(const QString &role) const
{
    // Audio never receives a photo, location trace or arbitrary news text.
    if (role == "alert") return {{"core", state_.value("core")}, {"clock", state_.value("clock")}};
    return state_;
}

bool Service::storeSettings(const QJsonObject &settings)
{
    QSqlQuery query(database_);
    query.prepare("INSERT INTO meta(key,value) VALUES(?,?) ON CONFLICT(key) DO UPDATE SET value=excluded.value");
    query.addBindValue(fixtureOnly_ ? "settings.fixture.v1" : "settings.live.v1");
    query.addBindValue(QJsonDocument(settings).toJson(QJsonDocument::Compact));
    return query.exec();
}

void Service::updateDisplay()
{
    const bool trusted = state_["clock"].toObject()["ntpSynced"].toBool();
    const auto now = QDateTime::currentDateTimeUtc().toTimeZone(QTimeZone("Asia/Tokyo"));
    state_["display"] = QJsonObject{{"night", trusted && nightAt(state_["settings"].toObject(), now.time())}};
    auto core = state_["core"].toObject();
    core["maintenance"] = QFileInfo::exists("/etc/pixovue/maintenance");
    QFile phase("/var/lib/pixovue-update/status");
    if (phase.open(QIODevice::ReadOnly)) {
        const auto value = QString::fromLatin1(phase.read(40)).trimmed();
        if (QStringList{"installing","verifying","complete","failed","rollback","rolled_back"}.contains(value))
            core["updatePhase"] = value;
    }
    state_["core"] = core;
}

void Service::updatePeers()
{
    auto core = state_["core"].toObject();
    core["uiConnected"] = std::any_of(clients_.cbegin(), clients_.cend(), [](const Client &c) {
        return c.welcomed && c.role == "ui";
    });
    core["alertConnected"] = !alert_.isNull();
    if (core == state_["core"]) return;
    state_["core"] = core;
    auto audio = state_["audio"].toObject();
    audio["connected"] = !alert_.isNull();
    if (!alert_) audio["available"] = false;
    state_["audio"] = audio;
    ++revision_;
    publishState();
}

void Service::dispatchAlert(QJsonObject message)
{
    if (fixtureOnly_ || !alert_ || message["eventKey"].toString().isEmpty()) return;
    message["type"] = "alert.play";
    message["v"] = ipc::kVersion;
    sendMessage(alert_, message);
}

void Service::cancelAlert(const QString &key)
{
    if (!fixtureOnly_ && alert_ && !key.isEmpty())
        sendMessage(alert_, {{"v", ipc::kVersion}, {"type", "alert.cancel"}, {"eventKey", key}});
}

void Service::sendMessage(QLocalSocket *socket, const QJsonObject &message) {
    if (!socket || !clients_.contains(socket)) return;
    const QByteArray frame = ipc::encodeFrame(message);
    if (frame.isEmpty() || socket->bytesToWrite() > ipc::kMaxFrameBytes) {
        socket->abort();
        return;
    }
    socket->write(frame);
    socket->flush();
}

void Service::publishState() {
    const QJsonObject delta{{QStringLiteral("type"), QStringLiteral("delta")},
                            {QStringLiteral("v"), ipc::kVersion},
                            {QStringLiteral("generation"), generation_},
                            {QStringLiteral("revision"), static_cast<double>(revision_)},
                            {QStringLiteral("state"), state_}};
    const auto peers = clients_.keys();
    for (auto* peer : peers) {
        if (!clients_.value(peer).welcomed) continue;
        if (peer == alert_) {
            auto compact = delta;
            compact["state"] = stateFor("alert");
            sendMessage(peer, compact);
        } else {
            sendMessage(peer, delta);
        }
    }
}

void Service::tickClock() {
    const auto now = QDateTime::currentDateTimeUtc();
    const auto utc = now.toString(Qt::ISODateWithMs);
    auto clock = state_.value("clock").toObject();
    const bool trusted = fixtureOnly_ || clockSynchronized();
    auto disaster = state_.value("disasters").toObject();
    const auto active = disaster["active"].toObject();
    const auto expires = QDateTime::fromString(active["expiresAt"].toString(), Qt::ISODateWithMs);
    const bool expired = fixtureOnly_ && expires.isValid() && now >= expires;
    if (expired) {
        if (fixtureLedger_)
            fixtureLedger_->expire(now);
        disaster["active"] = QJsonValue::Null;
        state_["disasters"] = disaster;
    }
    if (!expired && clock["utc"].toString().left(16) == utc.left(16) && clock["ntpSynced"] == trusted)
        return;
    // A chime is optional and is never caught up after a clock jump or restart.
    const auto previous = QDateTime::fromString(clock["utc"].toString(), Qt::ISODateWithMs);
    const auto local = now.toTimeZone(QTimeZone("Asia/Tokyo"));
    const auto settings = state_["settings"].toObject();
    const auto start = QTime::fromString(settings["chimeStart"].toString(), "HH:mm");
    const auto end = QTime::fromString(settings["chimeEnd"].toString(), "HH:mm");
    const bool allowed = start < end ? local.time() >= start && local.time() < end
                                     : local.time() >= start || local.time() < end;
    if (!fixtureOnly_ && trusted && clock["ntpSynced"] == true && previous.isValid() &&
        previous.secsTo(now) >= 55 && previous.secsTo(now) <= 65 && allowed &&
        local.time().minute() == 0 && local.time().second() < 2 && settings["chimeEnabled"] == true &&
        settings["chimeVolume"].toInt() > 0 && !active.contains("eventKey") && alert_ &&
        !nightAt(settings, local.time()) && state_["audio"].toObject()["chimeReady"] == true) {
        const auto hour = local.toString("yyyyMMddHH");
        QSqlQuery marker(database_);
        marker.prepare("INSERT INTO meta(key,value) VALUES('lastChime',?) ON CONFLICT(key) DO UPDATE SET value=excluded.value WHERE value<excluded.value");
        marker.addBindValue(hour);
        if (marker.exec() && marker.numRowsAffected() == 1)
            dispatchAlert({{"eventKey", "chime/" + hour}, {"sound","chime"}, {"volume",settings["chimeVolume"]},
                           {"expiresUtc",now.addMSecs(950).toString(Qt::ISODateWithMs)}});
    }
    clock["utc"] = utc;
    clock["ntpSynced"] = trusted;
    state_["clock"] = clock;
    updateDisplay();
    ++revision_;
    publishState();
}

void Service::persistState() {
    if (!fixtureOnly_ || !database_.isOpen()) return;
    QSqlQuery query(database_);
    query.prepare(QStringLiteral("INSERT INTO state(id,json,revision) VALUES(1,?,?) "
                                 "ON CONFLICT(id) DO UPDATE SET json=excluded.json,revision=excluded.revision"));
    QJsonObject durable{{QStringLiteral("core"), state_.value(QStringLiteral("core"))},
                        {QStringLiteral("clock"), state_.value(QStringLiteral("clock"))},
                        {QStringLiteral("weather"), state_.value(QStringLiteral("weather"))}};
    query.addBindValue(QJsonDocument(durable).toJson(QJsonDocument::Compact));
    query.addBindValue(static_cast<qulonglong>(revision_));
    query.exec();
}

void Service::closeClient() {
    auto *socket = qobject_cast<QLocalSocket *>(sender());
    if (!socket) return;
    const bool track = clients_.value(socket).welcomed && clients_.value(socket).role != "cli";
    clients_.remove(socket);
    if (alert_ == socket) {
        alert_.clear();
        emit alertAvailable(false);
    }
    if (track) QTimer::singleShot(0, this, &Service::updatePeers);
    socket->deleteLater();
}

} // namespace pixovue::core
