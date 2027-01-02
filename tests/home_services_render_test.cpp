#include "HomeServicesRender.hpp"

#include <cassert>

using namespace pixovue;
using namespace pixovue::v2;

namespace {
struct RecordingCanvas : Canvas {
  struct Text { int x,y,size; std::string value; Color color; };
  struct Line { Point from,to; int width; };
  std::vector<Text> texts;
  std::vector<Line> lines;
  std::vector<Rect> bars;
  std::vector<Rect> maps;
  bool mapLoads=true;

  void fill(Color) override {}
  void rect(int x,int y,int w,int h,Color) override { if(w>=5&&w<=48&&h>=3)bars.push_back({x,y,w,h}); }
  void line(Point from,Point to,Color,int width) override { lines.push_back({from,to,width}); }
  void circle(Point,int,Color) override {}
  bool mapPng(int x,int y,int w,int h,const uint8_t*,size_t) override {
    assert(mapViewportFits(1280,800,x,y,w,h));
    maps.push_back({x,y,w,h});
    return mapLoads;
  }
  void text(int x,int y,int size,std::string_view value,Color color,bool,bool) override {
    if(!value.empty())texts.push_back({x,y,size,std::string(value),color});
  }
  const Text& main() const {
    const auto found=std::find_if(texts.begin(),texts.end(),[](const Text& t){return t.size>=60&&(t.x==edge||t.x==48);});
    assert(found!=texts.end());
    return *found;
  }
  bool has(std::string_view value) const {
    return std::any_of(texts.begin(),texts.end(),[value](const Text& t){return t.value==value;});
  }
  bool hasPart(std::string_view value) const {
    return std::any_of(texts.begin(),texts.end(),[value](const Text& t){return t.value.find(value)!=std::string::npos;});
  }
  int lastBaseline() const {
    int last=0;
    for(const auto& t:texts)last=std::max(last,t.y);
    return last;
  }
  int seriesSegments() const {
    return std::count_if(lines.begin(),lines.end(),[](const Line& line){return line.width==4;});
  }
  int barsDrawn() const { return static_cast<int>(bars.size()); }
};

struct GlyphMask : aa::PixelWriter {
  std::vector<uint8_t> coverage=std::vector<uint8_t>(1280*800);
  int width() const override { return 1280; }
  int height() const override { return 800; }
  aa::Rgb read(int x,int y) const override { const uint8_t v=coverage[y*1280+x];return {v,v,v}; }
  void write(int x,int y,aa::Rgb c) override { coverage[y*1280+x]=c.r; }
  int heightOf(const RecordingCanvas::Text& t) {
    using aa::SmoothFont;
    int source=SmoothFont::kClockSize;
    if(!SmoothFont::measureScaled(t.value,t.size,source).complete)source=SmoothFont::kUiSize;
    assert(SmoothFont::measureScaled(t.value,t.size,source).complete);
    assert(t.x+home::advance(t.value,t.size)<=1216);
    SmoothFont::drawScaled(*this,t.x,t.y,t.value,t.size,source,{255,255,255});
    int top=800,bottom=-1;
    for(int y=0;y<800;++y)for(int x=0;x<1280;++x)if(coverage[y*1280+x]>=128) {
      assert(x>=48&&x<1216&&y>=145&&y<484);
      top=std::min(top,y);
      bottom=y;
    }
    return bottom-top+1;
  }
};

int64_t stamp(const char* value) {
  int64_t time=0;
  assert(ambient::isoEpoch(value,time));
  return time;
}

ambient::Meta freshMeta(int64_t now) {
  ambient::Meta meta{};
  meta.observedAt=now-60;
  meta.fetchedAt=now;
  meta.expiresAt=now+300;
  return meta;
}

void journeyTests(int64_t now) {
  Data data{};
  data.nowEpoch=now;
  data.journeyDistanceValid=true;
  data.journeyDistanceKm=328.4;
  data.journeyRouteStatus="available";
  auto png=std::make_shared<uint8_t>(0);
  data.journeyMap=png;
  data.journeyMapSize=1;
  JourneyV2 s{};
  s.base.meta=freshMeta(now);
  s.locationConsent=home_services::Consent::Granted;
  s.extrasValid=true;
  s.extras.movingSeconds={18720,true};
  s.extras.averageSpeedMps={17.56,true};
  s.extras.loggerValid=true;
  s.extras.logger.batteryPct={0,true};
  std::strcpy(s.extras.logger.chargingState,"charging");
  s.extras.logger.chargingStateValid=true;

  data.journeyPath.resize(128);
  for(int i=0;i<128;++i)data.journeyPath[i]={i*7,100+i};
  data.journeyPath[6]={-1,-1};
  RecordingCanvas home;
  data.nowEpoch=0;
  journey(home,data,&s,{Page::Home,0,0,0,false,now});
  data.nowEpoch=now;
  assert(home.main().value=="328.4"&&GlyphMask{}.heightOf(home.main())>=100);
  assert(home.has("5時間12分")&&home.has("停止時間未確認")&&home.has("63.2 km/h")&&home.has("0%"));
  assert(home.has("充電中")&&home.maps.size()==1&&home.hasPart("地理院タイル"));
  assert(std::count_if(home.lines.begin(),home.lines.end(),[](const auto& line){return line.width==5;})==125);

  RecordingCanvas map;
  journey(map,data,&s,{Page::JourneyMap},true);
  assert(map.maps.size()==1&&map.maps[0].w==780&&map.maps[0].h==488&&map.hasPart("地理院タイル"));
  assert(map.lastBaseline()==739);
  assert(serviceTap(SceneId::Journey,{Page::JourneyMap},950,609).page==Page::JourneyAltitude);
  assert(serviceTap(SceneId::Journey,{Page::JourneyMap},159,83).action==TapAction::Close);
  assert(serviceTap(SceneId::Journey,{Page::JourneyMap},160,83).action==TapAction::None);

  RecordingCanvas fallback;
  fallback.mapLoads=false;
  data.journeyDistanceKm=0;
  journey(fallback,data,&s);
  assert(fallback.main().value=="0.0"&&fallback.hasPart("地図未取得"));
  assert(!fallback.lines.empty()&&fallback.has("ロガーの電池"));
  s.extras.distanceStatusValid=true;
  std::strcpy(s.extras.distanceStatus,"no_fix");
  RecordingCanvas noFix;
  journey(noFix,data,&s);
  assert(noFix.main().value=="--"&&noFix.has("有効な測位なし"));

  auto &today=s.extras.days[0];
  std::strcpy(today.date,"2026-12-26");
  today.distanceKm={0,true};
  today.status=home_services::Freshness::Partial;
  s.extras.dayCount=1;
  RecordingCanvas history;
  journey(history,data,&s,{Page::JourneyHistory});
  assert(history.has("0.0 km")&&history.hasPart("完了6日と当日暫定"));
  assert(serviceTap(SceneId::Journey,{},64,525).page==Page::JourneyHistory);
  assert(serviceTap(SceneId::Journey,{},423,702).page==Page::JourneyHistory);
  assert(serviceTap(SceneId::Journey,{},424,600).action==TapAction::None);
  assert(serviceTap(SceneId::Journey,{},449,600).action==TapAction::None);
  assert(serviceTap(SceneId::Journey,{},832,525).page==Page::JourneyLogger);
  assert(serviceTap(SceneId::Journey,{},832,703).action==TapAction::None);
}

void altitudeTests(int64_t now) {
  ElevationProfile profile{};
  profile.meta=freshMeta(now);
  profile.status=home_services::Freshness::Partial;
  profile.consent=home_services::Consent::Granted;
  std::strcpy(profile.date,"2026-12-26");
  profile.samples[0]={now-360,430,0,true,true,true,false,home_services::AltitudeReference::Ellipsoid};
  profile.samples[1]={now-270,832,0,true,true,true,false,home_services::AltitudeReference::Ellipsoid};
  profile.samples[2]={now-180,9981,0,true,true,true,true,home_services::AltitudeReference::Orthometric};
  profile.samples[3]={now-90,541,0,true,true,true,true,home_services::AltitudeReference::Ellipsoid};
  profile.samples[4]={now,398,0,true,true,true,false,home_services::AltitudeReference::Ellipsoid};
  profile.count=5;
  const Ui ui{Page::JourneyAltitude,0,0,0,true,now};
  RecordingCanvas ellipsoid;
  journeyAltitude(ellipsoid,&profile,ui);
  assert(ellipsoid.has("最高 832 m"));
  assert(ellipsoid.has("1 区間")&&ellipsoid.seriesSegments()==2);
  const Hit next=serviceTap(SceneId::Journey,ui,64,525,nullptr,now,&profile);
  assert(next.action==TapAction::Open&&next.page==Page::JourneyAltitude&&next.index==2);
  RecordingCanvas orthometric;
  journeyAltitude(orthometric,&profile,{Page::JourneyAltitude,0,2,0,true,now});
  assert(orthometric.has("最高 9981 m")&&orthometric.seriesSegments()==0);
  RecordingCanvas terrain;
  journeyAltitude(terrain,&profile,{Page::JourneyAltitude,0,3,0,true,now});
  assert(terrain.has("最高 0 m"));
  RecordingCanvas disabled;
  journeyAltitude(disabled,nullptr,{Page::JourneyAltitude});
  assert(disabled.has("標高データを設定で有効化"));
}

void costTests(int64_t now) {
  Data data{};
  data.nowEpoch=now;
  data.costValid=true;
  data.todayUsd=3.82;
  data.monthUsd=102.48;
  data.todayCalls=81;
  CostV2 s{};
  s.base.meta=freshMeta(now);
  s.articles.todaySummarized={638,true};
  s.comparison.yesterdayPct={-8.4,true};
  s.sameCutoffYesterday.usd={4.17,true};
  s.sameCutoffYesterday.complete=true;
  s.evaluationDetail.acceptedPct={92.4,true};
  std::strcpy(s.evaluationDetail.coverage,"complete");
  s.evaluationDetail.coverageValid=true;
  s.evaluationDetail.accepted={462,true};
  s.evaluationDetail.evaluated={500,true};
  s.dayCount=14;
  for(int i=0;i<14;++i) {
    auto& row=s.days[i];
    std::snprintf(row.date,sizeof(row.date),"2026-12-%02d",12+i);
    row.usd={i==2?0.0:4.4,true};
    row.complete=i!=3;
  }
  RecordingCanvas card;
  cost(card,data,&s,{Page::Home,0,0,200},true);
  assert(card.main().value=="3.82"&&GlyphMask{}.heightOf(card.main())>=145);
  assert(card.hasPart("-8.4%")&&card.has("92.4%")&&card.has("462 / 500 件")&&card.hasPart("予算 200 USD"));
  assert(card.barsDrawn()>=12&&card.lastBaseline()==739);
  assert(card.has("API呼出")&&card.has("81 回"));
  const auto days=costDays(&s,dayIndex("2026-12-26"));
  assert(days[2].valid&&days[2].value==0&&!days[3].valid&&days[13].valid);
  assert(costDays(&s,dayIndex("2026-12-25"))[13].time==dayIndex("2026-12-24"));
  auto expensive=s;
  expensive.days[0].usd={1'000'000,true};
  expensive.days[1].complete=false;
  expensive.days[1].observed=true;
  RecordingCanvas scale;
  costBars(scale,&expensive,dayIndex("2026-12-26"),{680,218,535,228});
  const auto maximum=std::find_if(scale.texts.begin(),scale.texts.end(),[](const auto& text){
    return text.value=="1000000.00";
  });
  assert(maximum!=scale.texts.end()&&maximum->size==17);
  assert(maximum->x-home::advance(maximum->value,maximum->size)>=680);
  assert(scale.has("完了日集計")&&scale.has("最終観測額"));

  auto partial=s;
  partial.evaluationDetail.acceptedPct={99.,true};
  std::strcpy(partial.evaluationDetail.coverage,"partial");
  RecordingCanvas partialCard;
  cost(partialCard,data,&partial);
  assert(partialCard.has("観測内通過率")&&partialCard.has("92.4%")&&!partialCard.has("99.0%"));
  partial.evaluationDetail.coverageValid=false;
  RecordingCanvas unspecifiedCoverage;
  cost(unspecifiedCoverage,data,&partial,{Page::CostEvaluation});
  assert(unspecifiedCoverage.has("観測内通過率")&&unspecifiedCoverage.has("92.4")&&unspecifiedCoverage.has("%"));

  auto observed=s;
  observed.dayCount=0;
  RecordingCanvas collecting;
  cost(collecting,data,&observed);
  assert(collecting.hasPart("日別履歴を蓄積中")&&!collecting.hasPart("系列データ未取得"));
  observed.dayCount=1;
  observed.days[0].complete=false;
  observed.days[0].observed=true;
  RecordingCanvas first;
  cost(first,data,&observed);
  assert(first.hasPart("最終観測額")&&first.hasPart("未確定"));
  observed.days[0].usd={0,true};
  RecordingCanvas observedZero;
  cost(observedZero,data,&observed);
  assert(observedZero.hasPart("最終観測額")&&!observedZero.hasPart("日別履歴を蓄積中"));
  observed.dayCount=2;
  RecordingCanvas trend;
  cost(trend,data,&observed);
  assert(trend.hasPart("最終観測額"));

  // On-device service time is passed through Ui, independent of the weather frame.
  data.nowEpoch=0;
  auto basic=s;
  basic.evaluationDetail={};
  basic.articles.todaySummarized={317,true};
  basic.evaluation.today={1100,true};
  basic.evaluation.acceptedToday={457,true};
  std::strcpy(basic.base.date,"2026-12-26");
  const Ui basicCard{Page::Home,0,0,0,false,now};
  const Ui basicDetail{Page::CostEvaluation,0,0,0,false,now};
  RecordingCanvas currentBasic;
  cost(currentBasic,data,&basic,basicCard);
  assert(currentBasic.has("317 件")&&currentBasic.has("観測内通過率")&&currentBasic.has("41.5%"));
  assert(currentBasic.has("457 / 1100 件"));
  basic.base.meta.expiresAt=now-1;
  RecordingCanvas staleBasic;
  cost(staleBasic,data,&basic,basicDetail);
  assert(staleBasic.hasPart("317 件")&&staleBasic.has("41.5")&&staleBasic.has("%")&&staleBasic.hasPart("前回集計（更新待ち）"));
  RecordingCanvas staleCard;
  cost(staleCard,data,&basic,basicCard);
  assert(!staleCard.hasPart("-8.4%"));
  basic.evaluation.today={0,true};
  basic.evaluation.acceptedToday={0,true};
  basic.articles.todaySummarized={0,true};
  RecordingCanvas zeroBasic;
  cost(zeroBasic,data,&basic,basicCard);
  assert(zeroBasic.has("0 件")&&zeroBasic.has("評価集計未取得")&&!zeroBasic.has("0.0%"));
  std::strcpy(basic.base.date,"2026-12-25");
  RecordingCanvas previousDay;
  cost(previousDay,data,&basic,basicDetail);
  assert(!previousDay.hasPart("本日の処理記事　0 件")&&previousDay.hasPart("評価・処理の集計データ未取得"));
  basic.base.meta=freshMeta(now);
  RecordingCanvas wrongDate;
  cost(wrongDate,data,&basic,basicDetail);
  assert(!wrongDate.hasPart("本日の処理記事　0 件")&&wrongDate.hasPart("評価・処理の集計データ未取得"));
  basic.base.meta=freshMeta(stamp("2026-12-26T15:00:00Z"));
  std::strcpy(basic.base.date,"2026-12-27");
  basic.base.meta.observedAt=stamp("2026-12-26T14:59:59Z");
  RecordingCanvas midnight;
  const Ui midnightUi{Page::CostEvaluation,0,0,0,false,stamp("2026-12-26T15:00:00Z")};
  cost(midnight,data,&basic,midnightUi);
  assert(midnight.hasPart("評価・処理の集計データ未取得"));
  RecordingCanvas clockUnsynced;
  cost(clockUnsynced,data,&basic,{Page::CostEvaluation});
  assert(clockUnsynced.hasPart("評価・処理の集計データ未取得"));
  data.nowEpoch=now;

  data.todayUsd=.000001;
  RecordingCanvas tiny;
  cost(tiny,data,nullptr);
  assert(tiny.main().value=="<0.0001"&&!tiny.hasPart("予算")&&GlyphMask{}.heightOf(tiny.main())>=85);
  data.todayUsd=1000000;
  RecordingCanvas largest;
  cost(largest,data,nullptr);
  assert(largest.main().value=="1000000.00"&&GlyphMask{}.heightOf(largest.main())>=55&&largest.has("USD"));
  data.todayUsd=0;
  RecordingCanvas zero;
  cost(zero,data,&s,{},false);
  assert(zero.main().value=="0.00"&&zero.lastBaseline()==757);
  assert(serviceTap(SceneId::Cost,{},712,200).page==Page::CostHistory);
  assert(serviceTap(SceneId::Cost,{},90,600).page==Page::CostProviders);
  assert(serviceTap(SceneId::Cost,{},460,600).page==Page::CostEvaluation);
  assert(serviceTap(SceneId::Cost,{},820,600).action==TapAction::None);
  assert(serviceTap(SceneId::Cost,{Page::CostHistory},190,676).action==TapAction::Close);
  assert(serviceTap(SceneId::Cost,{Page::CostHistory},1050,676).page==Page::CostEvaluation);
  assert(serviceTap(SceneId::Journey,{},860,676).page==Page::JourneyLogger);
}

void infraTests(int64_t now) {
  MyInfraV2 data{};
  data.meta=freshMeta(now);
  data.checkedAt=now;
  data.serviceCount=data.total=8;
  const char* names[]={"Sifto","Linkrovia","GeoLogKit","Trendivis","Pixovue","追加A","追加B","休止中"};
  for(unsigned i=0;i<data.serviceCount;++i) {
    auto& row=data.services[i];
    std::strcpy(row.name,names[i]);
    std::strcpy(row.checkedAt,"2026-12-26T04:39:00Z");
    std::strcpy(row.expiresAt,"2026-12-26T04:44:00Z");
    row.checkedAtValid=row.expiresAtValid=true;
    row.state=MyInfraState::Ok;
  }
  data.services[1].state=MyInfraState::Unknown;
  auto& delayed=data.services[3];
  delayed.state=MyInfraState::Degraded;
  std::strcpy(delayed.reasonCode,"processing_delayed");
  delayed.reasonCodeValid=true;
  delayed.lagSeconds={1080,true};
  data.services[7].state=MyInfraState::Excluded;
  RecordingCanvas home;
  myInfra(home,&data,now);
  assert(home.main().value=="1"&&GlyphMask{}.heightOf(home.main())>=100);
  assert(home.has("Trendivis")&&home.has("処理遅延")&&home.has("18分"));
  assert(home.hasPart("監視対象 7 件"));
  const Hit row=serviceTap(SceneId::MyInfra,{},713,200,&data,now);
  assert(row.page==Page::MyInfraService&&row.index==3);
  assert(serviceTap(SceneId::MyInfra,{},713,249,&data,now).action==TapAction::None);
  const Hit next=serviceTap(SceneId::MyInfra,{},1170,95,&data,now);
  assert(next.action==TapAction::PageForward&&next.index==5);
  assert(serviceTap(SceneId::MyInfra,{Page::Home,5},1080,95,&data,now).action==TapAction::PageBack);
  assert(serviceTap(SceneId::MyInfra,{Page::Home,5},1170,95,&data,now).action==TapAction::None);
  assert(serviceTap(SceneId::MyInfra,{},107,600,&data,now).page==Page::MyInfraUnknown);
  RecordingCanvas unknown;
  myInfra(unknown,&data,now,{Page::MyInfraUnknown});
  assert(unknown.has("Linkrovia")&&!unknown.has("Trendivis"));
  RecordingCanvas detail;
  myInfra(detail,&data,now,{Page::MyInfraService,0,3});
  assert(detail.has("処理の遅れ")&&detail.has("18分"));
  delayed.state=MyInfraState::Ok;
  RecordingCanvas noAttention;
  myInfra(noAttention,&data,now);
  assert(noAttention.main().value=="0"&&noAttention.has("確認済み範囲で0件・未確認あり"));
  RecordingCanvas expired;
  myInfra(expired,&data,now+300);
  assert(expired.main().value=="--"&&expired.has("全件未確認"));
}

void rotationTests() {
  RotationView v{};
  v.profile=SmartProfile::Work;
  v.enabled=true;
  v.until="18:00";
  v.candidates={"自分のサービス","Sifto 利用コスト","マーケット","室内環境"};
  v.candidateCount=4;
  RecordingCanvas c;
  rotation(c,v);
  const auto height=GlyphMask{}.heightOf(c.main());
  assert(c.main().value==profileLabel(SmartProfile::Work)&&height>=145&&height<=155);
  assert(c.hasPart("次の切替")&&c.has("自動選択")&&c.has("優先"));
  assert(!c.has("閉じる")&&!c.has("適用"));
  assert(rotationTap(32,16)==TapAction::Close);
  assert(rotationTap(64,525)==TapAction::SelectProfile);
  assert(rotationTap(448,525)==TapAction::SelectDuration);
  assert(rotationTap(832,525)==TapAction::ToggleAutomatic);
  for(int x:{63,424,447,808,831,1192,1215})
    assert(rotationTap(x,600)==TapAction::None);
  for(int y:{524,703})
    assert(rotationTap(800,y)==TapAction::None);
}
}

int main() {
  const auto now=stamp("2026-12-26T04:41:00Z");
  journeyTests(now);
  altitudeTests(now);
  costTests(now);
  infraTests(now);
  rotationTests();
}
