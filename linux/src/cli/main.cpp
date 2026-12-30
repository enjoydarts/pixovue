#include "../ipc/protocol.h"

#include <QCoreApplication>
#include <QCommandLineParser>
#include <QFile>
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

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("pixovuectl"));
    const QStringList args = app.arguments();
    if (args.size() < 2) {
        QTextStream(stderr) << "usage: pixovuectl status --json | fixture replay <fixture.json>\n";
        return 2;
    }
    QLocalSocket socket;
    pixovue::ipc::FrameDecoder decoder;
    QString error;
    QJsonObject snapshot;
    if (!connectAndReadSnapshot(socket, decoder, &snapshot, &error)) {
        QTextStream(stderr) << "Core IPC unavailable: " << error << '\n';
        return 1;
    }
    if (args.at(1) == QStringLiteral("status")) {
        if (args.size() != 3 || args.at(2) != QStringLiteral("--json") || snapshot.isEmpty()) {
            QTextStream(stderr) << "usage: pixovuectl status --json\n";
            return 2;
        }
        QTextStream(stdout) << QJsonDocument(snapshot).toJson(QJsonDocument::Compact) << '\n';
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
