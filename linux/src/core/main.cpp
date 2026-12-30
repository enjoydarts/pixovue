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
#endif

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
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
#endif
    }
    return app.exec();
}
