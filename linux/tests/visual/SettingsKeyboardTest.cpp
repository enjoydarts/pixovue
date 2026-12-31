#include "Operations.hpp"
#include "SmartRotation.hpp"
#include "ThemeController.hpp"

#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QKeyEvent>
#include <QTest>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include <memory>

class KeyboardSceneState final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap snapshot READ snapshot NOTIFY snapshotChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY snapshotChanged)
    Q_PROPERTY(bool night READ night NOTIFY snapshotChanged)
    Q_PROPERTY(bool majorAlert READ majorAlert NOTIFY snapshotChanged)
    Q_PROPERTY(QString time READ time CONSTANT)
    Q_PROPERTY(QString date READ date CONSTANT)
    Q_PROPERTY(QString utc READ utc CONSTANT)
    Q_PROPERTY(QString zone READ zone CONSTANT)
    Q_PROPERTY(bool synchronized READ synchronized CONSTANT)
    Q_PROPERTY(bool galleryUsable READ galleryUsable CONSTANT)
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
    bool night() const { return false; }
    bool majorAlert() const { return majorAlert_; }
    void raiseAlert() {
        majorAlert_ = true;
        emit snapshotChanged();
    }
    QString time() const { return QStringLiteral("09:00"); }
    QString date() const { return QStringLiteral("2026年12月31日"); }
    QString utc() const { return QStringLiteral("00:00"); }
    QString zone() const { return QStringLiteral("JST"); }
    bool synchronized() const { return true; }
    bool galleryUsable() const { return false; }
    QString settingsResult() const { return settingsResult_; }
    QVariantMap galleryLibrary() const { return {}; }

    Q_INVOKABLE QString localLabel(const QString &value) const {
        Q_UNUSED(value)
        return QStringLiteral("09:00");
    }
    const QString &selectedScene() const { return selectedScene_; }
    const QList<QVariantMap> &updates() const { return updates_; }

    Q_INVOKABLE void select(const QString &scene) { selectedScene_ = scene; }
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
    Q_INVOKABLE void updateGalleryLibrary(const QString &, const QString &) {}

signals:
    void snapshotChanged();
    void settingsResultChanged();

private:
    QVariantMap snapshot_;
    QList<QVariantMap> updates_;
    QString selectedScene_;
    QString settingsResult_;
    bool majorAlert_ = false;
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
            window_->setProperty("currentScene", page);
            QTRY_COMPARE(sceneState_->selectedScene(), feed);
        }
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
        const auto before = list->property("contentY").toReal();
        moveDown(24);
        QTRY_VERIFY(list->property("contentY").toReal() > before);
        QCOMPARE(list->property("currentIndex").toInt(), 24);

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
        QTRY_COMPARE(list->property("currentIndex").toInt(), 23);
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
        moveDown(5);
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
        moveDown(3);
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

    void operationConfirmationStartsOnCancel() {
        press(Qt::Key_S);
        moveDown(15);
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
    SettingsKeyboardTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "SettingsKeyboardTest.moc"
