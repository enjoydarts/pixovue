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

    QJsonObject ingest(const QJsonObject &fixture) const {
        pixovue::core::Service service(QStringLiteral("unused-socket"), QStringLiteral(":memory:"), true);
        QString error;
        if (!service.ingestWeather(fixture, &error))
            QTest::qFail(qPrintable(error), __FILE__, __LINE__);
        return service.snapshotState().value(QStringLiteral("weather")).toObject();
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

    void coreWeatherLabelsMatchFirmwareAndClassifications() {
        QJsonObject fixture = loadFixture(QStringLiteral("weather-v2.json"));
        QJsonObject payload = fixture.value(QStringLiteral("payload")).toObject();
        QJsonObject current = payload.value(QStringLiteral("current")).toObject();
        current.insert(QStringLiteral("weather_code"), 1);
        payload.insert(QStringLiteral("current"), current);
        payload.insert(QStringLiteral("hourly"), QJsonArray{
            QJsonObject{{"time", "2026-12-20T05:00"}, {"weather_code", 80}},
            QJsonObject{{"time", "2026-12-20T06:00"}, {"weather_code", 85}},
            QJsonObject{{"time", "2026-12-20T07:00"}, {"weather_code", 3}},
            QJsonObject{{"time", "2026-12-20T08:00"}, {"weather_code", 95}},
            QJsonObject{{"time", "2026-12-20T09:00"}, {"weather_code", 1234}},
            QJsonObject{{"time", "2026-12-20T10:00"}}
        });
        payload.insert(QStringLiteral("daily"), QJsonArray{
            QJsonObject{{"date", "2026-12-20"}, {"weather_code", 82}},
            QJsonObject{{"date", "2026-12-21"}, {"weather_code", 86}},
            QJsonObject{{"date", "2026-12-22"}, {"weather_code", 1}},
            QJsonObject{{"date", "2026-12-23"}, {"weather_code", 9876}},
            QJsonObject{{"date", "2026-12-24"}}
        });
        fixture.insert(QStringLiteral("payload"), payload);
        const QJsonObject weather = ingest(fixture);
        const QJsonObject currentOut = weather.value(QStringLiteral("current")).toObject();
        QCOMPARE(currentOut.value(QStringLiteral("condition")).toString(), QStringLiteral("clear"));
        QCOMPARE(currentOut.value(QStringLiteral("conditionLabel")).toString(), QStringLiteral("晴れ"));
        const QJsonArray forecast = weather.value(QStringLiteral("forecast")).toArray();
        const QStringList expectedConditions{QStringLiteral("rain"), QStringLiteral("snow"),
            QStringLiteral("cloudy"), QStringLiteral("thunderstorm"), QStringLiteral("unknown")};
        const QStringList expectedLabels{QStringLiteral("弱いにわか雨"), QStringLiteral("にわか雪"),
            QStringLiteral("くもり"), QStringLiteral("雷雨"), QStringLiteral("天候不明")};
        QCOMPARE(forecast.size(), 6);
        for (qsizetype i = 0; i < expectedConditions.size(); ++i) {
            QCOMPARE(forecast.at(i).toObject().value(QStringLiteral("condition")).toString(), expectedConditions.at(i));
            QCOMPARE(forecast.at(i).toObject().value(QStringLiteral("conditionLabel")).toString(), expectedLabels.at(i));
        }
        QVERIFY(forecast.at(5).toObject().value(QStringLiteral("condition")).isNull());
        QVERIFY(forecast.at(5).toObject().value(QStringLiteral("conditionLabel")).isNull());
        const QJsonArray daily = weather.value(QStringLiteral("daily")).toArray();
        const QStringList dailyConditions{QStringLiteral("rain"), QStringLiteral("snow"),
            QStringLiteral("clear"), QStringLiteral("unknown")};
        const QStringList dailyLabels{QStringLiteral("激しいにわか雨"), QStringLiteral("強いにわか雪"),
            QStringLiteral("晴れ"), QStringLiteral("天候不明")};
        QCOMPARE(daily.size(), 5);
        for (qsizetype i = 0; i < dailyConditions.size(); ++i) {
            QCOMPARE(daily.at(i).toObject().value(QStringLiteral("condition")).toString(), dailyConditions.at(i));
            QCOMPARE(daily.at(i).toObject().value(QStringLiteral("conditionLabel")).toString(), dailyLabels.at(i));
        }
        QVERIFY(daily.at(4).toObject().value(QStringLiteral("condition")).isNull());
        QVERIFY(daily.at(4).toObject().value(QStringLiteral("conditionLabel")).isNull());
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
