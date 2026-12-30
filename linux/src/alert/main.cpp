#include "../ipc/protocol.h"

#include "ServiceWatchdog.hpp"

#include <QCoreApplication>
#include <QCommandLineParser>
#include <QDebug>
#include <QJsonArray>
#include <QJsonObject>
#include <QLocalSocket>
#include <QSet>
#include <QTimer>
#include <QTextStream>
#include <utility>

namespace {

class FixtureAlertMonitor final : public QObject {
    Q_OBJECT
public:
    explicit FixtureAlertMonitor(QString socketPath, bool fixtureMode, QObject *parent = nullptr)
        : QObject(parent), socketPath_(std::move(socketPath)), fixtureMode_(fixtureMode) {
        retry_.setInterval(2000);
        connect(&retry_, &QTimer::timeout, this, &FixtureAlertMonitor::connectCore);
        connect(&socket_, &QLocalSocket::connected, this, &FixtureAlertMonitor::sendHello);
        connect(&socket_, &QLocalSocket::readyRead, this, &FixtureAlertMonitor::readCore);
        connect(&socket_, &QLocalSocket::disconnected, this, &FixtureAlertMonitor::scheduleReconnect);
        retry_.start();
        connectCore();
    }

private slots:
    void connectCore() {
        if (socket_.state() != QLocalSocket::UnconnectedState) return;
        socket_.connectToServer(socketPath_);
    }

    void sendHello() {
        const QJsonObject hello{{QStringLiteral("type"), QStringLiteral("hello")},
                                {QStringLiteral("v"), pixovue::ipc::kVersion},
                                {QStringLiteral("role"), QStringLiteral("alert")},
                                {QStringLiteral("clientId"), QStringLiteral("pixovue-alert")}};
        socket_.write(pixovue::ipc::encodeFrame(hello));
        socket_.flush();
    }

    void readCore() {
        if (!decoder_.append(socket_.readAll())) {
            socket_.abort();
            return;
        }
        for (const QJsonObject &message : decoder_.takeFrames()) {
            const QString type = message.value(QStringLiteral("type")).toString();
            const QString generation = message.value(QStringLiteral("generation")).toString();
            const quint64 revision = static_cast<quint64>(message.value(QStringLiteral("revision")).toDouble());
            if (type == QStringLiteral("snapshot")) {
                generation_ = generation;
                revision_ = revision;
                state_ = message.value(QStringLiteral("state")).toObject();
                continue;
            }
            if (type == "fixture.alert") {
                simulate(message);
                continue;
            }
            if (type != QStringLiteral("delta")) continue;
            if (generation != generation_ || revision != revision_ + 1) {
                const QJsonObject request{{QStringLiteral("type"), QStringLiteral("snapshot")},
                                          {QStringLiteral("v"), pixovue::ipc::kVersion}};
                socket_.write(pixovue::ipc::encodeFrame(request));
                socket_.flush();
                continue;
            }
            revision_ = revision;
            state_ = message.value(QStringLiteral("state")).toObject();
        }
    }

    void scheduleReconnect() {
        decoder_.reset();
        generation_.clear();
        revision_ = 0;
        if (!retry_.isActive()) retry_.start();
    }

private:
    void simulate(const QJsonObject& message) {
        if (!fixtureMode_ || state_.value("core").toObject().value("fixtureMode") != true ||
            message["synthetic"] != true)
            return;
        const auto key = message["eventKey"].toString();
        if (key.isEmpty() || key.size() > 160)
            return;
        QTextStream(stderr) << "fixture_notification_recorded (no audio)\n";
        socket_.write(pixovue::ipc::encodeFrame(QJsonObject{{"type", "fixture.alert-ack"},
            {"v", pixovue::ipc::kVersion}, {"eventKey", key}}));
        socket_.flush();
    }

    QString socketPath_;
    bool fixtureMode_ = false;
    QLocalSocket socket_;
    QTimer retry_;
    pixovue::ipc::FrameDecoder decoder_;
    QString generation_;
    quint64 revision_ = 0;
    QJsonObject state_;
};

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("pixovue-alert"));
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Pixovue alert IPC observer; live audio disabled"));
    parser.addHelpOption();
    parser.addOption({QStringLiteral("fixture"), QStringLiteral("Enable in-memory synthetic audio sink only")});
    parser.addOption({QStringLiteral("socket"), QStringLiteral("Core local socket path"),
                      QStringLiteral("path"), QStringLiteral("/run/pixovue/core.sock")});
    parser.process(app);
    FixtureAlertMonitor monitor(parser.value(QStringLiteral("socket")),
                                parser.isSet(QStringLiteral("fixture")), &app);
    pixovue::linuxapp::announceServiceReady(&monitor);
    return app.exec();
}

#include "main.moc"
