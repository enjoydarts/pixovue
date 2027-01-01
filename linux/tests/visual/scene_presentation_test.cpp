#include <QCoreApplication>
#include <QFile>
#include <QJSEngine>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QVariantMap>

#include <cmath>
#include <cstdlib>
#include <iostream>

namespace {
void expect(bool condition, const char *message) {
    if (condition) return;
    std::cerr << message << '\n';
    std::exit(1);
}

QByteArray read(const QString &name) {
    QFile file(name);
    expect(file.open(QIODevice::ReadOnly), "Could not open a scene presentation resource");
    return file.readAll();
}

QJsonObject json(const QByteArray &data) {
    const auto document = QJsonDocument::fromJson(data);
    expect(document.isObject(), "Could not read a scene fixture");
    return document.object();
}

QVariantMap present(QJSEngine &engine, const QJsonObject &snapshot, const QString &family,
                    const QString &scene = {}, int selection = -1) {
    QJSValue fn = engine.globalObject().property(QStringLiteral("present"));
    const auto result = fn.call({family, scene.isEmpty() ? family : scene,
        engine.toScriptValue(snapshot.toVariantMap()), selection});
    if (result.isError()) std::cerr << result.toString().toStdString() << '\n';
    expect(result.isObject() && !result.isError(), "Could not present a scene");
    return result.toVariant().toMap();
}

int count(const QVariantMap &view, const QString &property) {
    return static_cast<int>(view.value(property).toList().size());
}
}

int main(int argc, char **argv) {
    const QCoreApplication application(argc, argv);
    QJSEngine engine;
    QString script = QString::fromUtf8(read(QStringLiteral(":/pixovue/ui/ScenePresentation.js")));
    if (script.startsWith(QStringLiteral(".pragma library")))
        script.remove(0, script.indexOf(u'\n') + 1);
    const auto loaded = engine.evaluate(script, QStringLiteral("ScenePresentation.js"), 2);
    if (loaded.isError()) std::cerr << loaded.toString().toStdString() << '\n';
    expect(!loaded.isError(), "Could not load the scene presentation module");

    const auto grid = engine.evaluate(QStringLiteral(R"(
        (() => {
            const g = {rows: 6, north: 90, south: -90, row_order: "north_to_south"}
            return polarBand(g, 0, false).inner === 0 && polarBand(g, 5, true).inner === 0 &&
                polarBand(g, 2, false).outer === 1 && polarBand(g, 3, true).outer === 1 &&
                polarBand(g, 3, false) === null && polarBand(g, 2, true) === null &&
                polarBand(g, 4, true).outer === polarBand(g, 3, true).inner
        })()
    )"));
    expect(grid.isBool() && grid.toBool(), "Polar bands must cover one hemisphere without overlap");
    const auto expired = json(R"({"earth":{"imageStatus":"expired","imagePath":"old.png",
        "payload":{"satellite":{"status":"fresh"}}}})");
    expect(present(engine, expired, "satellite")["image"].toString().isEmpty(),
           "Never present an expired satellite image as current");

    const auto outdoor = json(R"json({"outdoor-conditions":{"payload":{
        "weather":{"current":{"humidityPct":49},"hourly":[{"time":"2026-12-27T13:00:00Z","humidityPct":0}]},
        "wbgt":{"observed":{"value":null},"forecast":[{"time":"2026-12-27T13:00:00Z","value":18.2,"breakBefore":true}]}
    }}})json");
    const auto wbgt = present(engine, outdoor, "outdoor-conditions", "outdoor-conditions-detail-3");
    const auto humidity = present(engine, outdoor, "outdoor-conditions", "outdoor-conditions-detail-4");
    expect(wbgt["label"] == "WBGT" && wbgt["unit"] == "°C" && wbgt["main"] == "—" &&
               count(wbgt, "points") == 1 && wbgt["points"].toList().first().toMap()["value"] == 18.2 &&
               wbgt["points"].toList().first().toMap()["breakBefore"].toBool(),
           "WBGT detail must separate observed values, missing readings and forecasts");
    expect(humidity["label"] == "相対湿度" && humidity["unit"] == "%" && humidity["main"] == "49 %" &&
               count(humidity, "points") == 1 && humidity["points"].toList().first().toMap()["value"] == 0.0,
           "Relative humidity must use the fourth detail route and preserve zero");
    for (int part = 0; part < 2; ++part) {
        const QJsonObject item{{"id", "article"}, {"revision", "rev"}, {"part", part}, {"parts", 2}};
        const QJsonObject news{{"payload", QJsonObject{{"items", QJsonArray{item}}}}};
        const auto page = present(engine, QJsonObject{{"news", news}}, "news");
        expect(page["nextPage"].toString() == (part == 0 ? "news-part:article:1:rev" : "") &&
               page["previousPage"].toString() == (part == 1 ? "news-part:article:0:rev" : ""),
               "Article navigation must include part zero and stop before the part count");
    }

    const auto reference = json(read(QStringLiteral(":/pixovue/test/scene-fixtures.json")));
    const auto world = present(engine, reference, QStringLiteral("infra-world"));
    expect(count(world, "map") == 2 && count(world, "info") == 1 &&
               world["info"].toList().first().toMap()["value"].toString() == QStringLiteral("2 件") &&
               world["map"].toList().first().toMap()["code"].toString() == QStringLiteral("GB"),
           "Keep published region count and country codes on the map");
    const auto pending = present(engine, reference, QStringLiteral("cost"), QStringLiteral("cost-update-wait"));
    expect(pending["content"] == "metric" && count(pending, "points") == 3 && count(pending, "rows") == 1,
           "Cost updates should retain available daily readings alongside the processing queue");
    const QString cpiFamily = QStringLiteral("cost-of-living");
    const QString fuelFamily = QStringLiteral("fuel-prices");
    const auto referenceCost = present(engine, reference, cpiFamily);
    expect(referenceCost.value("main").toString() == QStringLiteral("113.2 指数")
               && referenceCost.value("unit").toString() == QStringLiteral("指数")
               && referenceCost.value("indexBase").toString().isEmpty()
               && count(referenceCost, "points") == 3
               && referenceCost["points"].toList().first().toMap()["calendarDate"].toBool(),
           "The existing CPI preview must retain its value and attached history");
    const auto referenceFuel = present(engine, reference, fuelFamily);
    expect(referenceFuel.value("main").toString() == QStringLiteral("161.3 円/L")
               && count(referenceFuel, "points") == 3,
           "The existing regional fuel preview must retain its value and attached history");

    auto api = json(R"json({
        "cost-of-living": {"status":"ok","source":"estat-cpi","payload":{
            "cards": [], "selectedSeries": null,
            "cpi": {
                "series": [
                    {"seriesId":"estat:cpi:2025:overall","itemLabel":"総合","value":110.2,
                     "unit":"2025年=100","periodEnd":"2026-11-30","geographyLabel":"全国",
                     "yearOverYearPct":2.4,"meta":{"attribution":"総務省統計局","status":"fresh"}},
                    {"seriesId":"estat:cpi:2025:food","itemLabel":"食料","value":115,
                     "unit":"2025年=100","periodEnd":"2026-11-30","geographyLabel":"全国"},
                    {"seriesId":"estat:cpi:2015:overall","itemLabel":"総合（旧基準）","value":108.7,
                     "unit":"2015年=100","periodEnd":"2026-11-30","geographyLabel":"全国"}
                ],
                "selectedSeriesId":"estat:cpi:2025:overall",
                "history":[{"periodEnd":"2026-11-30","value":110.2}]
            }
        }},
        "fuel-prices": {"status":"ok","payload":{
            "prefecture":{"code":null,"label":null},
            "national":{"products":[
                {"product":"regular","label":"レギュラー","unit":"円/L","value":171.1},
                {"product":"kerosene","label":"灯油","unit":"円/18L","value":2050}
            ]},
            "products":[
                {"product":"regular","label":"レギュラー","unit":"円/L","value":null},
                {"product":"kerosene","label":"灯油","unit":"円/18L","value":null}
            ],
            "prefectureComparison":[{"code":"12","label":"千葉県","value":2060}],
            "comparisonProduct":"kerosene","history":[],"meta":{"periodEnd":"2026-12-21"}
        }}
    })json");
    const auto primaryCpi = present(engine, api, cpiFamily);
    expect(primaryCpi.value("label").toString() == QStringLiteral("CPI 総合")
               && primaryCpi.value("main").toString() == QStringLiteral("110.2")
               && primaryCpi.value("indexBase").toString() == QStringLiteral("2025年=100")
               && primaryCpi.value("unit").toString().isEmpty()
               && primaryCpi.value("source").toString() == QStringLiteral("総務省統計局")
               && primaryCpi.value("note").toString().contains(QStringLiteral("前年同月比 +2.4%"))
               && count(primaryCpi, "points") == 1 && count(primaryCpi, "rows") == 3,
           "A CPI-only response must retain the selected figure, index base, metadata, and history");
    const auto foodRow = primaryCpi.value("rows").toList().at(1).toMap();
    expect(foodRow.value("value").toString() == QStringLiteral("115")
               && foodRow.value("indexBase").toString() == QStringLiteral("2025年=100"),
           "CPI list rows must keep the index base separate from the displayed value");
    const auto oldBaseRow = primaryCpi.value("rows").toList().at(2).toMap();
    expect(oldBaseRow.value("value").toString() == QStringLiteral("108.7")
               && oldBaseRow.value("indexBase").toString() == QStringLiteral("2015年=100"),
           "CPI list rows must preserve each series' own base year");
    const auto cpiDetail = present(engine, api, cpiFamily, QStringLiteral("cost-of-living-detail-3"));
    expect(cpiDetail.value("main") == primaryCpi.value("main")
               && cpiDetail.value("indexBase") == primaryCpi.value("indexBase")
               && count(cpiDetail, "points") == 1,
           "CPI detail must show the selected CPI series instead of a positional series");
    const auto otherCpi = present(engine, api, cpiFamily, QStringLiteral("cost-of-living-detail-3"), 1);
    expect(otherCpi.value("main").toString() == QStringLiteral("115")
               && otherCpi.value("indexBase").toString() == QStringLiteral("2025年=100")
               && count(otherCpi, "points") == 0,
           "An unselected CPI series must not reuse another series history");
    const auto otherBaseCpi = present(engine, api, cpiFamily, QStringLiteral("cost-of-living-detail-3"), 2);
    expect(otherBaseCpi.value("main").toString() == QStringLiteral("108.7")
               && otherBaseCpi.value("indexBase").toString() == QStringLiteral("2015年=100")
               && otherBaseCpi.value("unit").toString().isEmpty(),
           "Selecting a CPI series with another base year must retain its own index base");

    auto cost = api.value(cpiFamily).toObject();
    auto costPayload = cost.value("payload").toObject();
    const auto wholesale = json(R"json({"definition":{
        "seriesId":"maff:tokyo-central:vegetable:キャベツ","itemLabel":"キャベツ","value":126,
        "unit":"円/kg","periodEnd":"2026-12-24","geographyLabel":"東京都中央卸売市場（卸売）",
        "surveyMethod":"青果物卸売市場調査",
        "meta":{"status":"stale","attribution":"農林水産省"}
    },"history":[{"periodEnd":"2026-12-24","value":126}]})json");
    costPayload.insert("selectedSeries", wholesale);
    cost.insert("payload", costPayload);
    api.insert(cpiFamily, cost);
    const auto primaryWholesale = present(engine, api, cpiFamily);
    expect(primaryWholesale.value("main").toString() == QStringLiteral("126 円/kg")
               && primaryWholesale.value("unit").toString() == QStringLiteral("円/kg")
               && primaryWholesale.value("indexBase").toString().isEmpty()
               && primaryWholesale.value("status").toString() == QStringLiteral("stale")
               && count(primaryWholesale, "points") == 1,
           "A selected wholesale series must retain its own amount, status, and history");
    const auto retail = present(engine, api, cpiFamily, QStringLiteral("cost-of-living-detail-2"));
    expect(retail.value("main").toString() == QStringLiteral("—") && count(retail, "points") == 0,
           "Retail detail must not display wholesale data");

    const auto national = present(engine, api, fuelFamily);
    expect(national.value("main").toString() == QStringLiteral("2050 円/18L")
               && national.value("note").toString().contains(QStringLiteral("全国平均"))
               && count(national, "points") == 0,
           "The national fallback must keep the comparison product, scope, and unit");
    const auto comparison = present(engine, api, fuelFamily, QStringLiteral("fuel-prices-detail-2"));
    expect(count(comparison, "rows") == 1, "Regional comparison must show the returned prefectures");
    const auto region = comparison.value("rows").toList().first().toMap();
    expect(region.value("name").toString() == QStringLiteral("千葉県")
               && region.value("value").toString() == QStringLiteral("2060 円/18L")
               && region.value("detail").toString() == QStringLiteral("全国差 +10.0 円/18L"),
           "Regional comparison must use measurements and units for the comparison product");

    const auto numeric = json(R"json({
        "markets":{"payload":{"quotes":[{"id":"N225","name":"指数","price_e4":389250340,"change_bp":123}]}},
        "indoor":{"payload":{"temperatureC":21.299999999,"humidityPct":41.00000001,
            "comparison":{"deltaC":-0.04},"history":[]}},
        "air-quality":{"payload":{"aqi_us":0,"pollutants":{"pm2_5":6.199999999,"pm10":0.4}}},
        "cost":{"payload":{"todayUsd":1.2,"monthUsd":0,"sameCutoffYesterday":{"usd":null},
            "sameCutoff7d":{"usd":0.00001},"monthProjection":{"usd":2.345}}},
        "astronomy":{"payload":{"moonAge":0}}
    })json");
    const auto marketPrices = json(R"json({"markets":{"payload":{
        "quotes":[
            {"id":"MAIN","name":"主価格","price_e4":1234567,"change_bp":0,
             "series":[{"d":"2026-12-30","c":1234567}]},
            {"id":"DOWN","name":"切下げ","price_e4":1234549},
            {"id":"HALF","name":"五厘","price_e4":1234550},
            {"id":"LOW","name":"低価格","price_e4":49},
            {"id":"ZERO","name":"ゼロ","price_e4":0},
            {"id":"MISSING","name":"欠測","price_e4":null}
        ],
        "favorites":[{"id":"FAV","name":"お気に入り","price_e4":12550}]
    }}})json");
    const auto preciseMarket = present(engine, marketPrices, QStringLiteral("markets"));
    const auto marketRows = preciseMarket.value("rows").toList();
    expect(preciseMarket.value("main").toString() == QStringLiteral("123.46")
               && marketRows.size() == 7
               && marketRows.at(0).toMap().value("value").toString() == QStringLiteral("123.46")
               && marketRows.at(1).toMap().value("value").toString() == QStringLiteral("123.45")
               && marketRows.at(2).toMap().value("value").toString() == QStringLiteral("123.46")
               && marketRows.at(3).toMap().value("value").toString() == QStringLiteral("0")
               && marketRows.at(4).toMap().value("value").toString() == QStringLiteral("0")
               && marketRows.at(5).toMap().value("value").toString() == QStringLiteral("—")
               && marketRows.at(6).toMap().value("value").toString() == QStringLiteral("1.26"),
           "Market prices must round half up to two decimals, trim zeros, and retain zero and missing values");
    const auto selectedHalfCent = present(engine, marketPrices, QStringLiteral("markets"), {}, 2);
    const auto selectedFavorite = present(engine, marketPrices, QStringLiteral("markets"), {}, 6);
    const auto history = preciseMarket.value("points").toList();
    expect(selectedHalfCent.value("main").toString() == QStringLiteral("123.46")
               && selectedFavorite.value("label").toString() == QStringLiteral("お気に入り")
               && selectedFavorite.value("main").toString() == QStringLiteral("1.26")
               && history.size() == 1
               && std::abs(history.first().toMap().value("value").toDouble() - 123.4567) < 1e-9,
           "Selected and favorite quotes must use rounded display values while graph data stays precise");

    const auto market = present(engine, numeric, QStringLiteral("markets"));
    expect(market.value("main").toString() == QStringLiteral("38925.03")
               && market.value("note").toString().contains(QStringLiteral("1.23%")),
           "Market prices must display no more than two decimals without trailing zeros");
    const auto indoor = present(engine, numeric, QStringLiteral("indoor"));
    expect(indoor.value("main").toString() == QStringLiteral("21.3 °C")
               && indoor.value("info").toList().at(0).toMap().value("value").toString() == QStringLiteral("41 %")
               && indoor.value("info").toList().at(1).toMap().value("value").toString() == QStringLiteral("0 °C"),
           "Weather values must use field precision and suppress rounded negative zero");
    const auto air = present(engine, numeric, QStringLiteral("air-quality"));
    expect(air.value("main").toString() == QStringLiteral("0")
               && air.value("info").toList().at(0).toMap().value("value").toString() == QStringLiteral("6.2 µg/m³"),
           "Zero AQI and rounded pollutant values must remain visible");
    const auto costView = present(engine, numeric, QStringLiteral("cost"));
    expect(costView.value("main").toString() == QStringLiteral("1.2 USD")
               && costView.value("info").toList().at(0).toMap().value("value").toString() == QStringLiteral("0 USD")
               && costView.value("info").toList().at(1).toMap().value("value").toString() == QStringLiteral("—")
               && costView.value("info").toList().at(2).toMap().value("value").toString() == QStringLiteral("0 USD")
               && costView.value("info").toList().at(3).toMap().value("value").toString() == QStringLiteral("2.35 USD"),
           "Currency formatting must round to cents while preserving zero and missing values");
    const auto astronomy = present(engine, numeric, QStringLiteral("astronomy"));
    expect(astronomy.value("main").toString() == QStringLiteral("0"),
           "A zero moon age must remain a valid displayed value");
}
