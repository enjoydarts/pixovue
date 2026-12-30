#include "../ipc/protocol.h"

#include "ServiceWatchdog.hpp"

#include <QCoreApplication>
#include <QCommandLineParser>
#include <QDateTime>
#include <QFileInfo>
#include <QHash>
#include <QUrl>
#include <memory>
#ifdef PIXOVUE_ALERT_AUDIO
#include <QAudioDevice>
#include <QMediaDevices>
#include <QSoundEffect>
#endif
#include <QJsonArray>
#include <QJsonObject>
#include <QLocalSocket>
#include <QSet>
#include <QTimer>
#include <QTextStream>
#include <utility>

namespace {

#ifdef PIXOVUE_ALERT_AUDIO
bool validSoundFile(const QFileInfo& info)
{
    return info.isAbsolute() && info.isFile() && info.isReadable() && info.size() > 0 &&
        info.size() <= 8 * 1024 * 1024 && info.suffix().toLower() == "wav";
}

int runAudioTest(QCoreApplication& app, const QHash<QString, QString>& liveSources)
{
    const QFileInfo info(qEnvironmentVariable("PIXOVUE_TEST_SOUND"));
    if (!validSoundFile(info) || QMediaDevices::defaultAudioOutput().isNull()) {
        QTextStream(stderr) << "A readable test PCM WAV and an available audio output are required.\n";
        return 2;
    }
    const auto canonical = info.canonicalFilePath();
    for (const auto& source : liveSources) {
        if (QFileInfo(source).canonicalFilePath() == canonical) {
            QTextStream(stderr) << "Select a dedicated test sound.\n";
            return 2;
        }
    }
    QSoundEffect sound;
    sound.setVolume(0.20f);
    bool requested = false;
    bool started = false;
    QObject::connect(&sound, &QSoundEffect::statusChanged, &app, [&] {
        if (sound.status() == QSoundEffect::Error) {
            app.exit(1);
        } else if (sound.status() == QSoundEffect::Ready && !requested) {
            requested = true;
            sound.play();
        }
    });
    QObject::connect(&sound, &QSoundEffect::playingChanged, &app, [&] {
        if (sound.isPlaying())
            started = true;
        else if (started)
            app.exit(0);
    });
    QTimer::singleShot(10000, &app, [&] {
        sound.stop();
        app.exit(1);
    });
    QTimer::singleShot(0, &app, [&] { sound.setSource(QUrl::fromLocalFile(info.absoluteFilePath())); });
    return app.exec();
}
#endif

class AlertMonitor final : public QObject {
    Q_OBJECT
public:
    explicit AlertMonitor(QString socketPath, bool fixtureMode, const QHash<QString, QString>& sources, QObject *parent = nullptr)
        : QObject(parent), socketPath_(std::move(socketPath)), fixtureMode_(fixtureMode) {
#ifdef PIXOVUE_ALERT_AUDIO
        if (!fixtureMode_) {
            for (auto it = sources.cbegin(); it != sources.cend(); ++it) {
                const QFileInfo info(it.value());
                if (!validSoundFile(info))
                    continue;
                auto* sound = new QSoundEffect(this);
                sounds_.insert(it.key(), sound);
                connect(sound, &QSoundEffect::statusChanged, this, &AlertMonitor::sendReady);
                connect(sound, &QSoundEffect::playingChanged, this, [this, sound] {
                    if (activeSound_ != sound)
                        return;
                    if (sound->isPlaying()) {
                        if (QDateTime::currentDateTimeUtc() >= deadline_) {
                            stopAudio(true);
                            return;
                        }
                        started_ = true;
                        report(activeKey_, "started");
                    } else {
                        stopAudio(sound->status() != QSoundEffect::Ready);
                    }
                });
                sound->setSource(QUrl::fromLocalFile(info.absoluteFilePath()));
            }
            connect(&devices_, &QMediaDevices::audioOutputsChanged, this, [this] {
                if (QMediaDevices::defaultAudioOutput().isNull())
                    stopAudio(true);
                sendReady();
            });
            audioTimer_.setSingleShot(true);
            connect(&audioTimer_, &QTimer::timeout, this, [this] { stopAudio(true); });
        }
#else
        Q_UNUSED(sources)
#endif
        retry_.setInterval(2000);
        connect(&retry_, &QTimer::timeout, this, &AlertMonitor::connectCore);
        connect(&socket_, &QLocalSocket::connected, this, &AlertMonitor::sendHello);
        connect(&socket_, &QLocalSocket::readyRead, this, &AlertMonitor::readCore);
        connect(&socket_, &QLocalSocket::disconnected, this, &AlertMonitor::scheduleReconnect);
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
                sendReady();
                continue;
            }
            if (type == "fixture.alert") {
                simulate(message);
                continue;
            }
            if (type == "alert.play") {
                play(message);
                continue;
            }
            if (type == "alert.cancel") {
                cancel(message["eventKey"].toString());
                continue;
            }
            if (type != QStringLiteral("delta")) continue;
            if (generation != generation_ || revision != revision_ + 1) {
                disconnectState();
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
        disconnectState();
        if (!retry_.isActive()) retry_.start();
    }

private:
    void disconnectState() {
        generation_.clear();
        revision_ = 0;
        state_ = {};
#ifdef PIXOVUE_ALERT_AUDIO
        stopAudio(true);
#endif
    }

    void sendReady() {
        if (fixtureMode_ || generation_.isEmpty() ||
            socket_.state() != QLocalSocket::ConnectedState)
            return;
        QJsonArray available;
#ifdef PIXOVUE_ALERT_AUDIO
        if (!QMediaDevices::defaultAudioOutput().isNull())
            for (auto it = sounds_.cbegin(); it != sounds_.cend(); ++it)
                if (it.value()->status() == QSoundEffect::Ready)
                    available.append(it.key());
#endif
        send(QJsonObject{{"type", "alert.ready"}, {"v", pixovue::ipc::kVersion}, {"sounds", available}});
    }

    void send(const QJsonObject& message) {
        if (socket_.state() == QLocalSocket::ConnectedState) {
            socket_.write(pixovue::ipc::encodeFrame(message));
            socket_.flush();
        }
    }

    void report(const QString& key, const QString& status) {
        send(QJsonObject{{"type", "alert.status"}, {"v", pixovue::ipc::kVersion},
                         {"eventKey", key}, {"state", status}});
    }

    static int priority(const QString& sound) {
        if (sound == "tsunami-warning")
            return 6;
        if (sound == "eew-warning")
            return 5;
        if (sound == "tsunami-advisory")
            return 4;
        if (sound == "eew-forecast")
            return 3;
        return sound == "space-weather" ? 2 : sound == "chime" ? 1 : 0;
    }

    void play(const QJsonObject& message) {
        if (fixtureMode_ || generation_.isEmpty() ||
            state_.value("core").toObject().value("fixtureMode") != false)
            return;
        const auto key = message["eventKey"].toString();
        if (key.isEmpty() || key.size() > 160)
            return;
#ifdef PIXOVUE_ALERT_AUDIO
        const auto expires = QDateTime::fromString(message["expiresUtc"].toString(), Qt::ISODateWithMs);
        const auto milliseconds = QDateTime::currentDateTimeUtc().msecsTo(expires);
        const auto tone = message["sound"].toString();
        auto* sound = sounds_.value(tone);
        const auto volume = message["volume"].toInt();
        const int nextPriority = priority(tone);
        if (expires.isValid() && expires.offsetFromUtc() == 0 && milliseconds > 0 && milliseconds <= 1000 &&
            sound && sound->status() == QSoundEffect::Ready && volume > 0 && volume <= 100 &&
            !QMediaDevices::defaultAudioOutput().isNull() && nextPriority > activePriority_ &&
            !activeKeys_.contains(key)) {
            stopAudio(true);
            activeSound_ = sound;
            activeKey_ = key;
            activePriority_ = nextPriority;
            deadline_ = expires;
            activeKeys_.insert(key);
            // A Core generation can dispatch a key at most once. Bound local defense-in-depth.
            if (activeKeys_.size() > 256)
                activeKeys_.erase(activeKeys_.begin());
            sound->setVolume(volume / 100.0f);
            sound->play();
            if (activeSound_)
                audioTimer_.start(29000);
            return;
        }
#endif
        report(key, "uncertain");
    }

    void cancel(const QString& key) {
#ifdef PIXOVUE_ALERT_AUDIO
        if (key == activeKey_)
            stopAudio(true);
#else
        Q_UNUSED(key)
#endif
    }

#ifdef PIXOVUE_ALERT_AUDIO
    void stopAudio(bool interrupted) {
        if (!activeSound_)
            return;
        auto* sound = activeSound_;
        activeSound_ = nullptr;
        audioTimer_.stop();
        auto key = std::exchange(activeKey_, {});
        const bool completed = std::exchange(started_, false) && !interrupted;
        activePriority_ = 0;
        sound->stop();
        report(key, completed ? "finished" : "uncertain");
    }
#endif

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
#ifdef PIXOVUE_ALERT_AUDIO
    QMediaDevices devices_;
    QHash<QString, QSoundEffect*> sounds_;
    QSet<QString> activeKeys_;
    QSoundEffect* activeSound_ = nullptr;
    QString activeKey_;
    QDateTime deadline_;
    QTimer audioTimer_;
    int activePriority_ = 0;
    bool started_ = false;
#endif
};

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("pixovue-alert"));
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Pixovue alert audio process"));
    parser.addHelpOption();
    parser.addOption({"test-audio", "Play the dedicated PIXOVUE_TEST_SOUND PCM WAV at low volume"});
    parser.addOption({QStringLiteral("fixture"), QStringLiteral("Enable in-memory synthetic audio sink only")});
    parser.addOption({QStringLiteral("socket"), QStringLiteral("Core local socket path"),
                      QStringLiteral("path"), QStringLiteral("/run/pixovue/core.sock")});
    const QHash<QString, QString> options{{"warning-sound", "eew-warning"},
        {"forecast-sound", "eew-forecast"}, {"tsunami-warning-sound", "tsunami-warning"},
        {"tsunami-advisory-sound", "tsunami-advisory"}, {"space-weather-sound", "space-weather"}, {"chime-sound", "chime"}};
    for (auto it = options.cbegin(); it != options.cend(); ++it)
        parser.addOption({it.key(), "Select a local PCM WAV alert sound", "path"});
    parser.process(app);
    QHash<QString, QString> sources;
    for (auto it = options.cbegin(); it != options.cend(); ++it) {
        auto environmentKey = QByteArray("PIXOVUE_") + it.key().toUpper().toLatin1().replace('-', '_');
        sources[it.value()] = parser.isSet(it.key()) ? parser.value(it.key())
            : qEnvironmentVariable(environmentKey.constData());
    }
    if (parser.isSet("test-audio")) {
        if (parser.isSet("fixture"))
            return 2;
#ifdef PIXOVUE_ALERT_AUDIO
        return runAudioTest(app, sources);
#else
        QTextStream(stderr) << "Audio support is unavailable in this build.\n";
        return 2;
#endif
    }
    AlertMonitor monitor(parser.value(QStringLiteral("socket")),
                         parser.isSet(QStringLiteral("fixture")), sources, &app);
    pixovue::linuxapp::announceServiceReady(&monitor);
    return app.exec();
}

#include "main.moc"
