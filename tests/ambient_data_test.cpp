#include <cassert>
#include <cmath>
#include <ctime>
#include <iostream>

#include "AmbientData.hpp"
#include "JourneyMapPng.hpp"

using namespace pixovue::ambient;
static constexpr int64_t NOW = 1797760800; // 2026-12-20 10:00:00Z

template <typename T> bool read(const char* json, T& output) {
  return decode(reinterpret_cast<const uint8_t*>(json), std::strlen(json), NOW, output);
}

int main() {
  Weather weather;
  const char* weatherJson = R"({"source":"open-meteo","observedAt":"2026-12-20T09:45:00Z","fetchedAt":"2026-12-20T09:59:00Z","expiresAt":"2026-12-20T10:29:00Z","status":"ok","payload":{"version":1,"status":"ok","location":{"label":"周辺","observed_at":"2026-12-20T09:00:00Z"},"current":{"temperature_c":12,"weather_code":61,"humidity_pct":70},"hourly":[{"time":"2026-12-20T19:00","temperature_c":12,"weather_code":61,"precipitation_pct":80}],"daily":[{"date":"2026-12-20","min_c":8,"max_c":15,"weather_code":61,"precipitation_pct":80}],"jma":null}})";
  assert(read(weatherJson, weather));
  assert(weather.data.current.valid && weather.data.current.weatherCode == 61 && weather.data.dailyCount == 1);
  assert(weather.meta.fetchedAt == NOW - 60);
  auto changed=[](std::string s,const std::string& from,const std::string& to){
    const auto at=s.find(from);assert(at!=std::string::npos);return s.replace(at,from.size(),to);
  };
  auto v2=changed(weatherJson,"\"version\":1","\"version\":2");
  v2=changed(v2,"19:00\",\"temperature_c\":12","20:00\",\"is_day\":false,\"temperature_c\":null");
  assert(!read(v2.c_str(),weather));
  const auto readV2=[&](const std::string& json) {
    return decodeWeather(reinterpret_cast<const uint8_t*>(json.data()),json.size(),NOW,weather,2);
  };
  assert(!readV2(weatherJson));
  assert(readV2(v2)&&weather.data.hourly[0].daylightKnown&&!weather.data.hourly[0].daylight);
  assert(!weather.data.hourly[0].hasTemperature && weather.data.hourly[0].hasPrecipitation);
  assert(weather.data.hourly[0].at==NOW+3600 && weather.data.observedAtEpoch==NOW-3600);
  const auto bound=changed(v2,"\"observed_at\":","\"site_id\":\"0123456789abcdef\",\"observed_at\":");
  assert(readV2(bound) && !std::strcmp(weather.data.siteId,"0123456789abcdef"));
  assert(!readV2(changed(bound,"0123456789abcdef","invalid")));
  for (const char* invalid : {"null","\"future\"","\"2026-12-21T09:00:00Z\""}) {
    assert(readV2(changed(v2,"\"2026-12-20T09:00:00Z\"",invalid)));
    assert(weather.data.observedAtEpoch==0 && weather.data.current.valid);
  }
  assert(!readV2(changed(v2,"20:00","20:01")));
  assert(!readV2(changed(v2,"20:00","24:00")));
  assert(!readV2(changed(v2,"\"is_day\":false","\"is_day\":0")));
  assert(!readV2(changed(v2,"\"precipitation_pct\":80","\"precipitation_pct\":101")));
  assert(!readV2(changed(v2,"\"is_day\":false","\"is_day\":false,\"unexpected\":1")));
  assert(readV2(changed(v2,"\"temperature_c\":12","\"temperature_c\":0"))&&weather.data.current.valid);
  assert(readV2(changed(v2,"\"temperature_c\":12","\"temperature_c\":null"))&&!weather.data.current.valid);
  const auto row=v2.substr(v2.find("[{")+1,v2.find("}]")-v2.find("[{"));
  assert(!readV2(changed(v2,row,row+","+row)));
  assert(!readV2(changed(v2,row,row+","+changed(row,"20:00","19:00"))));
  assert(!readV2(std::string(32769,' ')+v2));
  std::string staleWeather = weatherJson;
  staleWeather.replace(staleWeather.find("\"status\":\"ok\""), 13, "\"status\":\"stale\"");
  assert(read(staleWeather.c_str(), weather) && weather.meta.stale && weather.meta.fetchedAt == NOW - 60);
  assert(read(R"({"source":"open-meteo","status":"unavailable","payload":null})", weather));
  assert(!weather.meta.available && !weather.data.current.valid);
  assert(!read(R"({"source":"miruba","status":"unavailable","payload":null})", weather));

  Indoor indoor;
  assert(read(R"({"source":"vistink","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:04:10Z","status":"ok","payload":{"temperatureC":22.4,"humidityPct":53,"history":[{"at":"2026-12-20T09:59:00Z","temperatureC":22.4}]}})", indoor));
  assert(indoor.temperatureValid && indoor.humidityValid && indoor.historyCount == 1);
  assert(!read(R"({"source":"vistink","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:04:10Z","status":"ok","payload":{"temperatureC":81,"humidityPct":53}})", indoor));
  assert(!read(R"({"source":"vistink","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T09:59:10Z","status":"ok","payload":{"temperatureC":22}})", indoor));

  News news;
  const char* newsJson = R"({"source":"sifto","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:04:10Z","status":"ok","payload":{"items":[{"id":"n1","title":"日本語 headline","summary":"要約です","publisher":"配信元","publishedAt":"2026-12-20T09:30:00.000Z"}]}})";
  assert(read(newsJson, news));
  assert(news.itemCount == 1 && news.items[0].title == "日本語 headline");
  std::string longSummary;
  for (int i = 0; i < 400; ++i) longSummary += "文";
  longSummary += "末尾";
  const auto longNews = changed(newsJson, "要約です", longSummary);
  assert(read(longNews.c_str(), news));
  assert(news.items[0].summary == longSummary);

  std::string maximumSummary;
  for (int i=0; i<2048; ++i) maximumSummary += "😀";
  std::string maximumTitle;
  for (int i=0; i<192; ++i) maximumTitle += "😀";
  auto maximumNews=changed(changed(newsJson,"要約です",maximumSummary),"日本語 headline",maximumTitle);
  maximumNews=changed(maximumNews,"\"publisher\":", "\"excerpt\":true,\"publisher\":");
  assert(read(maximumNews.c_str(),news));
  assert(news.items[0].summary==maximumSummary && news.items[0].title==maximumTitle && news.items[0].excerpt);
  assert(!read(changed(maximumNews, maximumSummary, maximumSummary+"x").c_str(),news));
  assert(!read(changed(maximumNews, maximumTitle, maximumTitle+"x").c_str(),news));
  assert(!read(changed(maximumNews, "\"excerpt\":true", "\"excerpt\":1").c_str(),news));
  const std::string uuid="01234567-89ab-cdef-0123-456789abcdef";
  const std::string revision(64,'a');
  auto chunk=changed(changed(newsJson,"n1",uuid),"要約です",maximumSummary);
  chunk=changed(chunk,"\"publisher\":", "\"part\":0,\"parts\":3,\"revision\":\""+revision+"\",\"publisher\":");
  assert(read(chunk.c_str(),news) && news.items[0].part==0 && news.items[0].parts==3 &&
         std::string(news.items[0].revision)==revision && news.items[0].summary==maximumSummary);
  auto middle=changed(chunk,"\"part\":0","\"part\":1");
  assert(read(middle.c_str(),news) && news.items[0].part==1);
  auto last=changed(changed(chunk,"\"part\":0","\"part\":2"),maximumSummary,"先頭  \\n末尾");
  assert(read(last.c_str(),news) && news.items[0].part==2 && news.items[0].summary=="先頭  \n末尾");
  assert(!read(changed(chunk,maximumSummary,"short").c_str(),news));
  assert(!read(changed(last,"\"part\":2","\"part\":3").c_str(),news));
  assert(!read(changed(last,"\"parts\":3","\"parts\":0").c_str(),news));
  assert(!read(changed(last,"\"part\":2,", "").c_str(),news));
  assert(!read(changed(last,"\"part\":2","\"part\":-1").c_str(),news));
  assert(!read(changed(last,"\"part\":2","\"part\":1.5").c_str(),news));
  assert(!read(changed(last,uuid,"01234567-89AB-cdef-0123-456789abcdef").c_str(),news));
  assert(!read(changed(last,revision,std::string(64,'A')).c_str(),news));
  assert(!read(changed(last,uuid,uuid+"\\u0000suffix").c_str(),news));
  assert(!read(changed(last,revision,revision+"\\u0000suffix").c_str(),news));
  assert(!read(changed(last,"\"publisher\":","\"excerpt\":true,\"publisher\":").c_str(),news));
  assert(read(changed(last,"\"publisher\":","\"excerpt\":false,\"publisher\":").c_str(),news));
  assert(read(newsJson,news) && !news.items[0].excerpt && news.items[0].part==0 && news.items[0].parts==1 && !news.items[0].revision[0]);
  assert(news.items[0].publishedAt == NOW - 1800 && news.items[0].ingestedAt == NOW - 1800);
  assert(read(R"({"source":"sifto","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:04:10Z","status":"ok","payload":{"items":[{"id":"newly-ingested","title":"遅れて届いた記事","summary":"要約","publisher":"配信元","publishedAt":"2026-12-17T09:00:00Z","ingestedAt":"2026-12-20T09:55:00Z"}]}})", news));
  assert(news.itemCount == 1 && news.items[0].publishedAt == NOW - 3 * 86400 - 3600 &&
         news.items[0].ingestedAt == NOW - 300);
  assert(read(R"({"source":"sifto","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:04:10Z","status":"ok","payload":{"items":[{"id":"unknown-publication","title":"取込時刻のみ","summary":"要約","publisher":"配信元","publishedAt":null,"ingestedAt":"2026-12-20T09:57:00Z"}]}})", news));
  assert(news.itemCount == 1 && news.items[0].publishedAt == 0 && news.items[0].ingestedAt == NOW - 180);
  assert(read(R"({"source":"sifto","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:04:10Z","status":"ok","payload":{"items":[{"id":"first","title":"先頭","summary":"要約","publisher":"配信元","publishedAt":"2026-12-18T09:00:00Z","ingestedAt":"2026-12-20T09:58:00Z"},{"id":"second","title":"次","summary":"要約","publisher":"配信元","publishedAt":"2026-12-19T09:00:00Z","ingestedAt":"2026-12-20T09:57:00Z"}]}})", news));
  assert(news.itemCount == 2 && std::strcmp(news.items[0].id, "first") == 0 &&
         std::strcmp(news.items[1].id, "second") == 0);
  assert(!read(R"({"source":"sifto","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:04:10Z","status":"ok","payload":{"items":[{"id":"bad-ingest","title":"invalid","summary":"x","publisher":"p","publishedAt":"2026-12-20T09:30:00Z","ingestedAt":"invalid"}]}})", news));
  assert(read(R"({"source":"sifto","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:04:10Z","status":"ok","payload":{"items":[{"id":"same","title":"first","summary":"x","publisher":"p","publishedAt":"2026-12-20T09:30:00Z"},{"id":"same","title":"duplicate","summary":"x","publisher":"p","publishedAt":"2026-12-20T09:31:00Z"}]}})", news));
  assert(news.itemCount == 1 && news.items[0].title == "first");
  assert(!read(R"({"source":"sifto","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:04:10Z","status":"ok","payload":{"items":[{"id":"n1","title":"old","summary":"x","publisher":"p","publishedAt":"2026-12-19T09:59:59Z"}]}})", news));
  assert(!read(R"({"source":"sifto","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:04:10Z","status":"ok","payload":{"items":[{"id":"n1","title":"\uD800","summary":"x","publisher":"p","publishedAt":"2026-12-20T09:30:00Z"}]}})", news));

  Journey journey;
  const char* journeyJson = R"({"source":"geologkit","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:14:10Z","status":"ok","payload":{"date":"2026-12-20","distanceKm":12.4,"locality":"松戸市","points":[{"x":100,"y":700},{"x":240,"y":550},null,{"x":700,"y":330},{"x":900,"y":200}]}})";
  assert(read(journeyJson, journey));
  assert(journey.pointCount == 5 && journey.points[2].separator);
  assert(read(R"({"source":"geologkit","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:14:10Z","status":"ok","payload":{"date":"2026-12-20","distanceKm":12.4,"routeStatus":"available","map":{"id":"4ea947c0-15b6-4b88-9c10-b9933d1f6301","width":512,"height":512},"points":[{"x":100,"y":700}]}})", journey));
  assert(std::strcmp(journey.mapId, "4ea947c0-15b6-4b88-9c10-b9933d1f6301") == 0);
  assert(std::strcmp(journey.routeStatus, "available") == 0 && journey.pointCount == 1);
  assert(read(R"({"source":"geologkit","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:14:10Z","status":"ok","payload":{"date":"2026-12-20","distanceKm":12.4,"routeStatus":"insufficient"}})", journey));
  assert(journey.mapId[0] == '\0' && std::strcmp(journey.routeStatus, "insufficient") == 0);
  assert(!read(R"({"source":"geologkit","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:14:10Z","status":"ok","payload":{"date":"2026-12-20","distanceKm":12.4,"map":{"id":"../../secret","width":512,"height":512}}})", journey));
  assert(!read(R"({"source":"geologkit","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:14:10Z","status":"ok","payload":{"date":"2026-12-20","distanceKm":12.4,"routeStatus":"made-up"}})", journey));
  assert(!read(R"({"source":"geologkit","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:14:10Z","status":"ok","payload":{"date":"2026-12-20","distanceKm":12.4,"map":{"id":"4ea947c0-15b6-4b88-9c10-b9933d1f6301","width":256,"height":512}}})", journey));
  assert(!read(R"({"source":"geologkit","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:14:10Z","status":"ok","payload":{"date":"2026-12-19","distanceKm":12.4}})", journey));
  assert(!read(R"({"source":"geologkit","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:14:10Z","status":"ok","payload":{"date":"2026-12-20","distanceKm":12.4,"points":[null,{"x":3,"y":5}]}})", journey));

  Astronomy astronomy;
  const char* astronomyJson = R"({"source":"astronomy","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:59:10Z","status":"ok","payload":{"date":"2026-12-20","sunrise":"2026-12-20T00:00:00Z","sunset":"2026-12-20T08:00:00Z","moonAge":10.2}})";
  assert(read(astronomyJson, astronomy));
  assert(astronomy.sunriseValid && astronomy.sunsetValid && astronomy.moonAgeValid);
  assert(!astronomy.moonriseAt && !astronomy.moonsetAt);

  // The UTC event late on the previous day still belongs to today's JST date.
  const auto withMoonEvents = changed(astronomyJson, R"("moonAge":10.2)",
    R"("moonAge":10.2,"moonrise":"2026-12-19T15:00:00Z","moonset":"2026-12-20T14:59:59.123Z")");
  assert(read(withMoonEvents.c_str(), astronomy));
  assert(astronomy.moonriseAt == NOW - 19 * 3600);
  assert(astronomy.moonsetAt == NOW + 5 * 3600 - 1);
  for (const char* bad : {"null", "30", R"("2026-12-20T24:00:00Z")",
                         R"("2026-12-19T14:59:59Z")", R"("2026-12-19T15:00:00Z\u0000x")"}) {
    const auto invalid = changed(withMoonEvents, R"("2026-12-19T15:00:00Z")", bad);
    assert(read(invalid.c_str(), astronomy));
    assert(!astronomy.moonriseAt && astronomy.moonsetAt == NOW + 5 * 3600 - 1);
    assert(astronomy.sunriseValid && astronomy.sunsetValid && astronomy.moonAgeValid);
  }
  const auto invalidMoonset = changed(withMoonEvents, R"("2026-12-20T14:59:59.123Z")",
                                     R"("2026-12-20T15:00:00Z")");
  assert(read(invalidMoonset.c_str(), astronomy));
  assert(astronomy.moonriseAt && !astronomy.moonsetAt);
  Cost cost;
  assert(read(R"({"source":"sifto","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:04:10Z","status":"ok","payload":{"date":"2026-12-20","month":"2026-12","todayUsd":0.42,"monthUsd":12.35,"todayCalls":37,"monthCalls":810}})", cost));
  assert(std::abs(cost.todayUsd - 0.42) < 0.00001 && std::abs(cost.monthUsd - 12.35) < 0.00001 &&
         cost.todayCalls == 37 && cost.monthCalls == 810);
  assert(!read(R"({"source":"sifto","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:04:10Z","status":"ok","payload":{"date":"2026-12-19","month":"2026-12","todayUsd":0,"monthUsd":1,"todayCalls":1,"monthCalls":2}})", cost));
  assert(read(R"({"source":"vistink","observedAt":null,"fetchedAt":"2026-12-20T10:00:00Z","expiresAt":"2026-12-20T10:01:00Z","status":"unavailable","payload":null})", indoor));
  assert(!indoor.meta.available && !validAt(indoor.meta, NOW));
  assert(read(R"({"source":"sifto","observedAt":"2026-12-20T09:00:00Z","fetchedAt":"2026-12-20T09:01:00Z","expiresAt":"2026-12-20T09:10:00Z","status":"stale","payload":{"items":[{"id":"old","title":"stale headline","summary":"summary","publisher":"p","publishedAt":"2026-12-20T09:00:00Z"}]}})", news));
  assert(news.meta.stale && validAt(news.meta, NOW));
  uint8_t png[24] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a,
                     0, 0, 0, 13, 'I', 'H', 'D', 'R', 0, 0, 2, 0, 0, 0, 2, 0};
  assert(miruba::transport::validJourneyMapPng(png, sizeof png));
  assert(!miruba::transport::validJourneyMapPng(png, sizeof png - 1));
  png[18] = 1;
  assert(!miruba::transport::validJourneyMapPng(png, sizeof png));
  png[18] = 2;
  assert(!miruba::transport::validJourneyMapPng(png, miruba::transport::maxJourneyMapBytes + 1));
  std::cout << "ambient data: ok\n";
}
