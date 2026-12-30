#include "service.h"
#include "ledger.h"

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

QString conditionForCode(const QJsonValue &value) {
    if (value.isNull() || !value.isDouble())
        return QString();
    const int code = value.toInt(-1);
    if (code == 0) return QStringLiteral("clear");
    if (code >= 1 && code <= 3) return QStringLiteral("cloudy");
    if (code == 45 || code == 48) return QStringLiteral("fog");
    if (code >= 51 && code <= 67) return QStringLiteral("rain");
    if (code >= 71 && code <= 86) return QStringLiteral("snow");
    if (code >= 95) return QStringLiteral("thunderstorm");
    return QStringLiteral("unknown");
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
                      {QStringLiteral("condition"), QJsonValue(QJsonValue::Null)}}},
                  {QStringLiteral("forecast"), QJsonArray{}},
                  {QStringLiteral("daily"), QJsonArray{}}}}};

    connect(&server_, &QLocalServer::newConnection, this, &Service::acceptConnections);
    server_.setSocketOptions(QLocalServer::UserAccessOption | QLocalServer::GroupAccessOption);
    state_.insert(QStringLiteral("selectedScene"), QStringLiteral("clock_weather"));
    clockTimer_.setInterval(1000);
    connect(&clockTimer_, &QTimer::timeout, this, &Service::tickClock);
}

Service::~Service() {
    clockTimer_.stop();
    server_.close();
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
                state_ = restored;
                state_.insert(QStringLiteral("selectedScene"), QStringLiteral("clock_weather"));
                            revision_ = qMax<quint64>(1, stored.value(1).toULongLong());
                QJsonObject core = state_.value(QStringLiteral("core")).toObject();
                core.insert(QStringLiteral("ready"), true);
                state_.insert(QStringLiteral("core"), core);
            }
        }
    }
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
    state_.insert(QStringLiteral("core"), core);
    ++revision_;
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
    const QString status = payload.value(QStringLiteral("status")).toString(
        fixture.value(QStringLiteral("status")).toString());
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
    const QJsonValue currentCode = currentView.value(QStringLiteral("weatherCode"));
    currentView.insert(QStringLiteral("condition"), currentCode.isNull()
        ? QJsonValue(QJsonValue::Null) : QJsonValue(conditionForCode(currentCode)));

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
        forecast.append(QJsonObject{
            {QStringLiteral("date"), timestamp.left(10)},
            {QStringLiteral("time"), timestamp},
            {QStringLiteral("condition"), code.isNull() ? QJsonValue(QJsonValue::Null)
                                                        : QJsonValue(conditionForCode(code))},
            {QStringLiteral("conditionCode"), code},
            {QStringLiteral("temperatureC"), numberOrNull(row, QStringLiteral("temperature_c"))},
            {QStringLiteral("rainChancePercent"), numberOrNull(row, QStringLiteral("precipitation_pct"))}});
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
        daily.append(QJsonObject{
            {QStringLiteral("date"), date},
            {QStringLiteral("condition"), code.isNull() ? QJsonValue(QJsonValue::Null)
                                                        : QJsonValue(conditionForCode(code))},
            {QStringLiteral("conditionCode"), code},
            {QStringLiteral("minTemperatureC"), numberOrNull(row, QStringLiteral("min_c"))},
            {QStringLiteral("maxTemperatureC"), numberOrNull(row, QStringLiteral("max_c"))},
            {QStringLiteral("rainChancePercent"), numberOrNull(row, QStringLiteral("precipitation_pct"))}});
    }

    return {{QStringLiteral("status"), status},
            {QStringLiteral("source"), QJsonObject{
                {QStringLiteral("name"), fixture.value(QStringLiteral("source"))},
                {QStringLiteral("observedAt"), fixture.value(QStringLiteral("observedAt"))},
                {QStringLiteral("fetchedAt"), fixture.value(QStringLiteral("fetchedAt"))},
                {QStringLiteral("expiresAt"), fixture.value(QStringLiteral("expiresAt"))}}},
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
    static const QStringList supported{"weather", "gallery", "journey", "disasters"};
    if (!supported.contains(sceneId) || model.size() > 128 || state_.value(sceneId) == model)
        return;
    state_.insert(sceneId, std::move(model));
    ++revision_;
    publishState();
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
        if (!processMessage(socket, client, message)) {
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
        client.role = role;
        client.welcomed = true;
        sendMessage(socket, ipc::makeSnapshot(generation_, revision_, state_));
        return true;
    }
    if (type == QStringLiteral("snapshot")) {
        sendMessage(socket, ipc::makeSnapshot(generation_, revision_, state_));
        return true;
    }
    if (type == QStringLiteral("scene.select")) {
        if (client.role != QStringLiteral("ui")) return false;
        const QString sceneId = message.value(QStringLiteral("sceneId")).toString();
        static const QRegularExpression safeId(QStringLiteral("^[a-z0-9][a-z0-9_-]{0,63}$"));
        const bool galleryDetail = sceneId.startsWith(QStringLiteral("gallery-detail:")) &&
            QRegularExpression(QStringLiteral("^gallery-detail:[0-9a-f]{64}$")).match(sceneId).hasMatch();
        if (!safeId.match(sceneId).hasMatch() && !galleryDetail) return false;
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

void Service::sendMessage(QLocalSocket *socket, const QJsonObject &message) {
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
        if (clients_.value(peer).welcomed)
            sendMessage(peer, delta);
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
    const bool expired = expires.isValid() && now >= expires;
    if (expired) {
        if (fixtureLedger_)
            fixtureLedger_->expire(now);
        disaster["active"] = QJsonValue::Null;
        state_["disasters"] = disaster;
    }
    if (!expired && clock["utc"].toString().left(16) == utc.left(16) && clock["ntpSynced"] == trusted)
        return;
    clock["utc"] = utc;
    clock["ntpSynced"] = trusted;
    state_["clock"] = clock;
    ++revision_;
    publishState();
}

void Service::persistState() {
    if (!database_.isOpen()) return;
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
    clients_.remove(socket);
    socket->deleteLater();
}

} // namespace pixovue::core
