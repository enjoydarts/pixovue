#include "core/service.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QtTest>

class WeatherFixtureTest final : public QObject {
    Q_OBJECT
private:
    QJsonObject loadFixture(const QString &name) const {
        QFile file(QStringLiteral(PIXOVUE_HOME_FIXTURE_DIR "/%1").arg(name));
        if (!file.open(QIODevice::ReadOnly)) return {};
        QJsonParseError error{};
        const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
        return error.error == QJsonParseError::NoError && document.isObject()
            ? document.object() : QJsonObject{};
    }

private slots:
    void v2PreservesZeroAndForecastValues() {
        pixovue::core::Service service(QStringLiteral("unused-socket"),
                                       QStringLiteral(":memory:"), true);
        QString error;
        QVERIFY2(service.ingestWeather(loadFixture(QStringLiteral("weather-v2.json")), &error),
                 qPrintable(error));
        const QJsonObject weather = service.snapshotState().value(QStringLiteral("weather")).toObject();
        QCOMPARE(weather.value(QStringLiteral("status")).toString(), QStringLiteral("ok"));
        const QJsonObject source = weather.value(QStringLiteral("source")).toObject();
        QCOMPARE(source.value(QStringLiteral("observedAt")).toString(), QStringLiteral("2026-12-20T04:30:00Z"));
        QCOMPARE(source.value(QStringLiteral("fetchedAt")).toString(), QStringLiteral("2026-12-20T04:41:00Z"));
        QCOMPARE(source.value(QStringLiteral("expiresAt")).toString(), QStringLiteral("2026-12-20T05:11:00Z"));

        const QJsonObject current = weather.value(QStringLiteral("current")).toObject();
        QCOMPARE(current.value(QStringLiteral("temperatureC")).toInt(), 14);
        QCOMPARE(current.value(QStringLiteral("weatherCode")).toInt(), 0);
        QCOMPARE(current.value(QStringLiteral("condition")).toString(), QStringLiteral("clear"));
        const QJsonArray forecast = weather.value(QStringLiteral("forecast")).toArray();
        QCOMPARE(forecast.size(), 12);
        QCOMPARE(forecast.at(6).toObject().value(QStringLiteral("time")).toString(),
                 QStringLiteral("2026-12-20T20:00"));
        QCOMPARE(forecast.at(6).toObject().value(QStringLiteral("rainChancePercent")).toInt(), 80);
        QCOMPARE(forecast.at(6).toObject().value(QStringLiteral("conditionCode")).toInt(), 61);
    }

    void v1KeepsNullDistinctFromZero() {
        pixovue::core::Service service(QStringLiteral("unused-socket"),
                                       QStringLiteral(":memory:"), true);
        QString error;
        QVERIFY2(service.ingestWeather(loadFixture(QStringLiteral("weather-v1.json")), &error),
                 qPrintable(error));
        const QJsonObject current = service.snapshotState().value(QStringLiteral("weather"))
                                        .toObject().value(QStringLiteral("current")).toObject();
        QVERIFY(current.value(QStringLiteral("weatherCode")).isDouble());
        QCOMPARE(current.value(QStringLiteral("weatherCode")).toInt(), 0);
        QVERIFY(current.value(QStringLiteral("temperatureC")).isDouble());
    }

    void unavailableWeatherDoesNotInventValues() {
        pixovue::core::Service service(QStringLiteral("unused-socket"),
                                       QStringLiteral(":memory:"), true);
        const QJsonObject envelope{{QStringLiteral("status"), QStringLiteral("unavailable")},
                                   {QStringLiteral("payload"), QJsonValue(QJsonValue::Null)}};
        QString error;
        QVERIFY2(service.ingestWeather(envelope, &error), qPrintable(error));
        const QJsonObject weather = service.snapshotState().value(QStringLiteral("weather")).toObject();
        QCOMPARE(weather.value(QStringLiteral("status")).toString(), QStringLiteral("unavailable"));
        QVERIFY(weather.value(QStringLiteral("current")).toObject()
                    .value(QStringLiteral("temperatureC")).isNull());
        QVERIFY(weather.value(QStringLiteral("forecast")).toArray().isEmpty());
    }
};

QTEST_GUILESS_MAIN(WeatherFixtureTest)
#include "weather_fixture_test.moc"
