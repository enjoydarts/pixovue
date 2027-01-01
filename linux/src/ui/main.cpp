#include "ThemeController.hpp"
#include "LunarImageProvider.hpp"
#include "IdleCursor.hpp"
#include "SignatureDiagnostics.hpp"
#include "SmartRotation.hpp"
#include "Operations.hpp"
#include "../ipc/protocol.h"
#include "ServiceWatchdog.hpp"

#include <QCommandLineParser>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QLocalSocket>
#include <QLocale>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSettings>
#include <QTimer>
#include <QUrl>
#include <memory>

namespace {
constexpr qsizetype frameLimit = pixovue::ipc::kMaxFrameBytes;
constexpr int captureAttempts = 20;

QJsonObject resourceObject(const QString &name) {
    QFile file(name);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject{};
}

QDateTime utcDateTime(const QJsonValue &value) {
    return QDateTime::fromString(value.toString(), Qt::ISODate);
}

class SceneState final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap snapshot READ snapshot NOTIFY snapshotChanged)
    Q_PROPERTY(QString time READ time NOTIFY clockChanged)
    Q_PROPERTY(QString date READ date NOTIFY clockChanged)
    Q_PROPERTY(QString localDay READ localDay NOTIFY clockChanged)
    Q_PROPERTY(QString utc READ utc NOTIFY clockChanged)
    Q_PROPERTY(QString zone READ zone NOTIFY clockChanged)
    Q_PROPERTY(bool synchronized READ synchronized NOTIFY clockChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY snapshotChanged)
    Q_PROPERTY(bool night READ night NOTIFY snapshotChanged)
    Q_PROPERTY(bool majorAlert READ majorAlert NOTIFY snapshotChanged)
    Q_PROPERTY(QVariantMap galleryLibrary READ galleryLibrary NOTIFY galleryLibraryChanged)
    Q_PROPERTY(QString settingsResult READ settingsResult NOTIFY settingsResultChanged)
    Q_PROPERTY(bool galleryUsable READ galleryUsable NOTIFY clockChanged)
public:
    SceneState(ThemeController &theme, bool fixture, QObject *parent = nullptr)
        : QObject(parent), theme_(theme), fixedClock_(fixture) {
        if (!fixedClock_) galleryLibrary_ = QSettings().value(QStringLiteral("gallery/library")).toMap();
        timer_.setInterval(std::chrono::seconds(1));
        connect(&timer_, &QTimer::timeout, this, &SceneState::tick);
        timer_.start();
    }
    void receive(QJsonObject value) {
        auto previous = snapshot_;
        previous.remove("clock");
        auto next = value;
        next.remove("clock");
        const bool changed = !connected_ || previous != next;
        const auto previousUtc = snapshot_.value("clock").toObject().value("utc");
        const auto nextUtc = value.value("clock").toObject().value("utc");
        if (!anchor_.isValid() || previousUtc != nextUtc || !connected_) anchor_.restart();
        if (!fixedClock_ && !connected_ && value["settings"].isObject() &&
            value["settings"].toObject()["themeMode"] != theme_.mode())
            emit settingsRequested(QJsonObject{{"themeMode", theme_.mode()}});
        snapshot_ = std::move(value);
        connected_ = !fixedClock_ || snapshot_.value("fixtureConnected").toBool(true);
        tick();
        if (changed) {
            emit snapshotChanged();
            if (fixedClock_) emit galleryLibraryChanged();
        }
    }
    void disconnected() {
        connected_ = false;
        if (settingsResult_ == QStringLiteral("saving")) completeSettings(QStringLiteral("disconnected"));
        tick();
        emit snapshotChanged();
    }
    QVariantMap snapshot() const {
        auto safe = snapshot_;
        auto journey = safe.value("journey").toObject();
        if (!journey.isEmpty()) {
            journey.insert("mapPath", renderAsset(journey.value("mapPath"), journey.value("mapDataUrl"),
                                                  QStringLiteral("data:image/png;base64,")));
            journey.remove("mapDataUrl");
            safe.insert("journey", journey);
        }
        auto gallery = safe.value("gallery").toObject();
        if (!gallery.isEmpty()) {
            QJsonArray works;
            for (const auto &value : gallery.value("artworks").toArray()) {
                auto work = value.toObject();
                work.insert("imagePath", renderAsset(work.value("imagePath"), work.value("imageDataUrl"),
                                                      QStringLiteral("data:image/jpeg;base64,")));
                work.remove("imageDataUrl");
                works.push_back(work);
            }
            gallery.insert("artworks", works);
            safe.insert("gallery", gallery);
        }
        auto earth = safe.value("earth").toObject();
        if (!earth.isEmpty()) {
            earth.insert("imagePath", renderAsset(earth.value("imagePath"), earth.value("imageDataUrl"),
                                                  QStringLiteral("data:image/png;base64,")));
            earth.remove("imageDataUrl");
            safe.insert("earth", earth);
        }
        auto appearance = safe.value("appearance").toObject();
        appearance.insert("panorama", renderAsset(appearance.value("panoramaPath"), {},
                                                  QStringLiteral("data:image/png;base64,")));
        if (!fixedClock_) {
            const auto image = QStandardPaths::locate(QStandardPaths::AppDataLocation, "panorama.jpg");
            const QFileInfo file(image);
            if (file.isFile() && !file.isSymLink() && file.size() <= 12 * 1024 * 1024)
                appearance["panorama"] = QUrl::fromLocalFile(image).toString();
        }
        appearance.remove("panoramaPath");
        safe.insert("appearance", appearance);
        return safe.toVariantMap();
    }
    QString time() const { return synchronized() ? local_.toString(QStringLiteral("HH:mm")) : QStringLiteral("—:—"); }
    QString utc() const { return synchronized() ? local_.toUTC().toString(Qt::ISODate) : QString{}; }
    QString localDay() const { return local_.date().toString(Qt::ISODate); }
    QString date() const {
        return synchronized() ? QLocale(QLocale::Japanese, QLocale::Japan).toString(local_.date(), QStringLiteral("M月d日 dddd"))
                              : QStringLiteral("時刻同期を確認中");
    }
    QString zone() const { return local_.isValid() ? local_.timeZoneAbbreviation() : QString::fromUtf8(timezone().id()); }
    bool synchronized() const {
        return local_.isValid() && snapshot_.value("clock").toObject().value("ntpSynced").toBool();
    }
    bool connected() const { return connected_; }
    bool night() const { return snapshot_.value("display").toObject().value("night").toBool(); }
    bool majorAlert() const { return activeAlert().value("major").toBool(); }
    Q_INVOKABLE QString localLabel(const QString &value) const {
        const auto time = QDateTime::fromString(value, Qt::ISODate);
        if (!time.isValid()) return QStringLiteral("—");
        if (time.timeSpec() == Qt::LocalTime) return time.toString(QStringLiteral("HH:mm"));
        return time.toTimeZone(timezone()).toString(QStringLiteral("HH:mm t"));
    }
    Q_INVOKABLE QString datedLabel(const QString &value) const {
        const auto time = QDateTime::fromString(value, Qt::ISODate);
        if (!time.isValid()) return QStringLiteral("—");
        if (time.timeSpec() == Qt::LocalTime) return time.toString(QStringLiteral("MM/dd HH:mm"));
        return time.toTimeZone(timezone()).toString(QStringLiteral("MM/dd HH:mm t"));
    }
    Q_INVOKABLE void select(const QString &scene) {
        if (scene != QStringLiteral("settings")) emit sceneSelected(scene);
    }
    QVariantMap galleryLibrary() const {
        return fixedClock_ ? snapshot_.value("galleryLibrary").toObject().toVariantMap() : galleryLibrary_;
    }
    Q_INVOKABLE void updateGalleryLibrary(const QString &action, const QString &id) {
        if (fixedClock_ || !QRegularExpression(QStringLiteral("^[a-f0-9]{64}$")).match(id).hasMatch()) return;
        auto next = galleryLibrary_;
        if (action == QStringLiteral("pin")) {
            next.insert(QStringLiteral("pinned"), next.value(QStringLiteral("pinned")).toString() == id ? QString{} : id);
        } else if (action == QStringLiteral("favorite") || action == QStringLiteral("viewed") || action == QStringLiteral("hidden")) {
            const auto key = action == QStringLiteral("favorite") ? QStringLiteral("favorites") :
                action == QStringLiteral("hidden") ? QStringLiteral("hidden") : QStringLiteral("history");
            auto values = next.value(key).toStringList();
            if (!values.removeAll(id) || action == QStringLiteral("viewed")) values.prepend(id);
            while (values.size() > 100) values.removeLast();
            next.insert(key, values);
        } else {
            return;
        }
        if (next == galleryLibrary_) return;
        QSettings settings;
        settings.setAtomicSyncRequired(true);
        settings.setValue(QStringLiteral("gallery/library"), next);
        settings.sync();
        if (settings.status() == QSettings::NoError) {
            galleryLibrary_ = std::move(next);
            emit galleryLibraryChanged();
        }
    }
    QString settingsResult() const { return settingsResult_; }
    void completeSettings(const QString &result) {
        settingsResult_ = result;
        emit settingsResultChanged();
    }
    Q_INVOKABLE bool updateSettings(const QVariantMap &patch) {
        if (!connected_ || fixedClock_ || patch.isEmpty()) return false;
        completeSettings(QStringLiteral("saving"));
        emit settingsRequested(QJsonObject::fromVariantMap(patch));
        return true;
    }
    Q_INVOKABLE void muteAlert(const QString &eventKey) {
        if (connected_ && !fixedClock_ && !eventKey.isEmpty()) emit muteRequested(eventKey);
    }
    bool galleryUsable() const {
        const auto gallery = snapshot_.value("gallery").toObject();
        const auto expiry = utcDateTime(gallery.value("expiresAt"));
        const auto status = gallery.value("status").toString();
        return synchronized() && expiry.isValid() && local_ < expiry &&
            (status == QStringLiteral("ok") || status == QStringLiteral("partial"));
    }
    void tick() {
        const auto clock = snapshot_.value("clock").toObject();
        const auto astronomyEnvelope = snapshot_.value("astronomy").toObject();
        const auto astronomy = astronomyEnvelope.contains("payload") ?
            astronomyEnvelope.value("payload").toObject() : astronomyEnvelope;
        const auto tz = timezone();
        const auto time = utcDateTime(clock.value("utc"));
        local_ = (fixedClock_ || !anchor_.isValid() ? time : time.addMSecs(anchor_.elapsed())).toTimeZone(tz);
        theme_.updateContext(local_, synchronized(), tz, utcDateTime(astronomy.value("sunrise")),
                             utcDateTime(astronomy.value("sunset")), night(), majorAlert());
        emit clockChanged();
    }

signals:
    void snapshotChanged();
    void clockChanged();
    void sceneSelected(const QString &scene);
    void settingsRequested(const QJsonObject &patch);
    void muteRequested(const QString &eventKey);
    void settingsResultChanged();
    void galleryLibraryChanged();

private:
    QString renderAsset(const QJsonValue &file, const QJsonValue &inlineData, const QString &mediaType) const {
        const auto data = inlineData.toString();
        if (data.size() < frameLimit && data.startsWith(mediaType)) return data;
        const auto path = file.toString();
        return fixedClock_ && path.startsWith(u'/') ? QUrl::fromLocalFile(path).toString() : QString{};
    }
    QTimeZone timezone() const {
        const auto zone = QTimeZone(snapshot_.value("clock").toObject().value("timezone").toString().toUtf8());
        return zone.isValid() ? zone : QTimeZone::systemTimeZone();
    }
    QJsonObject activeAlert() const { return snapshot_.value("disasters").toObject().value("active").toObject(); }

    ThemeController &theme_;
    bool fixedClock_, connected_ = false;
    QJsonObject snapshot_;
    QString settingsResult_;
    QVariantMap galleryLibrary_;
    QElapsedTimer anchor_;
    QDateTime local_;
    QTimer timer_;
};

class CoreConnection final : public QObject {
public:
    CoreConnection(QString path, SceneState &view, QObject *parent = nullptr)
        : QObject(parent), path_(std::move(path)), view_(view) {
        socket_.setReadBufferSize(frameLimit + qsizetype(sizeof(quint32)));
        retry_.setSingleShot(true);
        retry_.setInterval(2000);
        connect(&retry_, &QTimer::timeout, this, [this] { socket_.connectToServer(path_); });
        connect(&socket_, &QLocalSocket::connected, this, [this] {
            const QJsonObject hello{{"type", "hello"}, {"v", pixovue::ipc::kVersion},
                                    {"role", "ui"}, {"clientId", "pixovue-ui"}};
            socket_.write(pixovue::ipc::encodeFrame(hello));
        });
        connect(&socket_, &QLocalSocket::readyRead, this, [this] { readFrames(); });
        connect(&socket_, &QLocalSocket::disconnected, this, [this] { reconnect(); });
        connect(&socket_, &QLocalSocket::errorOccurred, this, [this](QLocalSocket::LocalSocketError) { reconnect(); });
        connect(&view_, &SceneState::sceneSelected, this, [this](const QString &scene) {
            if (scene.startsWith(QStringLiteral("gallery-artwork:")) || scene == "quake-history-next" ||
                scene == "tsunami-history-next" || scene.startsWith("market-favorite:")) {
                if (revision_ >= 0) sendSelection(scene);
                return;
            }
            if (selectedScene_ == scene) return;
            selectedScene_ = scene;
            if (revision_ >= 0) sendSelection(selectedScene_);
        });
        connect(&view_, &SceneState::muteRequested, this, [this](const QString &eventKey) {
            if (revision_ < 0) return;
            const QJsonObject request{{"type", "alert.mute"}, {"v", pixovue::ipc::kVersion}, {"eventKey", eventKey}};
            socket_.write(pixovue::ipc::encodeFrame(request));
        });
        connect(&view_, &SceneState::settingsRequested, this, [this](const QJsonObject &patch) {
            if (revision_ < 0) return;
            const QJsonObject request{{"type", "settings.update"}, {"v", pixovue::ipc::kVersion},
                                      {"data", QJsonObject{{"patch", patch}}}};
            socket_.write(pixovue::ipc::encodeFrame(request));
        });
        socket_.connectToServer(path_);
    }

private:
    void reconnect() {
        if (retry_.isActive()) return;
        retry_.start();
        decoder_.reset();
        generation_ = {};
        revision_ = -1;
        socket_.abort();
        view_.disconnected();
    }
    void readFrames() {
        if (!decoder_.append(socket_.readAll())) {
            reconnect();
            return;
        }
        for (const auto &frame : decoder_.takeFrames()) {
            if (!accept(frame)) {
                reconnect();
                return;
            }
        }
    }
    bool accept(const QJsonObject &message) {
        const auto type = message.value("type").toString();
        if (type == QStringLiteral("settings.result") && message.value("v").toInt() == pixovue::ipc::kVersion) {
            view_.completeSettings(message.value("ok").toBool() ? QStringLiteral("saved") :
                                   message.value("code").toString(QStringLiteral("invalid_settings")));
            return true;
        }
        const auto generation = message.value("generation");
        const auto revision = message.value("revision").toInteger(-1);
        if (message.value("v").toInt() != pixovue::ipc::kVersion || !generation.isString() || revision < 0 ||
            !message.value("state").isObject()) return false;
        const bool firstSnapshot = revision_ < 0 && type == QStringLiteral("snapshot");
        const bool contiguousDelta = type == QStringLiteral("delta") && generation == generation_ &&
            revision == revision_ + 1;
        if (type != QStringLiteral("snapshot") && !contiguousDelta) return false;
        state_ = message.value("state").toObject();
        revision_ = revision;
        generation_ = generation;
        view_.receive(state_);
        if (firstSnapshot && !selectedScene_.isEmpty()) sendSelection(selectedScene_);
        return true;
    }
    void sendSelection(const QString &scene) {
        const QJsonObject request{{"type", "scene.select"}, {"v", pixovue::ipc::kVersion},
                                  {"sceneId", scene}};
        socket_.write(pixovue::ipc::encodeFrame(request));
    }

    QString path_, selectedScene_;
    SceneState &view_;
    QLocalSocket socket_;
    QTimer retry_;
    pixovue::ipc::FrameDecoder decoder_;
    QJsonValue generation_;
    qint64 revision_ = -1;
    QJsonObject state_;
};

QJsonObject fixtureState(const QString &fileName) {
    QFile fixture(fileName);
    if (!fixture.open(QIODeviceBase::ReadOnly) || fixture.size() > frameLimit) return {};
    const auto document = QJsonDocument::fromJson(fixture.readAll());
    if (!document.isObject()) return {};
    const auto root = document.object();
    return root.contains("state") ? root.value("state").toObject() : root;
}
}

int main(int argc, char **argv) {
    QGuiApplication application(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("pixovue-ui"));
    QCoreApplication::setOrganizationName(QStringLiteral("Pixovue"));
    QQuickStyle::setStyle(QStringLiteral("Basic"));
    // Initialize Qt's system font database before fontconfig sees application fonts.
    (void)QFontDatabase::families();
    QFontDatabase::addApplicationFont(QStringLiteral(":/pixovue/fonts/Manrope_400Regular.ttf"));
    QFontDatabase::addApplicationFont(QStringLiteral(":/pixovue/fonts/Manrope_700Bold.ttf"));

    QCommandLineParser cli;
    cli.addHelpOption();
    cli.addOptions({
        {"socket", "Pixovue Core Unix socket", "path", "/run/pixovue/core.sock"},
        {"windowed", "Open a regular window"},
        {"fixture", "Load a synthetic Core snapshot instead of connecting to Core", "path"},
        {"capture", "Save a rendered native window as PNG (requires --fixture)", "path"},
        {"diagnostics", "Write fixture-only runtime text and frame measurements as JSON", "path"},
        {"clock-serif", "Use a serif clock only in fixture preview"},
        {"scene", "Open a scene or settings page by ID", "scene", "clock"},
        {"theme", "Override dark, light, or auto in fixture mode", "mode"},
        {"size", "Window size in logical pixels in windowed mode", "widthxheight", "1280x800"}
    });
    cli.process(application);

    const QString fixtureFile = cli.value(QStringLiteral("fixture"));
    const QString captureFile = cli.value(QStringLiteral("capture"));
    const QString diagnosticsFile = cli.value(QStringLiteral("diagnostics"));
    const bool serifClockPreview = cli.isSet(QStringLiteral("clock-serif"));
    const QString scene = cli.value(QStringLiteral("scene"));
    const auto routes = resourceObject(QStringLiteral(":/pixovue/data/screen-routes.json"));
    const QString overrideTheme = cli.value(QStringLiteral("theme"));
    const QRegularExpression sizePattern(QStringLiteral("^([1-9][0-9]{2,3})x([1-9][0-9]{2,3})$"));
    const auto size = sizePattern.match(cli.value(QStringLiteral("size")));
    if (!size.hasMatch() || size.captured(1).toInt() > 4096 || size.captured(2).toInt() > 4096 ||
        (!captureFile.isEmpty() && fixtureFile.isEmpty()) || (!diagnosticsFile.isEmpty() && fixtureFile.isEmpty()) ||
        (!captureFile.isEmpty() && !diagnosticsFile.isEmpty()) ||
        (serifClockPreview && fixtureFile.isEmpty()) || (!overrideTheme.isEmpty() && fixtureFile.isEmpty()) ||
        !routes.contains(scene)) {
        qCritical("Invalid preview options");
        return 2;
    }

    ThemeController theme(fixtureFile.isEmpty());
    SceneState state(theme, !fixtureFile.isEmpty());
    std::unique_ptr<CoreConnection> core;
    if (fixtureFile.isEmpty()) {
        core = std::make_unique<CoreConnection>(cli.value(QStringLiteral("socket")), state);
    } else {
        const auto fixture = fixtureState(fixtureFile);
        if (fixture.isEmpty()) {
            qCritical("Invalid fixture snapshot");
            return 2;
        }
        const auto preferences = fixture.value("theme").toObject();
        const auto initialMode = overrideTheme.isEmpty() ? preferences.value("mode").toString("dark") : overrideTheme;
        if (!theme.preview(initialMode, preferences.value("method").toString("solar"),
                           preferences.value("lightStart").toString("07:00"),
                           preferences.value("darkStart").toString("19:00"))) {
            qCritical("Invalid fixture theme");
            return 2;
        }
        if (fixture.value("disasters").toObject().value("active").toObject().value("major").toBool()) {
            auto prior = fixture;
            prior.remove("disasters");
            if (initialMode == "auto") {
                auto clock = prior["clock"].toObject();
                const auto sunrise = utcDateTime(prior["astronomy"].toObject()["sunrise"]);
                if (sunrise.isValid()) {
                    clock["utc"] = sunrise.addSecs(-60).toString(Qt::ISODate);
                    prior["clock"] = clock;
                }
            }
            state.receive(prior);
        }
        state.receive(fixture);
    }

    SmartRotation smartRotation;
    Operations operations(fixtureFile.isEmpty());
    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("lunar"), new LunarImageProvider);
    QQmlContext *context = engine.rootContext();
    context->setContextProperty(QStringLiteral("sceneState"), &state);
    context->setContextProperty(QStringLiteral("smartRotation"), &smartRotation);
    context->setContextProperty(QStringLiteral("operations"), &operations);
    context->setContextProperty(QStringLiteral("themeController"), &theme);
    context->setContextProperty(QStringLiteral("startScene"), scene);
    context->setContextProperty(QStringLiteral("screenRoutes"), routes.toVariantMap());
    context->setContextProperty(QStringLiteral("landFeatures"),
        resourceObject(QStringLiteral(":/pixovue/data/natural-earth-land.geojson")).value("features").toVariant());
    context->setContextProperty(QStringLiteral("freezeRotation"), !fixtureFile.isEmpty());
    context->setContextProperty(QStringLiteral("previewWidth"), size.captured(1).toInt());
    context->setContextProperty(QStringLiteral("previewHeight"), size.captured(2).toInt());
    context->setContextProperty(QStringLiteral("isWindowed"), cli.isSet(QStringLiteral("windowed")) || !captureFile.isEmpty() || !diagnosticsFile.isEmpty());
    context->setContextProperty(QStringLiteral("serifClockPreview"), serifClockPreview);
    engine.load(QUrl(QStringLiteral("qrc:/pixovue/ui/Main.qml")));
    if (engine.rootObjects().isEmpty()) return 3;
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    if (!window) return 3;
    IdleCursor idleCursor(window);
    std::unique_ptr<pixovue::linuxapp::SignatureDiagnostics> diagnostics;
    if (!diagnosticsFile.isEmpty())
        diagnostics = std::make_unique<pixovue::linuxapp::SignatureDiagnostics>(window, diagnosticsFile);
    if (fixtureFile.isEmpty()) {
        QObject::connect(window, &QQuickWindow::frameSwapped, window, [window] {
            pixovue::linuxapp::announceServiceReady(window);
        }, Qt::ConnectionType(Qt::QueuedConnection | Qt::SingleShotConnection));
    }

    if (!captureFile.isEmpty()) {
        auto *capture = new QTimer(window);
        capture->setInterval(200);
        auto tries = std::make_shared<int>(0);
        QObject::connect(capture, &QTimer::timeout, window, [window, captureFile, tries, &application] {
            const auto image = window->grabWindow();
            if (!image.isNull() && image.save(captureFile, "PNG")) application.exit(0);
            else if (++*tries >= captureAttempts) application.exit(4);
        });
        capture->start();
    }
    return application.exec();
}

#include "main.moc"
