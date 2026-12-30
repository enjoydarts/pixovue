#include "../ipc/protocol.h"

#include <QCoreApplication>
#include <QCommandLineParser>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QJsonArray>
#include <QStandardPaths>
#include <QDateTime>
#include <QRegularExpression>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QTextStream>

namespace {

bool connectAndReadSnapshot(QLocalSocket &socket, pixovue::ipc::FrameDecoder &decoder,
                            QJsonObject *snapshot, QString *error) {
    const QString socketPath = qEnvironmentVariable("PIXOVUE_SOCKET", QStringLiteral("/run/pixovue/core.sock"));
    socket.connectToServer(socketPath);
    if (!socket.waitForConnected(3000)) {
        if (error) *error = socket.errorString();
        return false;
    }
    const QJsonObject hello{{QStringLiteral("type"), QStringLiteral("hello")},
                            {QStringLiteral("v"), pixovue::ipc::kVersion},
                            {QStringLiteral("role"), QStringLiteral("cli")},
                            {QStringLiteral("clientId"), QStringLiteral("pixovuectl")}};
    socket.write(pixovue::ipc::encodeFrame(hello));
    socket.flush();
    for (int attempt = 0; attempt < 4; ++attempt) {
        if (!socket.waitForReadyRead(3000)) {
            if (error) *error = socket.errorString();
            return false;
        }
        if (!decoder.append(socket.readAll())) {
            if (error) *error = decoder.errorString();
            return false;
        }
        const auto messages = decoder.takeFrames();
        for (const QJsonObject &message : messages) {
            if (message.value(QStringLiteral("type")).toString() == QStringLiteral("snapshot")) {
                if (snapshot) *snapshot = message;
                return true;
            }
        }
    }
    if (error) *error = QStringLiteral("snapshot_timeout");
    return false;
}

QJsonObject fields(const QJsonObject &source, const QStringList &keys) {
    QJsonObject result;
    for (const auto &key : keys)
        if (source.contains(key)) result[key] = source.value(key);
    return result;
}

QJsonObject diagnostic(const QJsonObject &snapshot) {
    const auto state = snapshot["state"].toObject();
    const auto seismic = state["disasters"].toObject();
    auto receive = fields(seismic, {"connection","connected","connectedAt","subscriptionGeneration",
        "eewGap","eewGapSince","lastEewGapEndedAt","lastControlPongAt","lastAppPongAt","lastFrameAt","lastTelegramAt",
        "ledgerHealthy","clockTrusted","lastNotificationState","alertAvailable","ledgerCounts",
        "cooldownSeconds","duplicateCount","rejectedCount","queueOverflow"});
    receive["tsunami"] = fields(seismic["tsunami"].toObject(), {"coverage","lastSuccessfulAt"});
    receive["activeCount"] = seismic["events"].isArray() ? seismic["events"].toArray().size() :
                            seismic["active"].isObject() ? 1 : 0;
    return {{"core", fields(state["core"].toObject(), {"ready","version","commit","database",
              "ipc","schema","fixtureMode","networkState","lastSyncUtc","uiConnected","alertConnected","maintenance"})},
            {"clock", fields(state["clock"].toObject(), {"utc","ntpSynced","timezone"})},
            {"audio", fields(state["audio"].toObject(), {"connected","available","lastDelivery"})},
            {"seismic", receive}, {"settingsValid", !state.contains("settingsError")},
            {"revision", snapshot["revision"]}};
}

QJsonObject unitInfo(const QString &unit, bool user) {
    QProcess command;
    QStringList parts;
    if (user) parts << "--user";
    parts << "show" << unit << "--property=ActiveState,SubState,Result,NRestarts,ExecMainCode,ExecMainStatus,ActiveEnterTimestampMonotonic";
    command.start("/usr/bin/systemctl", parts);
    if (!command.waitForFinished(1000) || command.exitCode() != 0)
        return {{"available", false}};
    QJsonObject result{{"available",true}};
    for (const auto &line : QString::fromUtf8(command.readAllStandardOutput()).split('\n')) {
        const auto pos = line.indexOf('=');
        if (pos > 0) result[line.left(pos)] = line.mid(pos + 1);
    }
    return result;
}

void print(const QJsonObject &result, bool json) {
    QTextStream(stdout) << QJsonDocument(result).toJson(json ? QJsonDocument::Compact : QJsonDocument::Indented) << '\n';
}

int maintenance(const QString &action) {
    const auto runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtime.isEmpty()) return 1;
    const QString path = runtime + "/pixovue-maintenance";
    QFile flag(path);
    if (action == "on") {
        if (!flag.exists() && !flag.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return 1;
        flag.close();
        if (QProcess::execute("/usr/bin/systemctl", {"--user", "stop", "pixovue-display.target"}) != 0) return 1;
    } else if (action == "off") {
        if (flag.exists() && !flag.remove()) return 1;
        // The helper checks the physical seat even if invoked via SSH.
        if (QProcess::execute("/usr/lib/pixovue/seat0-autostart.sh", {"resume"}) != 0) return 1;
    } else if (action != "status") return 2;
    print({{"displayMaintenance", flag.exists()}, {"coreMaintenance", QFileInfo::exists("/etc/pixovue/maintenance")},
           {"display", unitInfo("pixovue-display.target", true)}}, true);
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("pixovuectl"));
    const QStringList args = app.arguments();
    if (args.size() < 2 || args[1] == "--help" || args[1] == "help") {
        QTextStream(stdout) << "pixovuectl status [--json] | doctor [--json] | seismic status [--json] | audio status [--json]\n"
            "             diagnostics export FILE | maintenance on|off|status | fixture replay FILE\n"
            "maintenance stops the display and audio only, Core remains running.\n";
        return args.size() < 2 ? 2 : 0;
    }
    if (args.size() == 3 && args[1] == "maintenance") return maintenance(args[2]);
    QLocalSocket socket;
    pixovue::ipc::FrameDecoder decoder;
    QString error;
    QJsonObject snapshot;
    if (!connectAndReadSnapshot(socket, decoder, &snapshot, &error)) {
        QTextStream(stderr) << "Core IPC unavailable: " << error << '\n';
        return 1;
    }
    const bool json = args.last() == "--json";
    const int operands = args.size() - (json ? 1 : 0);
    auto overview = diagnostic(snapshot);
    if (args[1] == "status" && operands == 2) {
        print(json ? snapshot : overview, json);
        return 0;
    }
    if ((args[1] == "audio" || args[1] == "seismic") && operands == 3 && args[2] == "status") {
        print(overview[args[1]].toObject(), json);
        return 0;
    }
    const bool exportFile = args.size() == 4 && args[1] == "diagnostics" && args[2] == "export";
    if ((args[1] == "doctor" && operands == 2) || exportFile) {
        overview["systemd"] = QJsonObject{{"core", unitInfo("pixovue-core.service", false)},
            {"ui", unitInfo("pixovue-ui.service", true)}, {"alert", unitInfo("pixovue-alert.service", true)}};
        overview["socketPrivate"] = !(QFileInfo(socket.serverName()).permissions() &
            (QFileDevice::WriteOther | QFileDevice::ReadOther | QFileDevice::ExeOther));
        if (!exportFile) { print(overview, json); return 0; }
        QFile file(args[3]);
        const auto data = QJsonDocument(overview).toJson();
        if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly, QFileDevice::ReadOwner | QFileDevice::WriteOwner) ||
            file.write(data) != data.size() || !file.flush()) {
            QTextStream(stderr) << "diagnostic export failed, choose a new private file\n";
            return 1;
        }
        return 0;
    }
    if (args.at(1) == QStringLiteral("fixture") && args.size() == 4 &&
        args.at(2) == QStringLiteral("replay")) {
        QFile file(args.at(3));
        if (!file.open(QIODevice::ReadOnly) || file.size() > pixovue::ipc::kMaxFrameBytes) {
            QTextStream(stderr) << "cannot read bounded fixture file\n";
            return 2;
        }
        QJsonParseError parseError{};
        const QJsonDocument fixture = QJsonDocument::fromJson(file.readAll(), &parseError);
        if (parseError.error != QJsonParseError::NoError || !fixture.isObject()) {
            QTextStream(stderr) << "invalid fixture JSON\n";
            return 2;
        }
        const QJsonObject request{{QStringLiteral("type"), QStringLiteral("fixture.replay")},
                                  {QStringLiteral("v"), pixovue::ipc::kVersion},
                                  {QStringLiteral("fixture"), fixture.object()}};
        const QByteArray frame = pixovue::ipc::encodeFrame(request);
        if (frame.isEmpty()) {
            QTextStream(stderr) << "fixture exceeds IPC limit\n";
            return 2;
        }
        socket.write(frame);
        socket.flush();
        if (!socket.waitForReadyRead(3000) || !decoder.append(socket.readAll())) {
            QTextStream(stderr) << "fixture replay did not receive a bounded response\n";
            return 1;
        }
        for (const QJsonObject &response : decoder.takeFrames()) {
            if (response.value(QStringLiteral("type")).toString() == QStringLiteral("error")) {
                QTextStream(stderr) << "fixture rejected: "
                                    << response.value(QStringLiteral("code")).toString() << '\n';
                return 1;
            }
            if (response.value(QStringLiteral("type")).toString() == QStringLiteral("delta")) {
                QTextStream(stdout) << QJsonDocument(response).toJson(QJsonDocument::Compact) << '\n';
                return 0;
            }
        }
        QTextStream(stderr) << "fixture replay response missing\n";
        return 1;
    }
    QTextStream(stderr) << "unknown pixovuectl command\n";
    return 2;
}
