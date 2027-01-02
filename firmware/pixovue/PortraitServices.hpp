#pragma once

// Included by PortraitScenes.hpp after the shared layout helpers.
namespace pixovue::portrait {
inline constexpr Rect serviceClose{edge,24,128,66};
inline constexpr Rect altitudeLink{right-255,1007,255,56};
inline constexpr Rect journeyMap{144,293,512,512};
inline Rect personalRow(int i,bool ambient,int count=5){
  if(!ambient)return {edge,218+i*90,width,83};
  const int stride=std::min(104,426/std::max(1,count));
  const int top=690+(426-count*stride)/2;
  return {edge,top+i*stride,width,stride-7};
}
inline void fact(Canvas& c,int y,std::string_view caption,std::string_view measure,
                 std::string_view note={},Color color=ink) {
  line(c,y);
  label(c,edge,y+38,267,caption,26,muted);
  label(c,right,y+38,width-283,measure,30,color,true);
  if(!note.empty())label(c,right,y+69,width,note,21,muted,true);
}
inline void journey(Canvas& c,const Data& d,const v2::JourneyV2* snapshot,v2::Ui ui={},
                    bool notification=false,bool dark=true) {
  (void)notification;
  using v2::Page;
  const bool fresh=snapshot&&v2::current(snapshot->base.meta,d.nowEpoch);
  const auto* extras=fresh&&snapshot->extrasValid?&snapshot->extras:nullptr;
  const auto* logger=extras&&extras->loggerValid?&extras->logger:nullptr;
  int64_t fix=0;
  if(logger&&logger->lastLocationValid)ambient::isoEpoch(logger->lastLocationAt,fix);
  const auto position=home::locationFreshness(d.nowEpoch,fix);
  const auto fixText=position.known?"最終測位 "+v2::localTime(fix):
    position.expired?"測位更新待ち":"最終測位未確認";
  const auto observed=d.journeyObserved.empty()?"集計取得時刻未確認":d.journeyObserved;
  const std::string unavailable=snapshot&&snapshot->locationConsent==home_services::Consent::NotGranted?
    "追加データの同意なし":snapshot&&!fresh?d.nowEpoch>0?"追加データの期限切れ":"時計未同期":"追加データ未取得";
  {auto style=Data{};style.theme=dark?Theme::Dark:Theme::Light;c.fill(observatory::palette(style).bg);}
  if(ui.page==Page::JourneyLogger){
    title(c,"移動の詳細　ロガー",logger&&logger->chargingStateValid?v2::charging(logger):"ロガー状態",true);
    centered(c,248,"ロガーの電池",31);
    value(c,edge,387,width,logger&&logger->batteryPct.valid?number(logger->batteryPct.value,1):"--","%",133);
    int row=0;
    const auto addReading=[&](bool available,std::string_view name,const std::string& reading){
      if(!available)return;
      fact(c,542+row++*90,name,reading);
    };
    fact(c,452,"最終測位",fixText);
    addReading(logger&&logger->accuracyM.valid,"測位精度",v2::quantity(logger?logger->accuracyM:v2::Optional<double>{}," m",1));
    addReading(logger&&logger->rsrpDbm.valid,"RSRP",v2::quantity(logger?logger->rsrpDbm:v2::Optional<double>{}," dBm",1));
    addReading(logger&&logger->rsrqDb.valid,"RSRQ",v2::quantity(logger?logger->rsrqDb:v2::Optional<double>{}," dB",1));
    addReading(logger&&logger->snrDb.valid,"SNR",v2::quantity(logger?logger->snrDb:v2::Optional<double>{}," dB",1));
    addReading(logger&&logger->locationSourceValid,"測位種別",logger?std::string(logger->locationSource):std::string{});
    if(!logger||(!logger->accuracyM.valid&&!logger->rsrpDbm.valid&&!logger->rsrqDb.valid&&
        !logger->snrDb.valid&&!logger->locationSourceValid)) {
      const bool consented=snapshot&&snapshot->locationConsent==home_services::Consent::Granted;
      const std::string_view missing=logger
        ?consented?"測位・通信の補助情報は未取得":"通信の補助情報は未取得"
        :std::string_view(unavailable);
      label(c,edge,560,width,missing,27,muted);
    }
    footer(c,"GeoLogKit　・　残時間の推定には電池の残量履歴が必要です");
    return;
  }
  if(ui.page==Page::JourneyHistory){
    title(c,"移動の詳細　7日間","完了6日と当日暫定（JST）",true);
    const int64_t day=d.nowEpoch>0?(d.nowEpoch+9*3600)/86400:-1;
    std::array<v2::PlotPoint,7> points{};
    if(extras&&day>0)for(size_t i=0;i<extras->dayCount;++i){
      const auto& item=extras->days[i];
      const auto date=v2::dayIndex(item.date);
      if(date<day-6||date>day)continue;
      const bool valid=item.distanceKm.valid&&(item.status==home_services::Freshness::Fresh||
        (date==day&&item.status==home_services::Freshness::Partial));
      points[size_t(date-day+6)]={date,item.distanceKm.value,valid,date!=day};
    }
    label(c,edge,264,width,"日別の有効移動距離（km）",32,ink);
    v2::plot(c,points.data(),points.size(),{{118,325,619,365}},day-6,day,normal,
      [](int64_t date){return v2::dayLabel(date,true);});
    column(c,tile(0,3,796,180),"本日・暫定",points[6].valid?number(points[6].value,1)+" km":"未確認",
         extras?"空白は未取得":unavailable);
    column(c,tile(1,3,796,180),"前日",points[5].valid?number(points[5].value,1)+" km":"未確認","完了日");
    column(c,tile(2,3,796,180),"今回の集計",extras?v2::quantity(extras->validPoints," 点"):"未確認","有効点数");
    footer(c,"GeoLogKit / 当日0時（JST）から集計");
    return;
  }
  const bool detail=ui.page==Page::JourneyMap;
  title(c,detail?"移動の詳細　軌跡":"今日の移動",detail?fixText:d.journey.empty()?observed:d.journey,detail);
  const std::string_view status=extras&&extras->distanceStatusValid?extras->distanceStatus:"";
  const bool valid=d.journeyDistanceValid&&std::isfinite(d.journeyDistanceKm)&&status!="no_fix"&&status!="unknown";
  if(detail){
    label(c,edge,242,width,position.known&&!d.journey.empty()?home::locationTitle(d.journey,position):observed,32,ink);
  }else{
    value(c,edge,337,width,valid?number(d.journeyDistanceKm,1):"--","km",179);
  }
  const auto map=detail?journeyMap:Rect{172,374,456,456};
  panel(c,map,rgb(0x172f3a));
  const auto rendered=v2::route(c,d,{map.x,map.y,map.w,map.h});
  if(!rendered.map&&!rendered.points)c.text(400,map.y+map.h/2+15,32,
    status=="no_fix"||d.journeyRouteStatus=="insufficient"?"有効な移動区間なし":"地図・軌跡未取得",muted,false,true);
  if(detail){
    label(c,edge,865,width,rendered.map?"有効移動区間　・　空白は未測位":
      rendered.points?"地図未取得　・　軌跡の模式図":"表示できる移動区間なし",26);
    label(c,edge,920,width,extras?"有効点数 "+v2::quantity(extras->validPoints," 点")+"　・　区間 "+v2::quantity(extras->acceptedSegments):
      unavailable,27,ink);
    label(c,edge,970,width,extras&&extras->maxSpeedMps.valid?"最高速度 "+number(extras->maxSpeedMps.value*3.6,1)+" km/h":observed,25);
    controls::button(c,controls::palette(dark),altitudeLink,"標高の詳細",false);
  }else{
    const bool movingKnown=extras&&extras->movingSeconds.valid;
    const bool speedKnown=extras&&extras->averageSpeedMps.valid;
    const bool batteryKnown=logger&&logger->batteryPct.valid;
    column(c,detailTile(0,3),"移動時間",movingKnown?v2::duration(extras->movingSeconds):"--",
         extras&&extras->stoppedSeconds.valid?"停止 "+v2::duration(extras->stoppedSeconds):"");
    column(c,detailTile(1,3),"平均速度",extras&&extras->averageSpeedMps.valid?
         number(extras->averageSpeedMps.value*3.6,1)+" km/h":"--",speedKnown?"提供元の集計":"");
    column(c,detailTile(2,3),"ロガーの電池",batteryKnown?v2::quantity(logger->batteryPct,"%",0):"--",
         logger&&logger->chargingStateValid?v2::charging(logger):"");
    const bool optionalMissing=!movingKnown||!speedKnown||!batteryKnown;
    centered(c,1134,fixText+"　・　"+(optionalMissing?"補助データ一部未取得":observed),24);
  }
  auto credit=d.journey.empty()?std::string("GeoLogKit　・　当日0時（JST）から集計"):"GeoLogKit　・　"+std::string(v2::geoLocality);
  if(rendered.map)credit+="\n"+std::string(v2::geoCredit);
  footer(c,credit);
}
inline void journeyAltitude(Canvas& c,const v2::ElevationProfile* profile,v2::Ui ui={},bool notification=false,bool dark=true) {
  (void)notification;
  const bool allowed=v2::altitudeAvailable(profile,ui);
  const int index=v2::altitudeBasis(allowed?profile:nullptr,ui.selected);
  constexpr std::string_view names[]={"楕円体高","標高","地形標高"};
  const auto basis=names[index-1];
  {auto style=Data{};style.theme=dark?Theme::Dark:Theme::Light;c.fill(observatory::palette(style).bg);}
  title(c,"移動の詳細　標高",profile&&profile->date[0]?profile->date:"対象日未確認",true);
  const size_t count=allowed?std::min<size_t>(profile->count,std::size(profile->samples)):0;
  std::array<v2::PlotPoint,96> points{};
  double highest=-INFINITY;
  int64_t start=0,end=0;
  unsigned gaps=0;
  bool prior=false;
  for(size_t i=0;i<count;++i){
    const auto& sample=profile->samples[i];
    const auto ref=sample.altitudeReference;
    const auto reading=index==3?sample.terrainElevationM:sample.altitudeM;
    const bool matches=index==3||(index==1?ref==decltype(ref)::Ellipsoid:ref==decltype(ref)::Orthometric);
    const bool valid=sample.atValid&&sample.at>end&&sample.at<=ui.nowEpoch&&matches&&
      (index==3?sample.terrainValid:sample.valid)&&std::isfinite(reading);
    points[i]={sample.at,reading,valid,!sample.breakBefore};
    if(!valid){prior=false;continue;}
    if(start&&(!prior||sample.breakBefore))++gaps;
    if(!start)start=sample.at;
    end=sample.at;highest=std::max(highest,double(reading));prior=true;
  }
  const bool valid=std::isfinite(highest);
  centered(c,236,valid?"有効点の最高高度":!ui.elevationEnabled?"標高データを設定で有効化":
    profile&&profile->consent==home_services::Consent::NotGranted?"標高データの同意なし":"選択基準の標高データ未取得",29);
  value(c,edge,366,width,valid?number(highest,std::trunc(highest)==highest?0:1):"--","m",117);
  centered(c,442,basis,32,info);
  v2::plot(c,points.data(),count,{{117,511,621,269}},start==end?start-30:start,start==end?end+30:end,
    normal,[](int64_t t){return v2::localTime(t);},true);
  column(c,detailTile(0,3),"高度の基準",basis,allowed?"タップして切替":"基準別のデータ未取得");
  column(c,detailTile(1,3),"欠測区間",valid?std::to_string(gaps)+" 区間":"未確認","空白は補間しません");
  column(c,detailTile(2,3),"上昇・下降",allowed?v2::quantity(profile->ascentM," m")+" / "+v2::quantity(profile->descentM," m"):
       "未確認","提供元の算出値");
  footer(c,std::string("GeoLogKit　・　")+(profile&&profile->terrainSourceValid?profile->terrainSource:"高度の基準別に表示"));
}
inline void cost(Canvas& c,const Data& d,const v2::CostV2* snapshot,v2::Ui ui={},bool notification=false,bool dark=true) {
  (void)notification;
  using v2::Page;
  using v2::quantity;
  using v2::amount;
  const bool valid=d.costValid&&std::isfinite(d.todayUsd)&&d.todayUsd>=0;
  bool sourceStale=false;
  const v2::CostV2* source=nullptr;
  if(snapshot&&d.nowEpoch>0){
    const auto& meta=snapshot->base.meta;
    const int64_t today=(d.nowEpoch+9*3600)/86400;
    const int64_t observedDay=v2::dayIndex(snapshot->base.date);
    const bool sameDay=meta.available&&observedDay==today&&meta.observedAt>0&&meta.observedAt<=d.nowEpoch&&
      meta.fetchedAt>0&&meta.fetchedAt<=d.nowEpoch&&d.nowEpoch-meta.observedAt<=3600&&d.nowEpoch-meta.fetchedAt<=3600;
    if(v2::current(meta,d.nowEpoch)||sameDay){source=snapshot;sourceStale=!v2::current(meta,d.nowEpoch);}
  }
  const auto asOf=source&&source->asOfValid?v2::localTime(source->asOf)+" 集計":
    d.costObserved.empty()?"集計時刻未確認":d.costObserved;
  const auto scope=source&&source->executionScopeValid?source->executionScope:"対象範囲未確認";
  const int64_t day=d.nowEpoch>0?(d.nowEpoch+9*3600)/86400:v2::dayIndex(d.costDate.c_str());
  using home_services::Optional;
  const auto previous=valid&&source&&!sourceStale&&source->sameCutoffYesterday.complete&&source->sameCutoffYesterday.usd.valid&&
    source->sameCutoffYesterday.usd.value>0?source->comparison.yesterdayPct:Optional<double>{};
  const auto week=valid&&source&&!sourceStale&&source->sameCutoff7d.complete&&source->sameCutoff7d.usd.valid&&
    source->sameCutoff7d.usd.value>0?source->comparison.sevenDayMeanPct:Optional<double>{};
  const bool evaluation=source&&source->evaluationDetail.evaluated.valid&&
    source->evaluationDetail.evaluated.value>0&&source->evaluationDetail.accepted.valid&&
    source->evaluationDetail.accepted.value<=source->evaluationDetail.evaluated.value&&source->evaluationDetail.acceptedPct.valid;
  const bool hasExtendedCounts=source&&source->evaluationDetail.accepted.valid&&source->evaluationDetail.evaluated.valid&&
    source->evaluationDetail.evaluated.value>0&&source->evaluationDetail.accepted.value<=source->evaluationDetail.evaluated.value;
  const auto observedAccepted=hasExtendedCounts?source->evaluationDetail.accepted:source?source->evaluation.acceptedToday:Optional<uint32_t>{};
  const auto observedEvaluated=hasExtendedCounts?source->evaluationDetail.evaluated:source?source->evaluation.today:Optional<uint32_t>{};
  const bool observedEvaluation=observedEvaluated.valid&&observedEvaluated.value>0&&observedAccepted.valid&&
    observedAccepted.value<=observedEvaluated.value;
  const double observedRate=observedEvaluation?100.0*observedAccepted.value/observedEvaluated.value:0;
  const auto evaluationCounts=observedEvaluation?quantity(observedAccepted)+" / "+quantity(observedEvaluated," 件"):std::string("評価集計未取得");
  const auto evaluationNote=evaluation?"完全な評価期間":observedEvaluation?"観測内の比率。母集団の完全性は未提供":"通過件数と評価対象数が必要";
  const auto evaluationRate=evaluation?quantity(source->evaluationDetail.acceptedPct,"%",1):
    observedEvaluation?number(observedRate,1)+"%":std::string("未算出");
  const auto evaluationCaption=evaluation?"評価通過率":observedEvaluation?"観測内通過率":"評価通過率";
  const auto today=source?source->articles.todaySummarized:Optional<uint32_t>{};
  const auto subtitle=asOf+"　・　"+scope+(sourceStale?"　・　前回集計（更新待ち）":"");
  home::background(c,Tone::Finance,dark);
  if(ui.page==Page::CostProviders){
    title(c,"Sifto プロバイダー別費用",subtitle,true);
    label(c,edge,236,width,source?v2::coverage(source->coverage):"内訳未取得",30);
    if(source)for(size_t i=0;i<std::min<size_t>(source->providerCount,std::size(source->providers));++i){
      const auto& row=source->providers[i];
      fact(c,274+int(i)*91,std::string_view(row.provider)=="other"?"その他":row.provider,amount(row.usd),
           quantity(row.calls," 回")+"　・　"+quantity(row.articles," 記事"));
    }
    if(valid)label(c,edge,1077,width,"今日 "+std::to_string(d.todayCalls)+" 回　・　今月 "+std::to_string(d.monthCalls)+" 回",25);
  }else if(ui.page==Page::CostEvaluation){
    title(c,"Sifto 評価と処理",subtitle,true);
    if(source){
      const auto& e=source->evaluationDetail;
      fact(c,230,"今日の処理記事",quantity(today," 件"));
      fact(c,328,"今月の処理記事",quantity(source->articles.monthSummarized," 件"));
      fact(c,426,"費用／記事",amount(source->articleCost.usdPerArticle));
      fact(c,524,evaluation?"評価の通過率":observedEvaluation?"観測内通過率":"評価の通過率",evaluationRate,
           evaluationCounts+"　・　"+evaluationNote);
      fact(c,622,"評価期間と評価版",e.from[0]?v2::localTime(e.from,true)+" ～ "+v2::localTime(e.to,true):"未確認",e.judgeVersion);
      fact(c,720,"factsトークン／記事",quantity(e.factsTokensPerArticle," tokens",1));
      fact(c,818,"処理待ち",quantity(source->operations.backlog," 件"),
           source->operations.lastSuccessAt[0]?"最終成功 "+v2::localTime(source->operations.lastSuccessAt,true):"最終成功未確認");
      for(size_t i=0;!sourceStale&&i<source->alertCount;++i)if(source->criticalAlerts[i].state==v2::CostV2::AlertState::Active){
        paragraph(c,edge,954,25,width,3,std::string("要確認　")+source->criticalAlerts[i].reason,caution);
        break;
      }
    }else label(c,edge,378,width,"評価・処理の集計データ未取得",32);
  }else {
    const bool detail=ui.page==Page::CostHistory;
    if(detail)title(c,"Sifto 支出推移",subtitle,true);
    else featureHeader(c,"Sifto 利用コスト");
    if(detail){
      centered(c,242,"本日の推定費用",30);
      value(c,edge,404,width,valid?v2::usd(d.todayUsd):"--","USD",146);
      centered(c,474,"前日同時刻比　"+v2::signedPercent(previous),30,info);
      v2::costTrend(c,d,source,day,{110,601,625,196},552,true,29);
    }else{
      label(c,48,212,410,"本日の推定費用",34,muted);
      label(c,752,212,270,sourceStale?"前回集計":asOf,24,muted,true);
      const std::string estimate=valid?v2::usd(d.todayUsd):"--";
      if(valid&&measure(estimate,182)+measure("USD",62)+16>704){
        featureValue(c,48,355,704,estimate,{},162,0,ink,info);
        c.text(48,422,48,"USD",info);
      }else featureValue(c,48,419,704,estimate,"USD",207,62,ink,info);
      label(c,48,497,704,"前日同時刻比　"+v2::signedPercent(previous),32,info);
      c.alphaRect(48,558,704,1,muted,48);
      v2::costTrend(c,d,source,day,{122,680,601,220},627,true,29);
    }
    if(detail){
      const auto projection=source&&!sourceStale&&source->monthProjection.complete&&source->monthProjection.basisValid&&
        std::string_view(source->monthProjection.basis)=="confirmed_plus_7d_average"?source->monthProjection.usd:Optional<double>{};
      column(c,detailTile(0,3),"前日同時刻比",v2::signedPercent(previous),
           source?amount(source->sameCutoffYesterday.usd):"比較対象未取得");
      column(c,detailTile(1,3),"7日平均の同時刻比",v2::signedPercent(week),
           source?amount(source->sameCutoff7d.usd):"比較対象未取得");
      column(c,detailTile(2,3),"月末見込み",amount(projection),
           projection.valid?"今月確定分と7日平均":"完了日の実績が必要");
    }else{
      const bool budget=valid&&ui.costBudgetUsd>0&&std::isfinite(d.monthUsd)&&d.monthUsd>=0;
      column(c,costMetric(0),"今月の累計",valid?v2::usd(d.monthUsd)+" USD":"未取得",
           budget?"予算 "+std::to_string(ui.costBudgetUsd)+" USD　"+number(d.monthUsd*100/ui.costBudgetUsd)+"%":"プロバイダー別費用");
      column(c,costMetric(1),"本日の処理記事",quantity(today," 件"),today.valid?"完了記事":
           valid?std::to_string(d.todayCalls)+" 回のAPI呼び出し":"未取得");
      column(c,costMetric(2),evaluationCaption,evaluationRate,
           evaluationCounts);
    }
  }
  if(ui.page==Page::Home)featureFooter(c,source?"Sifto 推定値　／　"+v2::coverage(source->coverage)+
    (sourceStale?"　・　前回集計（更新待ち）":"　・　請求は明細を参照"):
    "Sifto　・　API呼び出し回数と推定費用");
  else footer(c,source?"Sifto　・　利用記録による推定　・　"+v2::coverage(source->coverage)+"　・　請求は請求明細を参照":
    "Sifto　・　API呼び出し回数と推定費用");
}
inline void myInfra(Canvas& c,const v2::MyInfraV2* data,int64_t now,v2::Ui ui={},
                    bool notification=false,bool dark=true) {
  (void)notification;
  using v2::Page;
  const auto view=v2::infraRows(data,now,ui.page);
  const bool ambient=ui.page==Page::Home;
  const int known=view.attention+view.normal,total=known+view.unknown;
  const auto p=controls::palette(dark);
  const auto summary=data?(view.fresh?"集計 "+v2::localTime(data->checkedAt,true):
    now>0?"集計の期限切れ":"時計未同期"):"サービス集計未取得";
  {auto style=Data{};style.theme=dark?Theme::Dark:Theme::Light;c.fill(observatory::palette(style).bg);}
  if(ui.page==Page::MyInfraService){
    title(c,"サービスの詳細",summary,true);
    if(data&&ui.selected<data->serviceCount&&ui.selected<std::size(data->services)){
      const auto& item=data->services[ui.selected];
      const auto state=view.states[ui.selected];
      paragraph(c,edge,266,45,width,2,item.name,ink);
      fact(c,391,"サービスの状態",v2::infraLabel(state,item),{},v2::infraColor(state));
      fact(c,495,"確認内容",v2::entryReason(item,state,now,view.fresh));
      fact(c,599,"最終報告",item.checkedAtValid?v2::localTime(item.checkedAt,true):"未確認","JST");
      fact(c,703,"報告の有効期限",item.expiresAtValid?v2::localTime(item.expiresAt,true):"未確認","JST");
      fact(c,807,"処理の遅れ",state!=home_services::MyInfraState::Unknown?v2::duration(item.lagSeconds):"未確認");
    }else label(c,edge,430,width,"サービス詳細未取得",35);
  }else{
    title(c,ambient?"自分のサービス":ui.page==Page::MyInfraAttention?"要確認のサービス":
      ui.page==Page::MyInfraNormal?"正常のサービス":"未確認のサービス",summary,!ambient);
    const auto summaryColumn=[&](int i){return tile(i,3,511,145);};
    if(ambient){
      centered(c,211,"要確認のサービス　・　監視対象 "+std::to_string(total)+" 件",28);
      value(c,edge,371,width,known?std::to_string(view.attention):"--","件",159,view.attention?caution:ink);
      centered(c,433,known?view.attention?"遅延・機能低下・障害":view.unknown?
        "確認済み範囲で0件・未確認あり":"全対象が正常":total?"全件未確認":"監視対象未確認",27);
      column(c,summaryColumn(0),"正常",data?v2::infraCount(view.normal):"未確認","監視対象のうち",normal);
      column(c,summaryColumn(1),"要確認",known?v2::infraCount(view.attention):"未確認","遅延・機能低下・障害",caution);
      column(c,summaryColumn(2),"未確認",data?v2::infraCount(view.unknown):"未確認","期限切れ・未報告を含む");
    }
    const int first=v2::infraStart(ui,view),n=v2::infraPageSize(ui.page);
    if(!view.size)label(c,edge,ambient?560:401,width,view.fresh?"該当サービスなし":"一覧未取得",31);
    if(data)for(int i=0;i<n&&first+i<view.size;++i){
      const int index=view.indices[first+i];
      const auto& item=data->services[index];
      const auto state=view.states[index];
      const auto r=personalRow(i,ambient,std::min(n,int(view.size)-first));
      const int offset=ambient?(r.h-62)/2:0;
      if(ambient)line(c,r.y);
      else panel(c,r,p.panel);
      c.circle({edge+17,r.y+offset+25},6,v2::infraColor(state));
      label(c,edge+33,r.y+offset+33,430,item.name,27,ink);
      label(c,right-12,r.y+offset+33,252,v2::infraLabel(state,item),26,v2::infraColor(state),true);
      label(c,edge+33,r.y+offset+(ambient?57:66),width-45,v2::entryReason(item,state,now,view.fresh),20);
    }
    if(first>0)controls::button(c,p,pageBack,"前へ",false);
    if(first+n<view.size)controls::button(c,p,pageNext,"次へ",false);
  }
  footer(c,"Pixovue　・　許可済みサービスの読み取り専用集計");
}
inline v2::Hit serviceTap(SceneId scene,v2::Ui ui,int x,int y,const v2::MyInfraV2* infra=nullptr,
                         int64_t now=0,const v2::ElevationProfile* elevation=nullptr) {
  using v2::Page;
  using v2::TapAction;
  if(ui.page!=Page::Home&&serviceClose.contains(x,y))return {TapAction::Close};
  int column=-1;
  for(int i=0;i<3;++i)if(detailTile(i,3).contains(x,y))column=i;
  if(scene==SceneId::Journey){
    if(ui.page==Page::JourneyMap&&altitudeLink.contains(x,y))return {TapAction::Open,Page::JourneyAltitude};
    if(ui.page==Page::JourneyAltitude&&column==0&&v2::altitudeAvailable(elevation,ui))
      return {TapAction::Open,Page::JourneyAltitude,static_cast<uint8_t>(v2::altitudeBasis(elevation,ui.selected)%3+1)};
    if(ui.page!=Page::Home)return {};
    if(primaryTap.contains(x,y))return {TapAction::Open,Page::JourneyMap};
    if(column==0)return {TapAction::Open,Page::JourneyHistory};
    if(column==2)return {TapAction::Open,Page::JourneyLogger};
  }else if(scene==SceneId::Cost&&ui.page==Page::Home){
    column=-1;
    for(int i=0;i<3;++i)if(costMetric(i).contains(x,y))column=i;
    if(costPrimary.contains(x,y))return {TapAction::Open,Page::CostHistory};
    if(column==0)return {TapAction::Open,Page::CostProviders};
    if(column>0)return {TapAction::Open,Page::CostEvaluation};
  }else if(scene==SceneId::MyInfra&&(v2::infraList(ui.page)||ui.page==Page::Home)){
    const auto view=v2::infraRows(infra,now,ui.page);
    if(ui.page==Page::Home){
      column=-1;
      for(int i=0;i<3;++i)if(tile(i,3,511,145).contains(x,y))column=i;
    }
    const int first=v2::infraStart(ui,view),n=v2::infraPageSize(ui.page);
    if(first>0&&pageBack.contains(x,y))return {TapAction::PageBack,ui.page,static_cast<uint8_t>(first-n)};
    if(first+n<view.size&&pageNext.contains(x,y))return {TapAction::PageForward,ui.page,static_cast<uint8_t>(first+n)};
    for(int i=0;i<n&&first+i<view.size;++i)if(personalRow(i,ui.page==Page::Home,std::min(n,int(view.size)-first)).contains(x,y))
      return {TapAction::Open,Page::MyInfraService,view.indices[first+i]};
    if(ui.page==Page::Home){
      if(column==0)return {TapAction::Open,Page::MyInfraNormal};
      if(column==2)return {TapAction::Open,Page::MyInfraUnknown};
      if(column==1||Rect{edge,174,width,276}.contains(x,y))return {TapAction::Open,Page::MyInfraAttention};
    }
  }
  return {};
}
} // namespace pixovue::portrait
