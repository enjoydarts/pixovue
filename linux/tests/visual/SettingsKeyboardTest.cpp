#include "IdleCursor.hpp"
#include "Operations.hpp"
#include "SmartRotation.hpp"
#include "ThemeController.hpp"

#include <QFile>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickItemGrabResult>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QKeyEvent>
#include <QQmlComponent>
#include <QTest>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QDateTime>
#include <QDir>
#include <QImage>
#include <QElapsedTimer>
#include <QRectF>

#include <memory>

class KeyboardSceneState final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap snapshot READ snapshot NOTIFY snapshotChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY snapshotChanged)
    Q_PROPERTY(bool night READ night NOTIFY snapshotChanged)
    Q_PROPERTY(bool majorAlert READ majorAlert NOTIFY snapshotChanged)
    Q_PROPERTY(QString time READ time CONSTANT)
    Q_PROPERTY(QString date READ date CONSTANT)
    Q_PROPERTY(QString localDay READ localDay CONSTANT)
    Q_PROPERTY(QString utc READ utc CONSTANT)
    Q_PROPERTY(QString zone READ zone CONSTANT)
    Q_PROPERTY(bool synchronized READ synchronized CONSTANT)
    Q_PROPERTY(bool galleryUsable READ galleryUsable NOTIFY snapshotChanged)
    Q_PROPERTY(QString settingsResult READ settingsResult NOTIFY settingsResultChanged)
    Q_PROPERTY(QVariantMap galleryLibrary READ galleryLibrary CONSTANT)

public:
    explicit KeyboardSceneState(QObject *parent = nullptr) : QObject(parent) {
        QVariantList rotation;
        const QStringList ids{"clock", "weather", "forecast", "markets", "indoor", "news", "journey", "traffic",
            "astronomy", "cost", "night", "infra", "infra-world", "internet-health", "earth", "air-quality",
            "space-weather", "transit", "fuel-prices", "cost-of-living", "outdoor-conditions", "satellite",
            "day-night", "gallery", "my-infra"};
        for (const auto &id : ids)
            rotation.append(QVariantMap{{"sceneId", id}, {"enabled", true}, {"seconds", 30}});
        snapshot_ = {{"settings", QVariantMap{{"rotation", rotation}, {"rotationEnabled", true},
            {"smartRotation", false}, {"themeMode", "dark"}, {"nightEnabled", false}, {"journeyConsent", false},
            {"chimeEnabled", true}, {"chimeVolume", 25}, {"chimeStart", "06:30"}, {"chimeEnd", "22:00"},
            {"galleryTheme", "all"}, {"galleryExhibition", ""}, {"galleryMode", "museum"},
            {"galleryInterval", 5}, {"galleryClock", true}, {"galleryTranslation", true},
            {"galleryCommentary", true}, {"masterpieces", true}, {"galleryProviders", 1}}},
            {"clock", QVariantMap{{"utc", "2026-12-31T00:00:00Z"}, {"timezone", "Asia/Tokyo"}, {"ntpSynced", true}}},
            {"weather", QVariantMap{{"status", "unavailable"}}}, {"disasters", QVariantMap{}},
            {"core", QVariantMap{{"ready", true}}}};
    }

    QVariantMap snapshot() const { return snapshot_; }
    bool connected() const { return true; }
    bool night() const { return snapshot_.value("display").toMap().value("night").toBool(); }
    bool majorAlert() const { return majorAlert_; }
    void raiseAlert() {
        majorAlert_ = true;
        emit snapshotChanged();
    }
    QString time() const { return QStringLiteral("09:00"); }
    QString localDay() const { return QStringLiteral("2026-12-31"); }
    QString date() const { return QStringLiteral("2026年12月31日"); }
    QString utc() const { return QStringLiteral("00:00"); }
    QString zone() const { return QStringLiteral("JST"); }
    bool synchronized() const { return true; }
    bool galleryUsable() const { return galleryUsable_; }
    QString settingsResult() const { return settingsResult_; }
    QVariantMap galleryLibrary() const { return {}; }

    Q_INVOKABLE QString localLabel(const QString &value) const {
        Q_UNUSED(value)
        return QStringLiteral("09:00");
    }
    Q_INVOKABLE QString datedLabel(const QString &value) const {
        return QStringLiteral("12/31 ") + localLabel(value);
    }
    const QString &selectedScene() const { return selectedScene_; }
    int selectCount() const { return selectCount_; }
    const QList<QVariantMap> &updates() const { return updates_; }

    Q_INVOKABLE void select(const QString &scene) { selectedScene_ = scene; ++selectCount_; }
    void setNight(bool enabled) {
        snapshot_.insert("display", QVariantMap{{"night", enabled}});
        emit snapshotChanged();
    }
    void setWeatherAdvisory(bool active) {
        snapshot_.insert("disasters", QVariantMap{{"connection", "receiving"}, {"ledgerHealthy", true}});
        if (active) {
            const QVariantList alerts{QVariantMap{{"name", "訓練・乾燥注意報"}}};
            snapshot_.insert("weather-alert", QVariantMap{{"status", "ok"},
                {"payload", QVariantMap{{"alerts", alerts}}}});
        } else {
            snapshot_.remove("weather-alert");
        }
        emit snapshotChanged();
    }
    void setTrainingEvents(int revision = 1) {
        const QVariantMap first{{"kind", "eew"}, {"eventKey", "training/01"}, {"muted", true}, {"revision", revision},
                                {"training", true}, {"target", "unknown"}, {"category", "eew-warning"}};
        const QVariantMap second{{"kind", "eew"}, {"eventKey", "training/02"}, {"muted", false},
                                 {"training", true}, {"target", "out"}, {"category", "eew-forecast"}};
        snapshot_.insert("disasters", QVariantMap{{"active", first}, {"events", QVariantList{first, second}}});
        emit snapshotChanged();
    }
    void setForecastNotice() {
        const QVariantMap notice{{"title", "訓練・予報"}, {"category", "eew-forecast"}};
        snapshot_.insert("disasters", QVariantMap{{"connection", "receiving"}, {"notice", notice}});
        emit snapshotChanged();
    }
    void setRotation(const QVariantList &rotation) {
        auto settings = snapshot_.value("settings").toMap();
        settings.insert("rotation", rotation);
        snapshot_.insert("settings", settings);
        emit snapshotChanged();
    }
    void setScenePayload(const QString &scene, const QVariantMap &payload) {
        snapshot_.insert(scene, QVariantMap{{"status", "ok"}, {"payload", payload}});
        emit snapshotChanged();
    }
    void setGalleryAvailable(bool available) {
        galleryUsable_ = available;
        if (available) {
            const auto id = QString(64, QLatin1Char('a'));
            const QVariantMap rights{{"identifier", "CC BY 4.0"}, {"attribution", "Pixovue"},
                                     {"url", "https://example.test/rights"}};
            const QVariantMap artwork{{"id", id}, {"title", "湖畔の朝"}, {"creator", "Pixovue"},
                                      {"creationDate", "2026"}, {"institution", "合成作品"},
                                      {"sourceUrl", "https://example.test/work"}, {"rights", rights}};
            snapshot_.insert("gallery", QVariantMap{{"status", "ready"}, {"artworks", QVariantList{artwork}}});
        } else {
            snapshot_.remove("gallery");
        }
        emit snapshotChanged();
    }
    Q_INVOKABLE bool updateSettings(const QVariantMap &patch) {
        updates_.append(patch);
        settingsResult_ = QStringLiteral("saving");
        emit settingsResultChanged();
        QTimer::singleShot(0, this, [this, patch] {
            auto settings = snapshot_.value("settings").toMap();
            for (auto it = patch.constBegin(); it != patch.constEnd(); ++it)
                settings.insert(it.key(), it.value());
            snapshot_.insert("settings", settings);
            emit snapshotChanged();
            settingsResult_ = QStringLiteral("saved");
            emit settingsResultChanged();
        });
        return true;
    }
    Q_INVOKABLE void muteAlert(const QString &) {}
    Q_INVOKABLE void updateGalleryLibrary(const QString &action, const QString &id) {
        libraryActions_.append(action + ":" + id);
    }
    QStringList libraryActions() const { return libraryActions_; }
    Q_INVOKABLE void clearAlert() {
        majorAlert_ = false;
        emit snapshotChanged();
    }

signals:
    void snapshotChanged();
    void settingsResultChanged();

private:
    QVariantMap snapshot_;
    QList<QVariantMap> updates_;
    QString selectedScene_;
    QString settingsResult_;
    bool majorAlert_ = false;
    QStringList libraryActions_;
    bool galleryUsable_ = false;
    int selectCount_ = 0;
};

class SettingsKeyboardTest final : public QObject {
    Q_OBJECT
private slots:
    void init() {
        theme_ = std::make_unique<ThemeController>(false);
        smartRotation_ = std::make_unique<SmartRotation>();
        operations_ = std::make_unique<Operations>(false);
        sceneState_ = std::make_unique<KeyboardSceneState>();
        QFile routesFile(QStringLiteral(":/pixovue/data/screen-routes.json"));
        QVERIFY2(routesFile.open(QIODevice::ReadOnly), "screen-routes resource must be linked into test");
        const auto routes = QJsonDocument::fromJson(routesFile.readAll()).object().toVariantMap();

        engine_ = std::make_unique<QQmlApplicationEngine>();
        auto *context = engine_->rootContext();
        context->setContextProperty(QStringLiteral("sceneState"), sceneState_.get());
        context->setContextProperty(QStringLiteral("smartRotation"), smartRotation_.get());
        context->setContextProperty(QStringLiteral("operations"), operations_.get());
        context->setContextProperty(QStringLiteral("themeController"), theme_.get());
        context->setContextProperty(QStringLiteral("startScene"), QStringLiteral("clock"));
        context->setContextProperty(QStringLiteral("screenRoutes"), routes);
        context->setContextProperty(QStringLiteral("landFeatures"), QVariantList{});
        context->setContextProperty(QStringLiteral("freezeRotation"), false);
        context->setContextProperty(QStringLiteral("previewWidth"), 1280);
        context->setContextProperty(QStringLiteral("previewHeight"), 800);
        context->setContextProperty(QStringLiteral("isWindowed"), true);
        engine_->load(QUrl(QStringLiteral("qrc:/pixovue/ui/Main.qml")));
        QCOMPARE(engine_->rootObjects().size(), 1);
        window_ = qobject_cast<QQuickWindow *>(engine_->rootObjects().constFirst());
        QVERIFY(window_);
        window_->setProperty("paused", true);
        window_->requestActivate();
        QTRY_VERIFY(window_->isActive());
    }

    void cleanup() {
        window_ = nullptr;
        engine_.reset();
        sceneState_.reset();
        operations_.reset();
        smartRotation_.reset();
        theme_.reset();
    }

    void sceneChangesSelectCurrentCoreFeed() {
        const QList<QPair<QString, QString>> cases{
            {"indoor", "indoor"}, {"news", "news"}, {"journey", "journey"},
            {"journey-altitude-detail", "journey-elevation"}, {"forecast", "weather"},
            {"satellite", "satellite"}, {"clock", "clock"}
        };
        for (const auto &[page, feed] : cases) {
            const int previous = sceneState_->selectCount();
            window_->setProperty("currentScene", page);
            QTRY_COMPARE(sceneState_->selectedScene(), feed);
            QCoreApplication::processEvents();
            QCOMPARE(sceneState_->selectCount(), previous + 1);
        }
    }

    void legacyNightEntryDoesNotJoinManualRotation() {
        const auto running = window_->property("runningScenes").toList();
        QVERIFY(!running.isEmpty());
        for (const auto &entry : running)
            QVERIFY(entry.toString() != QStringLiteral("night"));

        window_->setProperty("currentScene", QStringLiteral("cost"));
        QTRY_COMPARE(page(), QStringLiteral("cost"));
        press(Qt::Key_Right);
        QTRY_COMPARE(page(), QStringLiteral("infra"));

        sceneState_->setRotation({QVariantMap{{"sceneId", "night"}, {"enabled", true}, {"seconds", 30}}});
        window_->setProperty("currentScene", QStringLiteral("cost"));
        QTRY_COMPARE(page(), QStringLiteral("cost"));
        press(Qt::Key_Right);
        QTRY_COMPARE(page(), QStringLiteral("clock"));

        // Automatic night mode remains quiet and alerts still interrupt it.
        sceneState_->setNight(true);
        QVERIFY(window_->property("quiet").toBool());
        sceneState_->raiseAlert();
        QTRY_VERIFY(window_->property("majorVisible").toBool());
    }

    void observatoryRoutesPreserveControlsAndYieldToAlerts() {
        window_->setProperty("currentScene", QStringLiteral("clock"));
        QTRY_COMPARE(page(), QStringLiteral("clock"));
        QTRY_VERIFY(window_->property("observatory").toBool());
        auto *host = window_->findChild<QQuickItem *>(QStringLiteral("observatoryHost"));
        QVERIFY(host);
        QTRY_VERIFY(host->property("item").value<QObject *>());
        QObject *clockBody = host->property("item").value<QObject *>();

        press(Qt::Key_Down);
        QTRY_VERIFY(window_->property("controls").toBool());
        QTRY_VERIFY(window_->property("observatory").toBool());
        auto *detail = window_->findChild<QQuickItem *>(QStringLiteral("detailAction"));
        QVERIFY(detail);
        QTRY_VERIFY(detail->isVisible());
        QCOMPARE(host->property("item").value<QObject *>(), clockBody);
        press(Qt::Key_Escape);
        QTRY_VERIFY(!window_->property("controls").toBool());
        QTRY_VERIFY(window_->property("observatory").toBool());

        press(Qt::Key_Return);
        QTRY_COMPARE(page(), QStringLiteral("weather"));
        QTRY_VERIFY(window_->property("observatory").toBool());
        press(Qt::Key_Return);
        QTRY_COMPARE(page(), QStringLiteral("forecast"));
        QTRY_VERIFY(!window_->property("observatory").toBool());
        press(Qt::Key_Escape);
        QTRY_COMPARE(page(), QStringLiteral("weather"));
        QTRY_VERIFY(window_->property("observatory").toBool());

        window_->setProperty("paused", false);
        press(Qt::Key_Space);
        QTRY_VERIFY(window_->property("paused").toBool());
        QTRY_VERIFY(window_->property("observatory").toBool());
        press(Qt::Key_Space);
        QTRY_VERIFY(!window_->property("paused").toBool());

        press(Qt::Key_S);
        QTRY_COMPARE(page(), QStringLiteral("settings-1"));
        QTRY_VERIFY(!window_->property("observatory").toBool());
        press(Qt::Key_Escape);
        QTRY_COMPARE(page(), QStringLiteral("weather"));
        QTRY_VERIFY(window_->property("observatory").toBool());

        window_->setProperty("currentScene", QStringLiteral("indoor"));
        QTRY_COMPARE(page(), QStringLiteral("indoor"));
        QTRY_VERIFY(window_->property("observatory").toBool());
        press(Qt::Key_Return);
        QTRY_COMPARE(page(), QStringLiteral("indoor-hourly"));
        QTRY_VERIFY(!window_->property("observatory").toBool());
        press(Qt::Key_Escape);
        QTRY_COMPARE(page(), QStringLiteral("indoor"));
        QTRY_VERIFY(window_->property("observatory").toBool());

        sceneState_->raiseAlert();
        QTRY_VERIFY(window_->property("majorVisible").toBool());
        QTRY_VERIFY(!window_->property("observatory").toBool());
        sceneState_->clearAlert();
        QTRY_VERIFY(!window_->property("majorVisible").toBool());
        QTRY_VERIFY(window_->property("observatory").toBool());

        sceneState_->setNight(true);
        QTRY_VERIFY(!window_->property("observatory").toBool());
        sceneState_->setNight(false);
        QTRY_VERIFY(window_->property("observatory").toBool());
        window_->setProperty("currentScene", QStringLiteral("night"));
        QTRY_VERIFY(!window_->property("observatory").toBool());
        window_->setProperty("currentScene", QStringLiteral("theme-night-override"));
        QTRY_VERIFY(!window_->property("observatory").toBool());
    }

    void observatoryViewportFits16x10And16x9WithoutClipping() {
        window_->setProperty("paused", false);
        window_->setProperty("currentScene", QStringLiteral("clock"));
        QTRY_VERIFY(window_->property("observatory").toBool());
        auto *host = window_->findChild<QQuickItem *>(QStringLiteral("observatoryHost"));
        QVERIFY(host);
        QTRY_VERIFY(host->property("item").value<QObject *>());
        auto *pane = qobject_cast<QQuickItem *>(host->property("item").value<QObject *>());
        QVERIFY(pane);

        auto checkFit = [this, pane](int width, int height, qreal maxContentMargin) {
            window_->resize(width, height);
            QTRY_COMPARE(window_->size(), QSize(width, height));
            QTRY_COMPARE(window_->contentItem()->size(), QSizeF(width, height));
            QTRY_COMPARE(pane->size(), QSizeF(1600, 1000));
            // Only the empty outer part of the original grid may extend past the screen.
            auto contentBounds = [pane] { return pane->mapRectToScene(QRectF(72, 54, 1456, 902)); };
            QTRY_VERIFY(contentBounds().width() >= width * (1 - 2 * maxContentMargin) - 1);
            const QRectF ink = contentBounds();
            const QRectF screen = window_->contentItem()->boundingRect();
            QVERIFY(screen.contains(ink));
            QVERIFY2(ink.left() <= width * maxContentMargin + 1 &&
                     width - ink.right() <= width * maxContentMargin + 1,
                     "visible clock content leaves too much horizontal margin");
        };

        checkFit(1536, 960, 0.025); // Quieter 4C at 5/3 scale
        checkFit(2560, 1600, 0.025);
        checkFit(1600, 1000, 0.025); // 16:10
        checkFit(1600, 900, 0.07);   // 16:9
    }

    void observatoryWorldMapHasEqualBoundsAcrossHomes() {
        const QString longTitle = QStringLiteral("Synthetic storm observed over the western Pacific Ocean in December");
        const QVariantList earthEvents{
            QVariantMap{{"title", "Unlocated event"}, {"category", "floods"}},
            QVariantMap{{"title", longTitle}, {"category", "severeStorms"}, {"latitude", 15.0}, {"longitude", 145.0}}};
        sceneState_->setScenePayload("earth", {{"total", 2}, {"events", earthEvents}});
        sceneState_->setScenePayload("internet-health", {{"countries", QVariantList{}}});
        sceneState_->setScenePayload("infra-world", {{"events", QVariantList{}}});
        sceneState_->setScenePayload("astronomy", {{"sunrise", "2026-12-31T21:50:00Z"}});

        const auto mapBounds = [this] {
            const auto *map = findVisualItem(window_->contentItem(), QStringLiteral("observatoryWorldMap"));
            return map && map->isVisible() ? map->mapRectToScene(map->boundingRect()) : QRectF{};
        };
        const QStringList homes{"internet-health", "infra-world", "day-night", "earth"};
        QRectF reference;
        for (const auto &home : homes) {
            // Leave the atlas so this measurement cannot use the previous route's loaded map.
            window_->setProperty("currentScene", QStringLiteral("clock"));
            QTRY_VERIFY(mapBounds().isEmpty());
            window_->setProperty("currentScene", home);
            QTRY_VERIFY2(!mapBounds().isEmpty(), qPrintable(home));
            const auto bounds = mapBounds();
            if (reference.isEmpty())
                reference = bounds;
            else
                QCOMPARE(bounds, reference);
        }
        auto *map = findVisualItem(window_->contentItem(), QStringLiteral("observatoryWorldMap"));
        QVERIFY(map);
        auto *pane = map->parentItem();
        while (pane && pane->metaObject()->indexOfProperty("earthLocationNote") < 0)
            pane = pane->parentItem();
        QVERIFY(pane);
        const auto note = pane->property("earthLocationNote").toString();
        QVERIFY(note.contains(QStringLiteral("位置情報未取得 1 件")));
        QCOMPARE(pane->property("subtitle").toString(), note);
        QVERIFY(QMetaObject::invokeMethod(map, "pointSelected", Q_ARG(int, 1)));
        QTRY_COMPARE(pane->property("subtitle").toString(), longTitle);
        QCOMPARE(pane->property("earthLocationNote").toString(), note);
        QCOMPARE(mapBounds(), reference);
    }

    void observatoryNoticeStaysBelowClockAndDoesNotShrinkViewport() {
        window_->setProperty("paused", false);
        window_->setProperty("currentScene", QStringLiteral("clock"));
        QTRY_VERIFY(window_->property("observatory").toBool());
        auto *host = window_->findChild<QQuickItem *>(QStringLiteral("observatoryHost"));
        QVERIFY(host);
        sceneState_->setWeatherAdvisory(false);
        QTRY_VERIFY(!window_->property("noticeVisible").toBool());
        const qreal baseScale = host->property("scale").toReal();
        const QPointF baseOrigin = host->mapToScene(QPointF(0, 0));

        sceneState_->setWeatherAdvisory(true);
        QTRY_VERIFY(window_->property("banner").toString().length() > 0);
        auto *notice = window_->findChild<QQuickItem *>(QStringLiteral("observatoryNotice"));
        QVERIFY(notice);
        QTRY_VERIFY(notice->isVisible());
        QCOMPARE(host->property("scale").toReal(), baseScale);
        QCOMPARE(host->mapToScene(QPointF(0, 0)), baseOrigin);

        const QRectF viewport = window_->contentItem()->boundingRect();
        const QRectF noticeRect = notice->mapRectToScene(notice->boundingRect());
        const qreal noticeCenterY = noticeRect.center().y();
        QVERIFY(noticeCenterY >= viewport.top() + viewport.height() * 0.82);
        QVERIFY(noticeCenterY <= viewport.top() + viewport.height() * 0.95);
        QVERIFY(viewport.contains(noticeRect));

        const QPointF center = notice->mapToScene(QPointF(notice->width() / 2, notice->height() / 2));
        QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, center.toPoint());
        QTRY_COMPARE(page(), QStringLiteral("weather-alert"));
        QTRY_VERIFY(!notice->isVisible());
    }

    void humidityHistoryKeepsObservedQuarterHoursAndResetsOnSourceChanges() {
        QQmlComponent component(engine_.get(), QUrl(QStringLiteral("qrc:/pixovue/ui/HumidityHistory.qml")));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        std::unique_ptr<QObject> history(component.create());
        QVERIFY2(history != nullptr, qPrintable(component.errorString()));
        history->setProperty("connected", true);

        auto publish = [&](const QString &at, const QVariant &humidity, const QString &sensor = "sensor-a",
                           const QString &status = "ok") {
            QVariantMap payload{{"sensorId", sensor}};
            payload.insert("humidityPct", humidity);
            const QVariantMap indoor{{"status", status}, {"source", "vistink"}, {"observedAt", at},
                                     {"payload", payload}};
            history->setProperty("snapshot", QVariantMap{{"indoor", indoor}});
        };
        auto samples = [&] { return history->property("samples").toList(); };

        publish(QStringLiteral("2026-12-31T10:01:00Z"), 41);
        QCOMPARE(samples().size(), 1);
        QCOMPARE(samples().first().toMap().value("humidityPct").toInt(), 41);
        publish(QStringLiteral("2026-12-31T10:10:00Z"), 42);
        QCOMPARE(samples().size(), 1);
        QCOMPARE(samples().first().toMap().value("humidityPct").toInt(), 42);

        // A missing measurement remains a real null sample in the next UTC slot.
        QJsonObject missingPayload;
        missingPayload.insert(QStringLiteral("sensorId"), QStringLiteral("sensor-a"));
        missingPayload.insert(QStringLiteral("humidityPct"), QJsonValue(QJsonValue::Null));
        const QVariantMap missingIndoor{{"status", "ok"}, {"source", "vistink"},
            {"observedAt", "2026-12-31T10:16:00Z"}, {"payload", missingPayload.toVariantMap()}};
        history->setProperty("snapshot", QVariantMap{{"indoor", missingIndoor}});
        QCOMPARE(samples().size(), 2);
        QVERIFY(samples().last().toMap().value("humidityPct").isNull());

        history->setProperty("snapshot", QVariantMap{{"weather", QVariantMap{{"status", "ok"}}}});
        QCOMPARE(samples().size(), 2); // Scene changes can omit indoor from the snapshot.

        publish(QStringLiteral("2026-12-31T10:31:00Z"), 55, QStringLiteral("sensor-b"));
        QCOMPARE(samples().size(), 1);
        QCOMPARE(samples().first().toMap().value("humidityPct").toInt(), 55);

        const QDateTime start = QDateTime::fromString(QStringLiteral("2026-12-31T10:00:00Z"), Qt::ISODate);
        for (int index = 0; index < 26; ++index) {
            const QString at = start.addSecs(index * 15 * 60).toString(Qt::ISODate);
            publish(at, index % 100, QStringLiteral("sensor-c"));
        }
        QCOMPARE(samples().size(), 24);

        publish(QStringLiteral("2026-12-31T16:30:00Z"), 50, QStringLiteral("sensor-c"),
                QStringLiteral("authentication"));
        QVERIFY(samples().isEmpty());

        history->setProperty("connected", false);
        QVERIFY(samples().isEmpty());
    }

    void ambientGalleryControlsAndSettingsShortcut() {
        window_->setProperty("currentScene", "gallery");
        QTRY_COMPARE(page(), QStringLiteral("gallery"));
        QTRY_COMPARE(sceneState_->selectedScene(), QStringLiteral("gallery"));
        const int selected = sceneState_->selectCount();
        QTest::qWait(20);
        QCOMPARE(sceneState_->selectCount(), selected);

        auto *toggle = window_->findChild<QQuickItem *>(QStringLiteral("sceneControls"));
        QVERIFY(toggle);
        QVERIFY(toggle->isVisible());
        QVERIFY(!window_->property("controls").toBool());
        const auto point = toggle->mapToScene(QPointF(toggle->width() / 2, toggle->height() / 2)).toPoint();
        QTest::mouseClick(window_, Qt::LeftButton, {}, point);
        QTRY_VERIFY(window_->property("controls").toBool());

        press(Qt::Key_S);
        QTRY_COMPARE(page(), QStringLiteral("settings-1"));
        press(Qt::Key_Escape);
        QTRY_COMPARE(page(), QStringLiteral("gallery"));
        QTRY_VERIFY(!window_->property("controls").toBool());
    }

    void observatoryDockSupportsTouchSceneAndTargetSelection() {
        window_->setProperty("currentScene", "clock");
        QTRY_VERIFY(window_->property("observatory").toBool());
        auto *toggle = window_->findChild<QQuickItem *>(QStringLiteral("sceneControls"));
        auto *dock = window_->findChild<QQuickItem *>(QStringLiteral("observatoryDock"));
        QVERIFY(toggle);
        QVERIFY(dock);
        QVERIFY(!dock->isVisible());

        auto clickItem = [this](QQuickItem *item) {
            const auto center = item->mapToScene(QPointF(item->width() / 2, item->height() / 2));
            QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, center.toPoint());
        };
        clickItem(toggle);
        QTRY_VERIFY(window_->property("controls").toBool());
        QTRY_VERIFY(dock->isVisible());
        QVERIFY(saveDockCapture(QStringLiteral("observatory-dock.png")));

        auto *sceneButton = window_->findChild<QQuickItem *>(QStringLiteral("dock.scenes"));
        QVERIFY(sceneButton);
        clickItem(sceneButton);
        auto *indoorChoice = findVisualItem(window_->contentItem(), QStringLiteral("dock.scene.indoor"));
        QVERIFY(indoorChoice);
        QVERIFY(!findVisualItem(window_->contentItem(), QStringLiteral("dock.scene.night")));
        QTRY_COMPARE(focusName(), QStringLiteral("dock.scene.clock"));
        QVERIFY(saveDockCapture(QStringLiteral("observatory-scenes.png")));
        clickItem(indoorChoice);
        QTRY_COMPARE(page(), QStringLiteral("indoor"));
        QTRY_VERIFY(!window_->property("controls").toBool());

        // Reopen the dock and exercise every declared target through the route list.
        toggle = window_->findChild<QQuickItem *>(QStringLiteral("sceneControls"));
        clickItem(toggle);
        QTRY_VERIFY(window_->property("controls").toBool());
        auto *targetsButton = window_->findChild<QQuickItem *>(QStringLiteral("dock.targets"));
        QVERIFY(targetsButton);
        clickItem(targetsButton);
        auto *hourly = findVisualItem(window_->contentItem(), QStringLiteral("dock.route.indoor-hourly"));
        QVERIFY(hourly);
        QTRY_VERIFY(hourly->isVisible());
        QTRY_VERIFY(focusName().startsWith(QStringLiteral("dock.route.")));
        QVERIFY(saveDockCapture(QStringLiteral("observatory-route-targets.png")));
        clickItem(hourly);
        QTRY_COMPARE(page(), QStringLiteral("indoor-hourly"));
        QTRY_VERIFY(!window_->property("controls").toBool());
    }

    void observatoryDockDismissesOnBackgroundClickAndYieldsToAlerts() {
        window_->setProperty("currentScene", "clock");
        QTRY_VERIFY(window_->property("observatory").toBool());
        auto *toggle = window_->findChild<QQuickItem *>(QStringLiteral("sceneControls"));
        auto *dock = window_->findChild<QQuickItem *>(QStringLiteral("observatoryDock"));
        QVERIFY(toggle);
        QVERIFY(dock);
        const auto toggleCenter = toggle->mapToScene(QPointF(toggle->width() / 2, toggle->height() / 2));
        QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, toggleCenter.toPoint());
        QTRY_VERIFY(dock->isVisible());

        QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, QPoint(640, 180));
        QTRY_VERIFY(!window_->property("controls").toBool());
        QTRY_VERIFY(!dock->isVisible());

        QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, toggleCenter.toPoint());
        QTRY_VERIFY(window_->property("controls").toBool());
        QTRY_VERIFY(dock->isVisible());
        sceneState_->raiseAlert();
        QTRY_VERIFY(window_->property("majorVisible").toBool());
        QTRY_VERIFY(!window_->property("controls").toBool());
        QTRY_VERIFY(!dock->isVisible());
    }

    void galleryFavoriteDoesNotToggleDetail() {
        sceneState_->setGalleryAvailable(true);
        window_->setProperty("currentScene", "gallery");
        QTRY_COMPARE(sceneState_->selectedScene(), QStringLiteral("gallery"));
        press(Qt::Key_Down);
        auto *button = window_->findChild<QQuickItem *>(QStringLiteral("galleryFavorite"));
        QVERIFY(button);
        QTRY_VERIFY(button->isVisible() && button->width() > 0);
        QTest::qWait(35);
        const auto center = button->mapToScene(QPointF(button->width()/2, button->height()/2));
        QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, center.toPoint());
        const auto id = QString(64, QLatin1Char('a'));
        const QStringList expected{"viewed:" + id, "favorite:" + id};
        QTRY_COMPARE(sceneState_->libraryActions(), expected);
        QVERIFY(!window_->property("detailPage").toBool());
        QCOMPARE(page(), QStringLiteral("gallery"));
    }

    void galleryDetailYieldsToAlertAndReturns() {
        sceneState_->setGalleryAvailable(true);
        window_->setProperty("currentScene", "gallery");
        QTRY_COMPARE(page(), QStringLiteral("gallery"));
        QTRY_COMPARE(sceneState_->selectedScene(), QStringLiteral("gallery"));
        press(Qt::Key_Return);
        QTRY_VERIFY(window_->property("detailPage").toBool());

        auto *toggle = window_->findChild<QQuickItem *>(QStringLiteral("sceneControls"));
        QVERIFY(toggle);
        QTRY_VERIFY(toggle->isVisible());
        QVERIFY(!window_->property("controls").toBool());
        press(Qt::Key_Down);
        QTRY_VERIFY(window_->property("controls").toBool());
        press(Qt::Key_Escape);
        QTRY_VERIFY(!window_->property("controls").toBool());
        QVERIFY(window_->property("detailPage").toBool());
        sceneState_->raiseAlert();
        QTRY_VERIFY(window_->property("majorVisible").toBool());
        QVERIFY(!toggle->isVisible());
        press(Qt::Key_S);
        QCOMPARE(page(), QStringLiteral("gallery"));

        sceneState_->clearAlert();
        QTRY_VERIFY(!window_->property("majorVisible").toBool());
        press(Qt::Key_Escape);
        QTRY_VERIFY(!window_->property("detailPage").toBool());
    }

    void alertInterruptsConfirmationPage_data() {
        QTest::addColumn<QString>("route");
        QTest::addColumn<QString>("cancel");
        QTest::newRow("reset") << QStringLiteral("settings-reset") << QStringLiteral("settings.resetPrompt.cancel");
        QTest::newRow("discard") << QStringLiteral("settings-discard") << QStringLiteral("settings.discardPrompt.cancel");
    }

    void alertInterruptsConfirmationPage() {
        QFETCH(QString, route);
        QFETCH(QString, cancel);
        window_->setProperty("currentScene", route);
        QTRY_COMPARE(focusName(), cancel);
        sceneState_->raiseAlert();
        QTRY_VERIFY(window_->property("majorVisible").toBool());
        QTRY_VERIFY(focusName() != cancel);
        sceneState_->clearAlert();
        QTRY_VERIFY(!window_->property("majorVisible").toBool());
        QTRY_COMPARE(focusName(), cancel);
        QCOMPARE(page(), route);
        QVERIFY(sceneState_->updates().isEmpty());
    }

    void alertInterruptsPendingSettingsEdit() {
        press(Qt::Key_S);
        moveDown(7);
        press(Qt::Key_Return);
        QTRY_COMPARE(focusName(), QStringLiteral("setting.chimeEnabled"));
        press(Qt::Key_Return);
        press(Qt::Key_Down);
        QTRY_COMPARE(focusName(), QStringLiteral("setting.chimeVolume"));
        press(Qt::Key_Return);
        press(Qt::Key_Up);
        sceneState_->raiseAlert();
        QTRY_VERIFY(window_->property("majorVisible").toBool());
        press(Qt::Key_S);
        press(Qt::Key_Right);
        press(Qt::Key_Return); // No alert action has been focused.
        QVERIFY(window_->property("majorVisible").toBool());
        QCOMPARE(page(), QStringLiteral("settings-3"));
        QVERIFY(sceneState_->updates().isEmpty());
        press(Qt::Key_Escape); // AlertPane's explicit close shortcut.
        QTRY_VERIFY(!window_->property("majorVisible").toBool());
        sceneState_->clearAlert();
        QTRY_COMPARE(focusName(), QStringLiteral("settingsNavigation.settings-3"));
        press(Qt::Key_Escape);
        QTRY_COMPARE(focusName(), QStringLiteral("settings.discardPrompt.cancel"));
        QVERIFY(sceneState_->updates().isEmpty());
    }

    void pauseSurvivesBrowsing() {
        window_->setProperty("paused", false);
        press(Qt::Key_Space);
        QVERIFY(window_->property("paused").toBool());
        press(Qt::Key_Down);
        QTRY_VERIFY(window_->property("controls").toBool());
        press(Qt::Key_Escape);
        QTRY_VERIFY(!window_->property("controls").toBool());
        QVERIFY(window_->property("paused").toBool());
        press(Qt::Key_Space);
        QVERIFY(!window_->property("paused").toBool());
    }

    void dashboardActions() {
        press(Qt::Key_Return);
        QTRY_COMPARE(page(), QStringLiteral("weather"));
        press(Qt::Key_Enter);
        QTRY_COMPARE(page(), QStringLiteral("forecast"));
        press(Qt::Key_Escape);
        QTRY_COMPARE(page(), QStringLiteral("weather"));
        window_->setProperty("currentScene", "traffic");
        QTRY_COMPARE(sceneState_->selectedScene(), QStringLiteral("traffic"));
        QTest::mouseClick(window_, Qt::LeftButton, {}, QPoint(610, 350));
        QTRY_COMPARE(page(), QStringLiteral("traffic-detail"));
        press(Qt::Key_Escape);
        QTRY_COMPARE(page(), QStringLiteral("traffic"));
        press(Qt::Key_Return);
        QTRY_COMPARE(page(), QStringLiteral("traffic-detail"));
        press(Qt::Key_Escape);
        QTRY_COMPARE(page(), QStringLiteral("traffic"));
        press(Qt::Key_Down);
        QTRY_COMPARE(focusName(), QStringLiteral("detailAction"));
        press(Qt::Key_Down);
        QTRY_COMPARE(focusName(), QStringLiteral("settingsAction"));
        press(Qt::Key_Return);
        QTRY_COMPARE(page(), QStringLiteral("settings-1"));
        press(Qt::Key_Escape);
        QTRY_COMPARE(page(), QStringLiteral("traffic"));
        press(Qt::Key_Tab);
        QTRY_COMPARE(focusName(), QStringLiteral("detailAction"));
        press(Qt::Key_Return);
        QTRY_COMPARE(page(), QStringLiteral("traffic-detail"));
    }

    void dashboardDetailRoutes() {
        const QList<QPair<QString, QString>> routes{
            {"journey", "journey-map-detail"}, {"indoor", "indoor-hourly"}, {"news", "news-long"},
            {"infra", "infra-services-detail"}, {"air-quality", "air-quality-detail-1"},
            {"outdoor-conditions", "outdoor-conditions-detail-1"}, {"space-weather", "space-weather-detail"}
        };
        for (const auto &[dashboard, detail] : routes) {
            window_->setProperty("currentScene", dashboard);
            press(Qt::Key_Return);
            QTRY_COMPARE(page(), detail);
            press(Qt::Key_Escape);
            QTRY_COMPARE(page(), dashboard);
        }
        window_->setProperty("currentScene", "astronomy");
        press(Qt::Key_Return);
        QCOMPARE(page(), QStringLiteral("astronomy"));
    }

    void separateEventsKeepTheirOwnTargetAndMuteState() {
        sceneState_->setTrainingEvents();
        window_->setProperty("currentScene", "earthquake-warning");
        auto *pane = window_->findChild<QQuickItem *>(QStringLiteral("alertPane"));
        QVERIFY(pane);
        QTRY_VERIFY(pane->isVisible());
        QTRY_COMPARE(pane->property("target").toString(), QStringLiteral("未確認"));
        QVERIFY(pane->property("silent").toBool());
        QVERIFY(!pane->property("forecast").toBool());
        QVERIFY(QMetaObject::invokeMethod(pane, "nextEvent"));
        QTRY_COMPARE(pane->property("target").toString(), QStringLiteral("対象外"));
        QVERIFY(!pane->property("silent").toBool());
        QVERIFY(pane->property("forecast").toBool());
        QVERIFY(QMetaObject::invokeMethod(pane, "nextEvent"));
        QTRY_VERIFY(pane->property("silent").toBool());
        QVERIFY(QMetaObject::invokeMethod(pane, "nextEvent"));
        QTRY_VERIFY(pane->property("forecast").toBool());
        sceneState_->setTrainingEvents(2); // Same ID and timestamp, updated revision.
        QTRY_VERIFY(pane->property("silent").toBool());
        QVERIFY(!pane->property("forecast").toBool());
    }

    void forecastNoticeUsesItsCategoryWithoutActiveAlert() {
        sceneState_->setForecastNotice();
        QTRY_COMPARE(window_->property("bannerTarget").toString(), QStringLiteral("eew-forecast"));
        auto *notice = window_->findChild<QQuickItem *>(QStringLiteral("observatoryNotice"));
        QVERIFY(notice);
        QTRY_VERIFY(notice->isVisible());
        const auto center = notice->mapToScene(QPointF(notice->width()/2, notice->height()/2));
        QTest::mouseClick(window_, Qt::LeftButton, {}, center.toPoint());
        QTRY_COMPARE(page(), QStringLiteral("eew-forecast"));
    }

    void alertActionsRequireExplicitFocus() {
        window_->setProperty("currentScene", "quake");
        press(Qt::Key_Return);
        QCOMPARE(page(), QStringLiteral("quake"));
        press(Qt::Key_Down);
        QTRY_COMPARE(window_->activeFocusItem()->property("text").toString(), QStringLiteral("履歴"));
        press(Qt::Key_Return);
        QTRY_COMPARE(page(), QStringLiteral("quake-history"));
    }

    void idleCursorReappearsWithoutSwallowingInput() {
        QVERIFY(!QGuiApplication::overrideCursor());
        {
            IdleCursor cursor(window_, 100);
            QTRY_VERIFY(QGuiApplication::overrideCursor());
            QCOMPARE(QGuiApplication::overrideCursor()->shape(), Qt::BlankCursor);
            QTest::mouseMove(window_, QPoint(340, 240));
            QVERIFY(!QGuiApplication::overrideCursor());
            QTRY_VERIFY(QGuiApplication::overrideCursor());
            press(Qt::Key_Return);
            QVERIFY(!QGuiApplication::overrideCursor());
            QTRY_COMPARE(page(), QStringLiteral("weather"));
            QTRY_VERIFY(QGuiApplication::overrideCursor());
            QTest::mouseClick(window_, Qt::LeftButton, {}, QPoint(630, 335));
            QVERIFY(!QGuiApplication::overrideCursor());
            QTRY_COMPARE(page(), QStringLiteral("forecast"));
            QTRY_VERIFY(QGuiApplication::overrideCursor());
        }
        QVERIFY(!QGuiApplication::overrideCursor());
    }

    void scrollEditAndSaveRotation() {
        press(Qt::Key_S);
        QTRY_COMPARE(page(), QStringLiteral("settings-1"));
        QTRY_COMPARE(focusName(), QStringLiteral("settingsNavigation.settings-1"));

        press(Qt::Key_Down);
        press(Qt::Key_Return);
        QTRY_COMPARE(page(), QStringLiteral("settings-0"));
        QTRY_COMPARE(focusName(), QStringLiteral("rotationList"));
        auto *list = window_->findChild<QQuickItem *>(QStringLiteral("rotationList"));
        QVERIFY(list);
        QCOMPARE(list->property("count").toInt(), 24);
        QVERIFY(!window_->findChild<QQuickItem *>(QStringLiteral("rotation.enabled.night")));
        const auto before = list->property("contentY").toReal();
        moveDown(23);
        QTRY_VERIFY(list->property("contentY").toReal() > before);
        QCOMPARE(list->property("currentIndex").toInt(), 23);

        press(Qt::Key_Return);
        QTRY_COMPARE(focusName(), QStringLiteral("rotation.enabled.my-infra"));
        press(Qt::Key_Right);
        QTRY_COMPARE(focusName(), QStringLiteral("rotation.seconds.my-infra"));
        auto *seconds = window_->activeFocusItem();
        press(Qt::Key_Return);
        press(Qt::Key_Up);
        QCOMPARE(seconds->property("value").toInt(), 35);
        press(Qt::Key_Escape);
        QCOMPARE(seconds->property("value").toInt(), 30);

        press(Qt::Key_Return);
        press(Qt::Key_Up);
        press(Qt::Key_Return);
        QTRY_COMPARE(focusName(), QStringLiteral("rotation.seconds.my-infra"));
        press(Qt::Key_Right);
        QTRY_COMPARE(focusName(), QStringLiteral("rotation.up.my-infra"));
        press(Qt::Key_Return);
        QTRY_COMPARE(list->property("currentIndex").toInt(), 22);
        QTRY_COMPARE(focusName(), QStringLiteral("rotation.up.my-infra"));
        QVERIFY(sceneState_->updates().isEmpty());

        press(Qt::Key_Escape);
        QTRY_COMPARE(focusName(), QStringLiteral("rotationList"));
        press(Qt::Key_Right);
        press(Qt::Key_Right);
        QTRY_COMPARE(focusName(), QStringLiteral("settings.save"));
        press(Qt::Key_Return);
        QTRY_COMPARE(sceneState_->settingsResult(), QStringLiteral("saved"));
        const auto rotation = sceneState_->updates().constLast().value("rotation").toList();
        QCOMPARE(rotation.size(), 25);
        QCOMPARE(rotation.at(10).toMap().value("sceneId").toString(), QStringLiteral("night"));
        QVERIFY(rotation.at(10).toMap().value("enabled").toBool());
        QCOMPARE(rotation.at(23).toMap().value("sceneId").toString(), QStringLiteral("my-infra"));
        QCOMPARE(rotation.at(23).toMap().value("seconds").toInt(), 35);
        QCOMPARE(rotation.at(24).toMap().value("sceneId").toString(), QStringLiteral("gallery"));

        press(Qt::Key_Escape);
        QTRY_COMPARE(focusName(), QStringLiteral("settingsNavigation.settings-0"));
        press(Qt::Key_Escape);
        QTRY_COMPARE(page(), QStringLiteral("clock"));
    }

    void generalChangesRequireSaveAndCanBeDiscarded() {
        press(Qt::Key_S);
        moveDown(7);
        press(Qt::Key_Return);
        QTRY_COMPARE(page(), QStringLiteral("settings-3"));
        QTRY_COMPARE(focusName(), QStringLiteral("setting.chimeEnabled"));
        press(Qt::Key_Return);
        press(Qt::Key_Down);
        QTRY_COMPARE(focusName(), QStringLiteral("setting.chimeVolume"));
        press(Qt::Key_Return);
        press(Qt::Key_Up);
        press(Qt::Key_Return);
        press(Qt::Key_Down);
        QTRY_COMPARE(focusName(), QStringLiteral("setting.chimeStart"));
        press(Qt::Key_Return);
        for (const auto key : {Qt::Key_0, Qt::Key_7, Qt::Key_Colon, Qt::Key_1, Qt::Key_5})
            press(key);
        press(Qt::Key_Return);
        QCOMPARE(window_->activeFocusItem()->property("text").toString(), QStringLiteral("07:15"));
        QVERIFY(sceneState_->updates().isEmpty());

        moveDown(6);
        QTRY_COMPARE(focusName(), QStringLiteral("settings.save"));
        press(Qt::Key_Return);
        QTRY_COMPARE(sceneState_->settingsResult(), QStringLiteral("saved"));
        QCOMPARE(sceneState_->updates().constLast(), (QVariantMap{{"chimeEnabled", false},
            {"chimeVolume", 26}, {"chimeStart", "07:15"}}));

        press(Qt::Key_Escape);
        QTRY_COMPARE(focusName(), QStringLiteral("settingsNavigation.settings-3"));
        press(Qt::Key_Return);
        QTRY_COMPARE(focusName(), QStringLiteral("setting.chimeEnabled"));
        press(Qt::Key_Return);
        press(Qt::Key_Escape);
        press(Qt::Key_Escape);
        QTRY_COMPARE(focusName(), QStringLiteral("settings.discardPrompt.cancel"));
        press(Qt::Key_Return);
        QTRY_COMPARE(page(), QStringLiteral("settings-3"));
        QTRY_COMPARE(focusName(), QStringLiteral("settingsNavigation.settings-3"));
        press(Qt::Key_Escape);
        QTRY_COMPARE(focusName(), QStringLiteral("settings.discardPrompt.cancel"));
        press(Qt::Key_Right);
        QTRY_COMPARE(focusName(), QStringLiteral("settings.discardPrompt.confirm"));
        press(Qt::Key_Escape);
        QTRY_COMPARE(focusName(), QStringLiteral("settingsNavigation.settings-3"));
        press(Qt::Key_Escape);
        QTRY_COMPARE(focusName(), QStringLiteral("settings.discardPrompt.cancel"));
        press(Qt::Key_Right);
        QTRY_COMPARE(focusName(), QStringLiteral("settings.discardPrompt.confirm"));
        press(Qt::Key_Return);
        QTRY_COMPARE(page(), QStringLiteral("clock"));
        QCOMPARE(sceneState_->updates().size(), 1);
    }

    void savingThemePreservesUnsavedGeneralChanges() {
        press(Qt::Key_S);
        moveDown(7);
        press(Qt::Key_Return);
        QTRY_COMPARE(focusName(), QStringLiteral("setting.chimeEnabled"));
        press(Qt::Key_Return);
        moveDown(8);
        QTRY_COMPARE(focusName(), QStringLiteral("settings.save"));
        press(Qt::Key_Return);
        QTRY_COMPARE(sceneState_->settingsResult(), QStringLiteral("saved"));

        press(Qt::Key_Escape);
        press(Qt::Key_Return);
        QTRY_COMPARE(focusName(), QStringLiteral("setting.chimeEnabled"));
        press(Qt::Key_Return);
        press(Qt::Key_Escape);
        for (int i = 0; i < 7; ++i) press(Qt::Key_Up);
        press(Qt::Key_Return);
        QTRY_COMPARE(focusName(), QStringLiteral("theme.mode.dark"));
        press(Qt::Key_Down);
        press(Qt::Key_Return);
        moveDown(2);
        QTRY_COMPARE(focusName(), QStringLiteral("theme.save"));
        press(Qt::Key_Return);
        QTRY_COMPARE(sceneState_->updates().size(), 2);
        QTRY_COMPARE(sceneState_->settingsResult(), QStringLiteral("saved"));
        QCOMPARE(sceneState_->updates().constLast(), (QVariantMap{{"themeMode", "light"}}));

        press(Qt::Key_Escape);
        moveDown(7);
        press(Qt::Key_Return);
        QTRY_COMPARE(focusName(), QStringLiteral("setting.chimeEnabled"));
        QVERIFY(window_->activeFocusItem()->property("checked").toBool());
        moveDown(8);
        QTRY_COMPARE(focusName(), QStringLiteral("settings.save"));
    }

    void selectsGalleryChoicesAndRevealsFocusedFields() {
        press(Qt::Key_S);
        moveDown(16);
        QTRY_COMPARE(focusName(), QStringLiteral("settingsNavigation.settings-13"));
        press(Qt::Key_Return);
        QTRY_COMPARE(focusName(), QStringLiteral("setting.galleryTheme"));
        auto *choice = window_->activeFocusItem();
        press(Qt::Key_Return);
        press(Qt::Key_Down);
        press(Qt::Key_Escape);
        QTRY_COMPARE(focusName(), QStringLiteral("setting.galleryTheme"));
        QCOMPARE(choice->property("currentIndex").toInt(), 0);
        press(Qt::Key_Return);
        press(Qt::Key_Down);
        press(Qt::Key_Return);
        QTRY_COMPARE(choice->property("currentIndex").toInt(), 1);

        moveDown(15);
        QTRY_COMPARE(focusName(), QStringLiteral("setting.galleryProviders.7"));
        auto *provider = window_->activeFocusItem();
        auto *scroll = window_->findChild<QQuickItem *>(QStringLiteral("settings.general.scroll"));
        QVERIFY(scroll);
        QTRY_VERIFY(provider->mapToItem(scroll, {0, provider->height()}).y() <= scroll->height());
    }

    void navigatesThemeAndConfirmsResetDeliberately() {
        press(Qt::Key_S);
        press(Qt::Key_Return);
        QTRY_COMPARE(focusName(), QStringLiteral("theme.mode.dark"));
        press(Qt::Key_Down);
        press(Qt::Key_Return);
        QCOMPARE(theme_->mode(), QStringLiteral("light"));
        press(Qt::Key_Down);
        press(Qt::Key_Return);
        QCOMPARE(theme_->mode(), QStringLiteral("auto"));
        press(Qt::Key_Down);
        QTRY_COMPARE(focusName(), QStringLiteral("theme.method"));
        press(Qt::Key_Return);
        press(Qt::Key_Down);
        press(Qt::Key_Return);
        QTRY_COMPARE(theme_->method(), QStringLiteral("schedule"));
        moveDown(3);
        QTRY_COMPARE(focusName(), QStringLiteral("theme.save"));
        press(Qt::Key_Return);
        QTRY_COMPARE(sceneState_->settingsResult(), QStringLiteral("saved"));
        QCOMPARE(sceneState_->updates().constLast(), (QVariantMap{{"themeMode", "auto"}}));
        QTRY_COMPARE(focusName(), QStringLiteral("theme.cancel"));
        press(Qt::Key_Down);
        QTRY_COMPARE(focusName(), QStringLiteral("setting.nightEnabled"));
        press(Qt::Key_Down);
        QTRY_COMPARE(focusName(), QStringLiteral("settings.reset"));
        press(Qt::Key_Return);
        QTRY_COMPARE(focusName(), QStringLiteral("settings.resetPrompt.cancel"));
        QKeyEvent singleHold(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, {}, true);
        QCoreApplication::sendEvent(window_, &singleHold);
        QCOMPARE(sceneState_->updates().size(), 1);
        press(Qt::Key_Escape);
        QTRY_COMPARE(focusName(), QStringLiteral("settings.reset"));
        press(Qt::Key_Return);
        press(Qt::Key_Right);
        QTRY_COMPARE(focusName(), QStringLiteral("settings.resetPrompt.confirm"));
        QKeyEvent holdOnConfirm(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, {}, true);
        QCoreApplication::sendEvent(window_, &holdOnConfirm);
        QCOMPARE(sceneState_->updates().size(), 1);
        QCOMPARE(focusName(), QStringLiteral("settings.resetPrompt.confirm"));
        press(Qt::Key_Return);
        QTRY_COMPARE(sceneState_->updates().size(), 2);
        QCOMPARE(sceneState_->updates().constLast(), (QVariantMap{{"reset", true}}));
    }

    void cancelsDirectSettingsConfirmation_data() {
        QTest::addColumn<QString>("route");
        QTest::addColumn<QString>("cancelControl");
        QTest::addColumn<bool>("escape");
        QTest::addColumn<bool>("interrupt");
        const auto reset = QStringLiteral("settings-reset");
        const auto resetCancel = QStringLiteral("settings.resetPrompt.cancel");
        const auto discard = QStringLiteral("settings-discard");
        const auto discardCancel = QStringLiteral("settings.discardPrompt.cancel");
        QTest::newRow("reset-cancel") << reset << resetCancel << false << false;
        QTest::newRow("reset-escape") << reset << resetCancel << true << false;
        QTest::newRow("discard-cancel") << discard << discardCancel << false << false;
        QTest::newRow("discard-escape") << discard << discardCancel << true << false;
        QTest::newRow("reset-interrupted") << reset << resetCancel << false << true;
        QTest::newRow("discard-interrupted") << discard << discardCancel << false << true;
    }

    void cancelsDirectSettingsConfirmation() {
        QFETCH(QString, route);
        QFETCH(QString, cancelControl);
        QFETCH(bool, escape);
        QFETCH(bool, interrupt);

        window_->setProperty("currentScene", route);
        QTRY_COMPARE(focusName(), cancelControl);
        if (interrupt) {
            press(Qt::Key_Right);
            QTRY_COMPARE(focusName(), cancelControl.chopped(6) + QStringLiteral("confirm"));
            sceneState_->raiseAlert();
            QTRY_VERIFY(window_->property("majorVisible").toBool());
            press(Qt::Key_Escape);
            QTRY_VERIFY(!window_->property("majorVisible").toBool());
            QCOMPARE(page(), route);
            sceneState_->clearAlert();
            QTRY_COMPARE(focusName(), cancelControl);
        }
        press(escape ? Qt::Key_Escape : Qt::Key_Return);
        QTRY_COMPARE(page(), QStringLiteral("settings-12"));
        QTRY_COMPARE(focusName(), QStringLiteral("settingsNavigation.settings-12"));
        QVERIFY(sceneState_->updates().isEmpty());

        press(Qt::Key_Escape);
        QTRY_COMPARE(page(), QStringLiteral("clock"));
    }

    void operationConfirmationStartsOnCancel() {
        press(Qt::Key_S);
        moveDown(26);
        QTRY_COMPARE(focusName(), QStringLiteral("settingsNavigation.linux-maintenance"));
        press(Qt::Key_Return);
        QTRY_COMPARE(page(), QStringLiteral("linux-maintenance"));
        QTRY_COMPARE(focusName(), QStringLiteral("operations.facts"));
        press(Qt::Key_Right);
        QTRY_COMPARE(focusName(), QStringLiteral("operations.link.linux-export"));
        press(Qt::Key_Return);
        QTRY_COMPARE(page(), QStringLiteral("linux-export"));
        press(Qt::Key_Escape);
        QTRY_COMPARE(page(), QStringLiteral("linux-maintenance"));
        QTRY_COMPARE(focusName(), QStringLiteral("operations.link.linux-export"));
        press(Qt::Key_Right);
        press(Qt::Key_Right);
        QTRY_COMPARE(focusName(), QStringLiteral("operations.command"));
        press(Qt::Key_Return);
        QTRY_COMPARE(focusName(), QStringLiteral("operations.confirmation.cancel"));
        press(Qt::Key_Return);
        QTRY_COMPARE(focusName(), QStringLiteral("operations.command"));
        QVERIFY(operations_->result().isEmpty());

        press(Qt::Key_Return);
        QTRY_COMPARE(focusName(), QStringLiteral("operations.confirmation.cancel"));
        auto *cancel = window_->activeFocusItem();
        sceneState_->raiseAlert();
        QTRY_VERIFY(!cancel->isVisible());
        QVERIFY(operations_->result().isEmpty());
    }

private:
    bool saveDockCapture(const QString &name) const {
        const auto directory = qEnvironmentVariable("PIXOVUE_TEST_CAPTURE_DIR");
        if (directory.isEmpty()) return true;
        QDir output(directory);
        if (!output.mkpath(QStringLiteral("."))) return false;
        QCoreApplication::processEvents();
        QTest::qWait(25);
        auto frame = window_->grabWindow();
        if (frame.isNull()) {
            auto *dock = findVisualItem(window_->contentItem(), QStringLiteral("observatoryDock"));
            if (dock) {
                const auto pending = dock->grabToImage();
                QElapsedTimer timeout;
                timeout.start();
                while (pending && pending->image().isNull() && timeout.elapsed() < 2000) {
                    QCoreApplication::processEvents();
                    QTest::qWait(10);
                }
                if (pending) frame = pending->image();
            }
        }
        if (frame.isNull()) {
            qWarning("Qt Quick screenshot unavailable on the current offscreen platform; capture skipped");
            return true;
        }
        return frame.save(output.filePath(name));
    }
    QQuickItem *findVisualItem(QQuickItem *root, const QString &objectName) const {
        if (!root) return nullptr;
        if (root->objectName() == objectName) return root;
        for (auto *child : root->childItems()) {
            if (auto *match = findVisualItem(child, objectName)) return match;
        }
        return nullptr;
    }
    void press(Qt::Key key) { QTest::keyClick(window_, key); }
    void moveDown(int count) {
        for (int i = 0; i < count; ++i) press(Qt::Key_Down);
    }
    QString focusName() const {
        for (auto *item = window_->activeFocusItem(); item; item = item->parentItem()) {
            if (!item->objectName().isEmpty()) return item->objectName();
        }
        return {};
    }
    QString page() const { return window_->property("currentScene").toString(); }

    std::unique_ptr<ThemeController> theme_;
    std::unique_ptr<SmartRotation> smartRotation_;
    std::unique_ptr<Operations> operations_;
    std::unique_ptr<KeyboardSceneState> sceneState_;
    std::unique_ptr<QQmlApplicationEngine> engine_;
    QQuickWindow *window_ = nullptr;
};

int main(int argc, char **argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_QUICK_BACKEND", "software");
    QGuiApplication app(argc, argv);
    QQuickStyle::setStyle(QStringLiteral("Basic"));
    // Initialize Qt's system font database before fontconfig sees application fonts.
    (void)QFontDatabase::families();
    QFontDatabase::addApplicationFont(QStringLiteral(":/pixovue/fonts/Manrope_400Regular.ttf"));
    QFontDatabase::addApplicationFont(QStringLiteral(":/pixovue/fonts/Manrope_700Bold.ttf"));
    SettingsKeyboardTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "SettingsKeyboardTest.moc"
