#include "service.h"

#include <QCoreApplication>
#include <QCommandLineParser>
#include <QFile>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QProcessEnvironment>
#include <QTextStream>
#include <QUrl>
#include <QVector>

#ifdef PIXOVUE_HAS_SCENE_FEED
#include "SceneFeed.hpp"
#include "live_feed.h"
#include <QRegularExpression>
#include <QSocketNotifier>
#include <sys/signalfd.h>
#include <signal.h>
#include <unistd.h>
#endif

int main(int argc, char **argv) {
    // Handle orderly shutdown inside the Qt loop, including WAL and socket cleanup.
    sigset_t signalsToWatch;
    sigemptyset(&signalsToWatch);
    sigaddset(&signalsToWatch, SIGTERM);
    sigaddset(&signalsToWatch, SIGINT);
    if (::sigprocmask(SIG_BLOCK, &signalsToWatch, nullptr) != 0) return 1;
    const int signalFd = ::signalfd(-1, &signalsToWatch, SFD_NONBLOCK | SFD_CLOEXEC);
    if (signalFd < 0) return 1;
    QCoreApplication app(argc, argv);
    QSocketNotifier shutdown(signalFd, QSocketNotifier::Read);
    QObject::connect(&shutdown, &QSocketNotifier::activated, &app, [&] {
        signalfd_siginfo event{};
        if (::read(signalFd, &event, sizeof(event)) == sizeof(event)) app.quit();
    });
    QCoreApplication::setApplicationName(QStringLiteral("pixovue-core"));
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Pixovue Linux Core local service"));
    parser.addHelpOption();
    parser.addOption({QStringLiteral("socket"), QStringLiteral("Local socket path"),
                      QStringLiteral("path"), QStringLiteral("/run/pixovue/core.sock")});
    parser.addOption({QStringLiteral("db"), QStringLiteral("SQLite state database path"),
                      QStringLiteral("path"), QStringLiteral("/var/lib/pixovue/state.sqlite")});
    parser.addOption({QStringLiteral("live"), QStringLiteral("Enable configured Worker polling")});
    parser.addOption({QStringLiteral("allowed-uid"), QStringLiteral("Additional authorized IPC peer UID"),
                      QStringLiteral("uid")});
    parser.addOption({QStringLiteral("fixture-file"), QStringLiteral("Load a Home API weather fixture"),
                      QStringLiteral("path")});
    parser.process(app);

    QVector<quint32> allowedUids;
    bool allowedUidInvalid = false;
    for (const QString &uidText : parser.values(QStringLiteral("allowed-uid"))) {
        bool ok = false;
        const uint uid = uidText.toUInt(&ok);
        if (!ok) allowedUidInvalid = true;
        else allowedUids.append(uid);
    }
    const QString allowedUidEnv = qEnvironmentVariable("PIXOVUE_ALLOWED_CLIENT_UID");
    if (!allowedUidEnv.isEmpty()) {
        bool ok = false;
        const uint uid = allowedUidEnv.toUInt(&ok);
        if (!ok) allowedUidInvalid = true;
        else allowedUids.append(uid);
    }
    if (allowedUidInvalid) {
        QTextStream(stderr) << "invalid IPC peer UID configuration\n";
        return 2;
    }
    const bool fixtureOnly = !parser.isSet(QStringLiteral("live"));
    if (!fixtureOnly && parser.isSet(QStringLiteral("fixture-file"))) {
        QTextStream(stderr) << "fixture input cannot be combined with live mode\n";
        return 2;
    }
    QJsonObject fixtureObject;
    if (parser.isSet(QStringLiteral("fixture-file"))) {
        QFile file(parser.value(QStringLiteral("fixture-file")));
        if (!file.open(QIODevice::ReadOnly) || file.size() > pixovue::ipc::kMaxFrameBytes) {
            QTextStream(stderr) << "cannot read bounded fixture file\n";
            return 2;
        }
        QJsonParseError parseError{};
        const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
            QTextStream(stderr) << "invalid weather fixture JSON\n";
            return 2;
        }
        fixtureObject = document.object();
    }

    const QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    const QUrl origin(environment.value(QStringLiteral("PIXOVUE_API_ORIGIN")));
    const QString credentialDirectory = environment.value(QStringLiteral("CREDENTIALS_DIRECTORY"));
    const QString credentialPath = credentialDirectory.isEmpty()
        ? QString() : credentialDirectory + QStringLiteral("/device.token");

    pixovue::core::Service service(parser.value(QStringLiteral("socket")),
                                   parser.value(QStringLiteral("db")), fixtureOnly,
                                   allowedUids);
    QString error;
    if (!service.start(&error)) {
        QTextStream(stderr) << "core startup failed: " << error << '\n';
        return 1;
    }
    if (!fixtureObject.isEmpty() && !service.loadWeatherFixture(fixtureObject, &error)) {
        QTextStream(stderr) << "invalid weather fixture: " << error << '\n';
        return 2;
    }
    if (!fixtureOnly) {
#ifdef PIXOVUE_HAS_SCENE_FEED
        auto *feed = new pixovue::linuxapp::SceneFeed(service, origin, credentialPath, &app);
        feed->start();
        QByteArray token;
        QFile credential(credentialPath);
        if (!credentialPath.isEmpty() && credential.open(QIODevice::ReadOnly) && credential.size() <= 256)
            token = credential.read(257).trimmed();
        if (!QRegularExpression("^[A-Za-z0-9_-]{43}$").match(QString::fromLatin1(token)).hasMatch()
            || origin.port(443) != 443) token.clear();
        using S = pixovue::core::Service;
        using Live = pixovue::disaster::LiveFeed;
        auto *live = new Live(origin, token, service.databasePath() + ".live-ledger", &service);
        QObject::connect(live, &Live::stateChanged, &service, [&](const QJsonObject &state) {
            service.setSceneModel("disasters", state);
        });
        QObject::connect(live, &Live::notificationRequested, &service, &S::dispatchAlert);
        QObject::connect(live, &Live::notificationCancelled, &service, &S::cancelAlert);
        QObject::connect(&service, &S::alertAvailable, live, &Live::setAlertAvailable);
        QObject::connect(&service, &S::alertMuted, live, &Live::mute);
        QObject::connect(&service, &S::alertStatus, live, &Live::handleAlertStatus);
        QObject::connect(&service, &S::settingsChanged, live, &Live::setPolicy);
        QObject::connect(&service, &S::spaceWeatherReceived, live, &Live::ingestSpaceWeather);
        live->setPolicy(service.snapshotState()["settings"].toObject());
        live->start();
#endif
    }
    return app.exec();
}
