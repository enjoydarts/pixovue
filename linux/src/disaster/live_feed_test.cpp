#include "live_feed.h"

#include <QFile>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QSslCertificate>
#include <QSslKey>
#include <QSslSocket>
#include <QSslServer>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QWebSocketServer>
#include <QtTest>

namespace pixovue::disaster {
namespace {

QString stamp(const QDateTime& time)
{
    return time.toString(Qt::ISODateWithMs);
}

QJsonObject startMessage()
{
    return {{"type", "start"}, {"socketId", 123}, {"test", "no"},
        {"formats", QJsonArray{"xml", "a/n", "binary"}},
        {"classifications", QJsonArray{"eew.warning", "eew.forecast", "telegram.earthquake"}},
        {"types", QJsonArray{"VXSE43", "VXSE45", "VXSE51", "VXSE52", "VXSE53", "VXSE61", "VTSE41", "VTSE51", "VTSE52"}}};
}

QString wire(const QJsonObject& object)
{
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

QJsonObject monitoringArea(const QDateTime& now, const QString& basis = "current")
{
    const bool fixed = basis == "fixed";
    const auto observed = now.addSecs(basis == "last_known" ? -3601 : -120);
    const QJsonValue observation = fixed ? QJsonValue(QJsonValue::Null) : QJsonValue(stamp(observed));
    const QString revision = "current:20261210:regions-202612:120000:1220700";
    const auto region = QJsonObject{{"state", "resolved"}, {"codes", QJsonArray{"341"}}};
    return {{"source", "jma"}, {"status", "ok"}, {"observedAt", fixed ? stamp(now) : stamp(observed)},
        {"fetchedAt", stamp(now)}, {"expiresAt", stamp(now.addSecs(300))},
        {"payload", QJsonObject{{"version", 1}, {"mode", fixed ? "fixed" : "current"},
            {"locationBasis", basis}, {"areaRevision", revision}, {"locationObservedAt", observation},
            {"validUntil", stamp(now.addSecs(300))}, {"eew", region}, {"observed", region},
            {"weather", QJsonObject{{"state", "resolved"}, {"codes", QJsonArray{"1220700"}}}},
            {"tsunami", QJsonObject{{"state", "resolved"}, {"codes", QJsonArray{"100"}}}},
            {"area", QJsonObject{{"revision", revision}, {"mode", fixed ? "fixed" : "current"},
                {"locationBasis", basis}, {"code", "1220700"},
                {"name", "synthetic private area label"}, {"locationObservedAt", observation}}}}}};
}

QJsonObject warning(const QDateTime& at, int serial, bool cancel = false, bool test = false)
{
    const auto xml = QStringLiteral(
        "<Report xmlns='http://xml.kishou.go.jp/jmaxml1/'>"
        "<Control><Title>緊急地震速報（警報）</Title><Status>通常</Status></Control>"
        "<Head xmlns='http://xml.kishou.go.jp/jmaxml1/informationBasis1/'>"
        "<Title>緊急地震速報（警報）</Title><ReportDateTime>%1</ReportDateTime>"
        "<EventID>20261230000001</EventID><Serial>%2</Serial><InfoKind>緊急地震速報</InfoKind>"
        "<InfoType>%3</InfoType>"
        "<Headline><Information type='緊急地震速報（細分区域）'><Item><Kind><Code>31</Code></Kind>"
        "<Areas><Area><Code>341</Code></Area></Areas></Item></Information></Headline></Head>"
        "<Body xmlns='http://xml.kishou.go.jp/jmaxml1/body/seismology1/'>"
        "<Earthquake><Hypocenter><Area><Name>合成震源</Name>"
        "<Coordinate xmlns='http://xml.kishou.go.jp/jmaxml1/elementBasis1/'>+35.6+140.1-10000/</Coordinate>"
        "</Area></Hypocenter></Earthquake></Body></Report>")
        .arg(stamp(at)).arg(serial).arg(cancel ? "取消" : "発表");
    return {{"type", "data"}, {"id", "synthetic-warning"}, {"classification", "eew.warning"},
        {"head", QJsonObject{{"type", "VXSE43"}, {"test", test}}},
        {"format", "xml"}, {"encoding", "utf-8"}, {"compression", QJsonValue::Null}, {"body", xml}};
}

QJsonObject area(const QDateTime& at, const QString& code, const QString& kindCode)
{
    return {{"eventId", "synthetic-tsunami"}, {"reportedAt", stamp(at)}, {"code", code},
        {"kindCode", kindCode}, {"name", "Synthetic area"}, {"kind", "Synthetic warning"},
        {"active", true}, {"canceled", false}};
}

QJsonObject snapshot(const QDateTime& now, const QString& coverage,
                     const QJsonArray& rows, const QJsonArray& tombstones)
{
    QSet<QString> codes;
    for (const auto& row : rows)
        codes.insert(row.toObject()["code"].toString());
    return {{"status", coverage == "complete" ? "ok" : "partial"}, {"source", "dmdata"},
        {"fetchedAt", stamp(now)}, {"observedAt", stamp(now)}, {"expiresAt", stamp(now.addSecs(60))},
        {"payload", QJsonObject{{"version", 2},
            {"earthquakes", QJsonObject{{"events", QJsonArray{}}}},
            {"tsunami", QJsonObject{{"coverage", coverage}, {"expectedAreas", 66},
                {"decodedAreas", codes.size()}, {"unknownAreas", 0}, {"duplicateAreas", 0},
                {"overflowAreas", 0}, {"conflicts", 0}, {"unresolvedConflicts", 0},
                {"total", rows.size() + tombstones.size()}, {"returned", rows.size() + tombstones.size()},
                {"truncated", false}, {"current", rows}, {"tombstones", tombstones},
                {"recoveryWatermark", QJsonValue::Null}, {"lastSuccessfulAt", stamp(now)}}}}}};
}

} // namespace

class LiveFeedTest final : public QObject {
    Q_OBJECT

private slots:
    void secureMockWebsocket()
    {
        const auto openssl = QStandardPaths::findExecutable("openssl");
        if (openssl.isEmpty() || !QSslSocket::supportsSsl())
            QSKIP("OpenSSL test tooling and Qt TLS are required for the loopback TLS server");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto keyPath = dir.filePath("mock.key");
        const auto certPath = dir.filePath("mock.pem");
        QProcess generate;
        generate.setProcessChannelMode(QProcess::MergedChannels);
        generate.start(openssl, {"req", "-new", "-x509", "-newkey", "rsa:2048", "-nodes",
            "-days", "1", "-subj", "/CN=localhost", "-addext", "subjectAltName=DNS:localhost",
            "-keyout", keyPath, "-out", certPath});
        QVERIFY(generate.waitForFinished(10000));
        QCOMPARE(generate.exitCode(), 0);

        QFile keyFile(keyPath);
        QVERIFY(keyFile.open(QIODevice::ReadOnly));
        const auto certificates = QSslCertificate::fromPath(certPath);
        QCOMPARE(certificates.size(), 1);
        const QSslKey key(&keyFile, QSsl::Rsa);
        QVERIFY(!key.isNull());
        auto serverTls = QSslConfiguration::defaultConfiguration();
        serverTls.setLocalCertificate(certificates.first());
        serverTls.setPrivateKey(key);
        QWebSocketServer mock("synthetic", QWebSocketServer::SecureMode);
        mock.setSupportedSubprotocols({"dmdata.v2"});
        mock.setSslConfiguration(serverTls);
        QVERIFY(mock.listen(QHostAddress::LocalHost));
        auto endpoint = mock.serverUrl();
        endpoint.setHost("localhost");
        QVERIFY(endpoint.scheme() == "wss");

        LiveFeed feed({}, {}, dir.filePath("ledger.sqlite"));
        feed.setPolicy({{"eewEnabled", true}, {"warningSound", true}, {"regionCode", "341"}});
        feed.mono_.start();
        feed.started_ = true;
        feed.clockTrusted_ = true;
        feed.ledgerHealthy_ = feed.ledger_.open();
        QVERIFY(feed.ledgerHealthy_);
        feed.setAlertAvailable(true);
        feed.handleAlertStatus({{"type", "alert.ready"}, {"sounds", QJsonArray{"eew-warning"}}});
        QSignalSpy audio(&feed, &LiveFeed::notificationRequested);
        QSignalSpy cancels(&feed, &LiveFeed::notificationCancelled);
        auto clientTls = QSslConfiguration::defaultConfiguration();
        clientTls.setCaCertificates(certificates);
        clientTls.setPeerVerifyMode(QSslSocket::VerifyPeer);
        QSslServer worker;
        worker.setSslConfiguration(serverTls);
        QVERIFY(worker.listen(QHostAddress::LocalHost));
        QUrl origin;
        origin.setScheme("https");
        origin.setHost("localhost");
        origin.setPort(worker.serverPort());
        const auto oldTls = QSslConfiguration::defaultConfiguration();
        const auto restoreTls = qScopeGuard([oldTls] { QSslConfiguration::setDefaultConfiguration(oldTls); });
        QSslConfiguration::setDefaultConfiguration(clientTls);
        QByteArray httpRequest;
        bool holdLocation = false;
        connect(&worker, &QTcpServer::pendingConnectionAvailable, &worker, [&worker, &httpRequest, &holdLocation] {
            auto* client = worker.nextPendingConnection();
            if (!client)
                return;
            const auto respond = [client, &httpRequest, &holdLocation] {
                httpRequest += client->readAll();
                if (!httpRequest.contains("\r\n\r\n"))
                    return;
                if (httpRequest.startsWith("GET /v1/pixovue/disaster-area ")) {
                    if (holdLocation)
                        return;
                    const auto body = QJsonDocument(monitoringArea(QDateTime::currentDateTimeUtc().addMSecs(-10)))
                        .toJson(QJsonDocument::Compact);
                    client->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                                  "Connection: close\r\nContent-Length: " + QByteArray::number(body.size()) +
                                  "\r\n\r\n" + body);
                } else {
                    client->write("HTTP/1.1 429 Too Many Requests\r\nRetry-After: 45\r\n"
                                  "Connection: close\r\nContent-Length: 0\r\n\r\n");
                }
                client->disconnectFromHost();
            };
            connect(client, &QIODevice::readyRead, client, respond);
            if (client->bytesAvailable() > 0)
                respond();
        });
        feed.workerOrigin_ = origin;
        feed.deviceToken_ = "only-a-synthetic-token";
        feed.fetchTicket();
        QTRY_VERIFY_WITH_TIMEOUT(!feed.ticketPending_, 4000);
        QVERIFY(httpRequest.startsWith("POST /v1/pixovue/dmdata/socket HTTP/1.1\r\n"));
        QVERIFY(httpRequest.toLower().contains("authorization: bearer only-a-synthetic-token"));
        QVERIFY(httpRequest.endsWith("\r\n\r\n"));
        QVERIFY(!feed.socket_);
        QVERIFY(feed.nextTicketMs_ - feed.mono_.elapsed() >= 44000);
        httpRequest.clear();
        feed.fetchMonitoringArea();
        QVERIFY(!feed.areaRequest_);
        QVERIFY(httpRequest.isEmpty());
        QCOMPARE(feed.effectiveEewCode(QDateTime::currentDateTimeUtc()), QString("341"));
        auto policy = feed.policy_;
        policy["disasterLocationConsent"] = true;
        feed.policy_ = policy;
        QCOMPARE(feed.effectiveEewCode(QDateTime::currentDateTimeUtc()), QString{});
        feed.fetchMonitoringArea();
        QVERIFY(feed.areaRequest_);
        QTRY_VERIFY_WITH_TIMEOUT(!feed.areaRequest_, 4000);
        QVERIFY(httpRequest.startsWith("GET /v1/pixovue/disaster-area HTTP/1.1\r\n"));
        QVERIFY(httpRequest.toLower().contains("authorization: bearer only-a-synthetic-token"));
        QVERIFY(httpRequest.toLower().contains("cache-control: no-store"));
        QCOMPARE(feed.effectiveEewCode(QDateTime::currentDateTimeUtc()), QString("341"));
        QCOMPARE(feed.effectiveTsunamiCode(QDateTime::currentDateTimeUtc()), QString("100"));
        QVERIFY(!wire(feed.priorStatus_).contains("synthetic private area label"));

        httpRequest.clear();
        holdLocation = true;
        feed.nextAreaRequestMs_ = 0;
        feed.fetchMonitoringArea();
        QTRY_VERIFY_WITH_TIMEOUT(httpRequest.startsWith("GET /v1/pixovue/disaster-area "), 4000);
        QVERIFY(feed.areaRequest_);
        policy["disasterLocationConsent"] = false;
        // Preserve the mock clock's controlled value while setPolicy ignores its unrelated timers.
        feed.workerOrigin_ = QUrl{};
        feed.setPolicy(policy);
        QVERIFY(!feed.areaRequest_);
        QVERIFY(!feed.monitoringArea_.validUntil.isValid());
        QCOMPARE(feed.effectiveEewCode(QDateTime::currentDateTimeUtc()), QString("341"));
        QCOMPARE(feed.effectiveTsunamiCode(QDateTime::currentDateTimeUtc()), QString{});
        feed.clockTrusted_ = true;
        feed.workerOrigin_ = origin;
        feed.nextTicketMs_ = 0;
        feed.connectSocket(endpoint, "123", clientTls);
        QTRY_VERIFY_WITH_TIMEOUT(mock.hasPendingConnections(), 4000);
        std::unique_ptr<QWebSocket> peer(mock.nextPendingConnection());
        QSignalSpy applicationPong(peer.get(), &QWebSocket::textMessageReceived);
        QSignalSpy controlPong(peer.get(), &QWebSocket::pong);
        peer->ping("mock-ping");
        peer->sendTextMessage(wire({{"type", "ping"}, {"pingId", "synthetic-ping"}}));
        QTRY_COMPARE_WITH_TIMEOUT(controlPong.count(), 1, 3000);
        QCOMPARE(controlPong.first().at(1).toByteArray(), QByteArray("mock-ping"));
        QTRY_COMPARE_WITH_TIMEOUT(applicationPong.count(), 1, 3000);
        QCOMPARE(QJsonDocument::fromJson(applicationPong.first().first().toString().toUtf8()).object()["type"].toString(),
                 QString("pong"));

        const auto at = QDateTime::currentDateTimeUtc();
        peer->sendTextMessage(wire(warning(at, 2)));
        peer->sendTextMessage(wire(startMessage()));
        QTRY_VERIFY(feed.subscribed_);
        QCOMPARE(audio.count(), 0);
        peer->sendTextMessage(wire(warning(at, 2, false, true)));
        peer->setOutgoingFrameSize(96);
        peer->sendTextMessage(wire(warning(at, 2)));
        QTRY_COMPARE(audio.count(), 1);
        const auto confirmed = feed.priorStatus_["active"].toObject();
        QCOMPARE(confirmed["revision"].toInt(), 2);
        QVERIFY(utcStamp(confirmed["receivedAt"]).isValid());
        QCOMPARE(confirmed["latitude"].toDouble(), 35.6);
        QCOMPARE(confirmed["longitude"].toDouble(), 140.1);
        const auto notification = audio.first().first().toJsonObject();
        const auto keyIssued = notification["eventKey"].toString();
        QCOMPARE(feed.ledger_.state(keyIssued), Ledger::State::Sent);
        peer->sendTextMessage(wire(warning(at, 2)));
        feed.handleAlertStatus({{"type", "alert.status"}, {"eventKey", keyIssued}, {"state", "started"}});
        QCOMPARE(feed.ledger_.state(keyIssued), Ledger::State::Started);

        peer->sendTextMessage(wire(warning(at, 1, true)));
        QTRY_COMPARE(cancels.count(), 1);
        QCOMPARE(feed.ledger_.state(keyIssued), Ledger::State::Cancelled);
        const auto notice = feed.priorStatus_["notice"].toObject();
        QCOMPARE(notice["kind"].toString(), QString("earthquake-cancel"));
        QVERIFY(notice["cancelled"].toBool());
        QCOMPARE(notice["revision"].toInt(), 1);
        QVERIFY(utcStamp(notice["reportedAt"]).isValid());
        peer->sendTextMessage(wire(warning(QDateTime::currentDateTimeUtc(), 9)));
        QTest::qWait(30);
        QCOMPARE(audio.count(), 1);
        QCOMPARE(feed.priorStatus_["events"].toArray().size(), 0);
        peer->close();
        QTRY_VERIFY(!feed.subscribed_);
        QVERIFY(feed.gapAt_.isValid());
        QVERIFY(feed.nextTicketMs_ - feed.mono_.elapsed() >= 19000);
    }

    void cancellationLeavesOtherForecastActive()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        LiveFeed feed({}, {}, dir.filePath("ledger.sqlite"));
        feed.setPolicy({{"eewEnabled", true}});
        feed.mono_.start();
        feed.started_ = true;
        feed.clockTrusted_ = true;
        feed.subscribed_ = true;
        feed.ledgerHealthy_ = feed.ledger_.open();
        QVERIFY(feed.ledgerHealthy_);
        const auto now = QDateTime::currentDateTimeUtc();
        feed.connectedAt_ = now.addSecs(-1);
        QByteArray xml;
        QString type;
        QString id;
        QVERIFY(decodeWireTelegram(warning(now, 2), xml, type, id));
        auto warningUpdate = parseTelegram(xml, type, id, {"341"}, now);
        QVERIFY(!warningUpdate.id.isEmpty());
        auto forecastUpdate = warningUpdate;
        forecastUpdate.id = "20261230000002";
        forecastUpdate.type = "VXSE45";
        forecastUpdate.eew.eventId = forecastUpdate.id.toStdString();
        forecastUpdate.eew.kind = eew::Kind::Forecast;
        feed.processTelegram(warningUpdate, xml);
        feed.processTelegram(forecastUpdate, xml);
        feed.publish();
        QCOMPARE(feed.priorStatus_["events"].toArray().size(), 2);
        QCOMPARE(feed.priorStatus_["active"].toObject()["category"].toString(), QString("eew-warning"));

        QVERIFY(decodeWireTelegram(warning(now, 1, true), xml, type, id));
        feed.processTelegram(parseTelegram(xml, type, id, {"341"}, now), xml);
        feed.publish();
        QCOMPARE(feed.priorStatus_["events"].toArray().size(), 1);
        QCOMPARE(feed.priorStatus_["active"].toObject()["category"].toString(), QString("eew-forecast"));
        QCOMPARE(feed.priorStatus_["notice"].toObject()["kind"].toString(), QString("earthquake-cancel"));
        feed.noticeExpires_ = now.addSecs(-1);
        feed.publish();
        QVERIFY(feed.priorStatus_["notice"].isNull());
        QCOMPARE(feed.priorStatus_["events"].toArray().size(), 1);
    }

    void monitoringScopeRejectsExpiredUncertainAndUnresolvedLocations()
    {
        const auto now = QDateTime::currentDateTimeUtc();
        auto response = monitoringArea(now);
        const auto active = LiveFeed::decodeMonitoringArea(response, now);
        QCOMPARE(active.status, QString("current"));
        QCOMPARE(active.eewCode, QString("341"));
        QCOMPARE(active.tsunamiCode, QString("100"));
        QCOMPARE(LiveFeed::decodeMonitoringArea(response, now.addSecs(301)).status, QString("stale"));
        const auto old = LiveFeed::decodeMonitoringArea(monitoringArea(now, "last_known"), now);
        QCOMPARE(old.status, QString("stale"));
        QVERIFY(old.eewCode.isEmpty() && old.tsunamiCode.isEmpty());
        const auto fixed = LiveFeed::decodeMonitoringArea(monitoringArea(now, "fixed"), now);
        QCOMPARE(fixed.status, QString("fixed"));
        QCOMPARE(fixed.eewCode, QString("341"));

        auto payload = response["payload"].toObject();
        payload["eew"] = QJsonObject{{"state", "ambiguous"}, {"codes", QJsonArray{"341", "342"}}};
        payload["tsunami"] = QJsonObject{{"state", "not_applicable"}, {"codes", QJsonArray{}}};
        response["payload"] = payload;
        const auto uncertain = LiveFeed::decodeMonitoringArea(response, now);
        QVERIFY(uncertain.eewCode.isEmpty() && uncertain.tsunamiCode.isEmpty());
        QCOMPARE(uncertain.scopeStates["eew"].toString(), QString("ambiguous"));
        QCOMPARE(uncertain.scopeStates["tsunami"].toString(), QString("not_applicable"));
        payload["reason"] = "location_disabled";
        response["status"] = "partial";
        response["payload"] = payload;
        QCOMPARE(LiveFeed::decodeMonitoringArea(response, now).status, QString("consent-required"));

        response = monitoringArea(now);
        payload = response["payload"].toObject();
        payload.remove("locationBasis");
        response["payload"] = payload;
        QVERIFY(LiveFeed::decodeMonitoringArea(response, now).eewCode.isEmpty());
    }

    void partialAndCancelledSnapshots()
    {
        TsunamiState state;
        const auto now = QDateTime::currentDateTimeUtc();
        QVERIFY(state.applySnapshot(snapshot(now, "complete", {
            area(now.addSecs(-10), "100", "51"), area(now.addSecs(-10), "101", "62")}, {}), now));
        QCOMPARE(state.state()["coverage"].toString(), QString("complete"));
        QVERIFY(state.applySnapshot(snapshot(now.addSecs(1), "partial", {
            area(now.addSecs(-9), "100", "52")}, {}), now.addSecs(1)));
        QCOMPARE(state.state()["coverage"].toString(), QString("partial"));
        QCOMPARE(state.state()["current"].toArray().size(), 2);
        QVERIFY(state.applySnapshot(snapshot(now.addSecs(2), "complete", {},
            {QJsonObject{{"eventId", "synthetic-tsunami"}, {"reportedAt", stamp(now)},
                         {"reportType", "VTSE41"}}}), now.addSecs(2)));
        QCOMPARE(state.state()["current"].toArray().size(), 0);
        QVERIFY(state.applySnapshot(snapshot(now.addSecs(3), "partial", {
            area(now.addSecs(2), "100", "52")}, {}), now.addSecs(3)));
        QCOMPARE(state.state()["current"].toArray().size(), 0);
        QVERIFY(!state.applySnapshot(snapshot(now, "complete", {}, {}), now.addSecs(3)));
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto path = temp.filePath("tsunami.sqlite");
        {
            Ledger ledger(path);
            QVERIFY(ledger.open());
            QVERIFY(ledger.saveTsunami(state.recoveryState()));
        }
        Ledger reopened(path);
        QVERIFY(reopened.open());
        TsunamiState restored;
        QVERIFY(restored.restoreRecovery(reopened.loadTsunami()));
        QVERIFY(restored.applySnapshot(snapshot(now.addSecs(3), "partial", {
            area(now.addSecs(2), "100", "52")}, {}), now.addSecs(3)));
        QCOMPARE(restored.state()["current"].toArray().size(), 0);
    }

    void spaceWeatherBaselineAndRecoveryAreSilent()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        LiveFeed feed({}, {}, dir.filePath("ledger.sqlite"));
        feed.setPolicy({{"spaceWeatherEnabled", true}, {"spaceWeatherSound", true}, {"dayVolume", 20}});
        feed.mono_.start();
        feed.started_ = true;
        feed.clockTrusted_ = true;
        feed.ledgerHealthy_ = feed.ledger_.open();
        QVERIFY(feed.ledgerHealthy_);
        feed.setAlertAvailable(true);
        feed.handleAlertStatus({{"type", "alert.ready"}, {"sounds", QJsonArray{"space-weather"}}});
        QSignalSpy audio(&feed, &LiveFeed::notificationRequested);
        const auto now = QDateTime::currentDateTimeUtc().toSecsSinceEpoch();
        const auto build = [now](int revision, int level, bool synthetic = false) {
            const QJsonObject event{{"id", "derived:flare:test"}, {"revision", revision}, {"family", "flare"},
                {"origin", "derived"}, {"kind", "observed"}, {"lifecycle", "observed"},
                {"level", level}, {"eventAt", now - 10}, {"evidenceAt", now - 10},
                {"notificationEligibleUntil", now + 60}};
            const QJsonObject health{{"source", "noaa-xray"}, {"state", "fresh"}, {"observedAt", now - 10}};
            return QJsonObject{{"schemaVersion", 1}, {"revision", revision}, {"snapshotAt", now},
                {"coverage", "fresh"}, {"synthetic", synthetic}, {"truncated", false},
                {"sourceHealth", QJsonArray{health}}, {"active", QJsonArray{event}}, {"recent", QJsonArray{}}};
        };
        feed.ingestSpaceWeather(build(1, 3));
        QCOMPARE(audio.count(), 0);
        feed.ingestSpaceWeather(build(2, 4));
        QCOMPARE(audio.count(), 1);
        QCOMPARE(audio.first().first().toJsonObject()["sound"].toString(), QString("space-weather"));
        feed.ingestSpaceWeather(build(3, 4));
        QCOMPARE(audio.count(), 1);
        feed.ingestSpaceWeather(build(4, 5, true));
        QCOMPARE(audio.count(), 1);
        feed.ingestSpaceWeather(build(5, 5));
        QCOMPARE(audio.count(), 1);
    }

    void malformedPayloadAndClock()
    {
        auto message = warning(QDateTime::currentDateTimeUtc(), 2);
        message["compression"] = "gzip";
        message["encoding"] = "base64";
        message["body"] = "not-base64!";
        QByteArray payload;
        QString type;
        QString id;
        QVERIFY(!decodeWireTelegram(message, payload, type, id));
        message = warning(QDateTime::currentDateTimeUtc().addSecs(20), 2);
        QVERIFY(decodeWireTelegram(message, payload, type, id));
        QVERIFY(parseTelegram(payload, type, id, {"341"}, QDateTime::currentDateTimeUtc()).id.isEmpty());
        QVERIFY(parseTelegram("<!DOCTYPE Report [<!ENTITY payload 'sample'>]><Report>&payload;</Report>",
            type, id, {"341"}, QDateTime::currentDateTimeUtc()).id.isEmpty());
    }
};

} // namespace pixovue::disaster

QTEST_GUILESS_MAIN(pixovue::disaster::LiveFeedTest)
#include "live_feed_test.moc"
