#pragma once

// Included by PortraitScenes.hpp after the shared layout helpers.
namespace pixovue::portrait {
inline constexpr Rect serviceClose{edge,24,128,66};
inline constexpr Rect altitudeLink{right-255,1007,255,56};
inline constexpr Rect journeyMap{48,191,704,640};
inline Rect personalRow(int i,bool ambient,int count=5){
  if(!ambient)return {48,609+i*47,704,45};
  const int stride=std::min(104,426/std::max(1,count));
  const int top=690+(426-count*stride)/2;
  return {edge,top+i*stride,width,stride-7};
}
inline void fact(Canvas& c,int y,std::string_view caption,std::string_view measure,
                 std::string_view note={},Color color=ink,int valueSize=30) {
  line(c,y);
  label(c,edge,y+38,267,caption,26,muted);
  label(c,right,y+38,width-283,measure,valueSize,color,true);
  if(!note.empty())label(c,right,y+69,width,note,21,muted,true);
}
inline void journey(Canvas& c,const Data& d,const v2::JourneyV2* snapshot,v2::Ui ui={},
                    bool notification=false,bool dark=true) {
  (void)notification;
  using v2::Page;
  const auto now=v2::serviceNow(d,ui);
  const bool fresh=snapshot&&v2::current(snapshot->base.meta,now);
  const auto* extras=fresh&&snapshot->extrasValid?&snapshot->extras:nullptr;
  const auto* logger=extras&&extras->loggerValid?&extras->logger:nullptr;
  int64_t fix=0;
  if(logger&&logger->lastLocationValid)ambient::isoEpoch(logger->lastLocationAt,fix);
  const auto position=home::locationFreshness(now,fix);
  const auto fixText=position.known?"最終測位 "+v2::localTime(fix):
    position.expired?"測位更新待ち":"最終測位未確認";
  const auto observed=d.journeyObserved.empty()?"集計取得時刻未確認":d.journeyObserved;
  const std::string unavailable=snapshot&&snapshot->locationConsent==home_services::Consent::NotGranted?
    "追加データの同意なし":snapshot&&!fresh?now>0?"追加データの期限切れ":"時計未同期":"追加データ未取得";
  {auto style=Data{};style.theme=dark?Theme::Dark:Theme::Light;c.fill(observatory::palette(style).bg);}
  if(ui.page==Page::JourneyLogger){
    title(c,"移動の詳細　ロガー",logger&&logger->chargingStateValid?v2::charging(logger):"ロガー状態",true);
    featureValue(c,48,350,704,logger&&logger->batteryPct.valid?number(logger->batteryPct.value,1):"--",
                 "%",165,45,ink,muted);
    label(c,48,397,704,"ロガー電池残量",29,muted);
    const auto accuracy=logger?v2::quantity(logger->accuracyM," m",1):"未確認";
    const auto rsrp=logger?v2::quantity(logger->rsrpDbm," dBm",1):"未確認";
    const auto rsrq=logger?v2::quantity(logger->rsrqDb," dB",1):"未確認";
    const auto snr=logger?v2::quantity(logger->snrDb," dB",1):"未確認";
    const std::string_view locationType=logger&&logger->locationSourceValid?
      std::string_view(logger->locationSource)=="gnss"?"GNSS":logger->locationSource:"未確認";
    v2::monitorRow(c,{48,470,704,86},"測位精度",accuracy);
    v2::monitorRow(c,{48,561,704,86},"RSRP",rsrp);
    v2::monitorRow(c,{48,652,704,86},"RSRQ",rsrq);
    v2::monitorRow(c,{48,743,704,86},"SNR",snr);
    v2::monitorRow(c,{48,834,704,86},"測位元",locationType);
    label(c,48,951,704,fixText+"　・　"+observed,22,muted);
    label(c,48,1001,704,logger?"残時間の推定には残量履歴が必要です":unavailable,21,muted);
    v2::serviceNav(c,{"前へ","戻る","次へ"},true);
    featureFooter(c,"GeoLogKit　・　ロガーの状態");
    return;
  }
  if(ui.page==Page::JourneyHistory){
    title(c,"移動の詳細　7日間","完了6日と当日暫定（JST）",true);
    const int64_t day=now>0?(now+9*3600)/86400:-1;
    std::array<v2::PlotPoint,7> points{};
    if(extras&&day>0)for(size_t i=0;i<extras->dayCount;++i){
      const auto& item=extras->days[i];
      const auto date=v2::dayIndex(item.date);
      if(date<day-6||date>day)continue;
      const bool valid=item.distanceKm.valid&&(item.status==home_services::Freshness::Fresh||
        (date==day&&item.status==home_services::Freshness::Partial));
      points[size_t(date-day+6)]={date,item.distanceKm.value,valid,date!=day};
    }
    label(c,48,200,704,"日別の有効移動距離（km）",29,ink);
    v2::journeyBars(c,points,day,{48,244,704,510});
    column(c,tile(0,3,796,180),"本日・暫定",points[6].valid?number(points[6].value,1)+" km":"未確認",
         extras?"空白は未取得":unavailable);
    column(c,tile(1,3,796,180),"前日",points[5].valid?number(points[5].value,1)+" km":"未確認","完了日");
    column(c,tile(2,3,796,180),"今回の集計",extras?v2::quantity(extras->validPoints," 点"):"未確認","有効点数");
    v2::serviceNav(c,{"前へ","戻る","次へ"},true);
    featureFooter(c,"GeoLogKit / 当日0時（JST）から集計");
    return;
  }
  const bool detail=ui.page==Page::JourneyMap;
  if(detail)title(c,"移動の詳細　軌跡",fixText,true);
  else observatory::header(c,observatory::palette(dark),true,"移動",
    std::string("GeoLogKit　・　今日の移動　・　")+(d.journey.empty()?observed:home::locationTitle(d.journey,position)));
  const std::string_view status=extras&&extras->distanceStatusValid?extras->distanceStatus:"";
  const bool valid=d.journeyDistanceValid&&std::isfinite(d.journeyDistanceKm)&&status!="no_fix"&&status!="unknown";
  if(detail){
    label(c,48,173,704,position.known&&!d.journey.empty()?home::locationTitle(d.journey,position):observed,23,muted);
  }else{
    label(c,48,192,704,valid?"今日の距離":status=="no_fix"?"有効な測位なし":"今日の距離は未確認",28,muted);
    featureValue(c,48,355,704,valid?number(d.journeyDistanceKm,1):"--","km",179,54,ink,muted);
  }
  const auto map=detail?journeyMap:Rect{48,398,704,390};
  panel(c,map,rgb(0x172f3a));
  const auto rendered=v2::route(c,d,{map.x,map.y,map.w,map.h});
  if(!rendered.map&&!rendered.points)c.text(400,map.y+map.h/2+15,32,
    status=="no_fix"||d.journeyRouteStatus=="insufficient"?"有効な移動区間なし":"地図・軌跡未取得",muted,false,true);
  if(detail){
    v2::monitorMetric(c,48,882,335,"有効点数",extras?v2::quantity(extras->validPoints," 点"):"未確認");
    v2::monitorMetric(c,405,882,335,"区間",extras?v2::quantity(extras->acceptedSegments," 区間"):"未確認");
    label(c,48,989,704,rendered.map?"空白は未測位":
      rendered.points?"地図未取得　・　軌跡の模式図":"表示できる移動区間なし",22);
    controls::button(c,controls::palette(dark),altitudeLink,"標高の詳細",false);
    v2::serviceNav(c,{"前へ","戻る","次へ"},true);
  }else{
    v2::monitorMetric(c,48,847,340,"移動時間",extras?v2::duration(extras->movingSeconds):"未確認");
    v2::monitorMetric(c,410,847,342,"停止時間",extras?v2::duration(extras->stoppedSeconds):"未確認");
    v2::monitorMetric(c,48,956,340,"平均速度",extras&&extras->averageSpeedMps.valid?
      number(extras->averageSpeedMps.value*3.6,1)+" km/h":"未確認");
    v2::monitorMetric(c,410,956,342,"最高速度",extras&&extras->maxSpeedMps.valid?
      number(extras->maxSpeedMps.value*3.6,1)+" km/h":"未確認");
    label(c,48,1062,704,fixText+"　・　"+(extras?observed:unavailable),20,muted);
    v2::serviceNav(c,{"地図","履歴","ロガー","標高"},true);
  }
  auto credit=d.journey.empty()?std::string("GeoLogKit　・　当日0時（JST）から集計"):"GeoLogKit　・　"+std::string(v2::geoLocality);
  if(rendered.map)credit=ui.syntheticJourneyMap?"GeoLogKit　・　Natural Earth の合成参考図":
    credit+"\n"+std::string(v2::geoCredit);
  featureFooter(c,credit);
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
  label(c,48,198,704,valid?"標高　・　欠測区間は切断":!ui.elevationEnabled?"標高データを設定で有効化":
    profile&&profile->consent==home_services::Consent::NotGranted?"標高データの同意なし":"選択基準の標高データ未取得",29);
  if(valid){
    label(c,752,235,280,"最高 "+number(highest,std::trunc(highest)==highest?0:1)+" m",24,muted,true);
    v2::plot(c,points.data(),count,{{117,264,619,531}},start==end?start-30:start,start==end?end+30:end,
      normal,[](int64_t t){return v2::localTime(t);});
  }
  column(c,detailTile(0,3),"高度の基準",basis,allowed?"タップして切替":"基準別のデータ未取得");
  column(c,detailTile(1,3),"欠測区間",valid?std::to_string(gaps)+" 区間":"未確認","空白は補間しません");
  column(c,detailTile(2,3),"上昇・下降",allowed?v2::quantity(profile->ascentM," m")+" / "+v2::quantity(profile->descentM," m"):
       "未確認","提供元の算出値");
  v2::serviceNav(c,{"前へ","戻る","次へ"},true);
  featureFooter(c,std::string("GeoLogKit　・　")+(profile&&profile->terrainSourceValid?profile->terrainSource:"高度の基準別に表示"));
}
inline void cost(Canvas& c,const Data& d,const v2::CostV2* snapshot,v2::Ui ui={},bool notification=false,bool dark=true) {
  (void)notification;
  using v2::Page;
  using v2::quantity;
  using v2::amount;
  const bool valid=d.costValid&&std::isfinite(d.todayUsd)&&d.todayUsd>=0;
  const auto now=v2::serviceNow(d,ui);
  const auto* source=v2::costSource(snapshot,now);
  const bool sourceStale=source&&!v2::current(source->base.meta,now);
  const auto asOf=source&&source->asOfValid?v2::localTime(source->asOf)+" 集計":
    d.costObserved.empty()?"集計時刻未確認":d.costObserved;
  const auto scope=source&&source->executionScopeValid?source->executionScope:"対象範囲未確認";
  const int64_t day=now>0?(now+9*3600)/86400:v2::dayIndex(d.costDate.c_str());
  using home_services::Optional;
  const auto previous=valid&&source&&!sourceStale&&source->sameCutoffYesterday.complete&&source->sameCutoffYesterday.usd.valid&&
    source->sameCutoffYesterday.usd.value>0?source->comparison.yesterdayPct:Optional<double>{};
  const auto week=valid&&source&&!sourceStale&&source->sameCutoff7d.complete&&source->sameCutoff7d.usd.valid&&
    source->sameCutoff7d.usd.value>0?source->comparison.sevenDayMeanPct:Optional<double>{};
  const auto evaluation=v2::costEvaluation(source);
  const bool observedEvaluation=evaluation.rate.valid&&!evaluation.complete;
  const auto evaluationCounts=v2::costEvaluationCounts(evaluation);
  const auto evaluationRate=evaluation.rate.valid?quantity(evaluation.rate,"%",1):std::string("未算出");
  const auto evaluationCaption=observedEvaluation?"観測内通過率":"評価通過率";
  const auto today=source?source->articles.todaySummarized:Optional<uint32_t>{};
  const auto subtitle=asOf+"　・　"+scope+(sourceStale?"　・　前回集計（更新待ち）":"");
  const bool monthValid=valid&&std::isfinite(d.monthUsd)&&d.monthUsd>=0;
  const std::string monthCost=monthValid?v2::usd(d.monthUsd)+" USD":"未取得";
  const auto todayCalls=valid?std::to_string(d.todayCalls)+" 回":"未取得";
  const auto monthCalls=valid?std::to_string(d.monthCalls)+" 回":"未取得";
  const auto comparison=sourceStale?"更新待ち　・　前回の有効な集計":previous.valid?
    "前日同時刻 "+amount(source->sameCutoffYesterday.usd)+"　・　"+v2::signedPercent(previous):
    "前日同時刻比　保留";
  const auto hero=[&](std::string_view caption,std::string_view reading,std::string_view unit){
    label(c,48,191,704,caption,29,muted);
    featureValue(c,48,353,704,reading,unit,181,50,ink,muted);
  };
  const auto summary=[&](){
    v2::monitorMetric(c,48,471,340,"月累計",monthCost);
    v2::monitorMetric(c,405,471,340,"API呼出",todayCalls);
    v2::monitorMetric(c,48,566,340,"本日の処理記事",quantity(today," 件"));
    v2::monitorMetric(c,405,566,340,evaluationCaption,evaluationRate);
    label(c,405,638,340,evaluationCounts,19,muted);
  };
  const auto providers=[&](int y,int maxRows){
    const int count=source?std::min({int(source->providerCount),int(std::size(source->providers)),maxRows}):0;
    for(int i=0;i<count;++i){
      const auto& row=source->providers[i];
      v2::monitorRow(c,{48,y+i*76,704,75},std::string_view(row.provider)=="other"?"その他":row.provider,
        amount(row.usd),quantity(row.calls," 回")+"　・　"+quantity(row.articles," 記事"));
    }
    if(!count)label(c,48,y+39,704,"プロバイダー別の集計データ未取得",25,muted);
  };
  {auto style=Data{};style.theme=dark?Theme::Dark:Theme::Light;c.fill(observatory::palette(style).bg);}
  if(ui.page==Page::CostHistory){
    title(c,"Sifto 支出推移",subtitle,true);
    hero("月累計の推定費用",monthValid?v2::usd(d.monthUsd):"--","USD");
    v2::monitorMetric(c,48,454,340,"当日の推定費用",valid?v2::usd(d.todayUsd)+" USD":"未取得");
    v2::monitorMetric(c,405,454,340,"前日同時刻",source?amount(source->sameCutoffYesterday.usd):"未確認");
    v2::costBars(c,source,day,{48,600,704,359});
    const auto projection=source&&!sourceStale&&source->monthProjection.complete&&source->monthProjection.basisValid&&
      std::string_view(source->monthProjection.basis)=="confirmed_plus_7d_average"?source->monthProjection.usd:Optional<double>{};
    label(c,48,1021,704,"7日平均の同時刻比　"+v2::signedPercent(week)+"　・　月末見込み　"+amount(projection),22,muted);
    v2::serviceNav(c,{"戻る","提供元","評価"},true);
  }else if(ui.page==Page::CostEvaluation){
    title(c,"Sifto 評価と処理",subtitle,true);
    hero(evaluationCaption,evaluation.rate.valid?quantity(evaluation.rate,{},1):"--","%");
    label(c,48,404,704,evaluation.rate.valid?evaluationCounts+(observedEvaluation?
      "　・　母集団の完全性は未提供":"　・　完全な評価期間"):"通過件数と評価対象数が必要",24,info);
    v2::monitorMetric(c,48,478,224,"今日の処理記事",quantity(today," 件"));
    v2::monitorMetric(c,289,478,224,"月間要約",source?quantity(source->articles.monthSummarized," 件"):"未確認");
    v2::monitorMetric(c,530,478,222,"月間API呼出",monthCalls);
    if(source){
      const auto& e=source->evaluationDetail;
      fact(c,552,"評価件数",quantity(evaluation.evaluated," 件"));
      fact(c,618,"採用",quantity(evaluation.accepted," 件"));
      fact(c,684,"factsトークン／記事",quantity(e.factsTokensPerArticle," tokens",1));
      fact(c,750,"費用／記事",amount(source->articleCost.usdPerArticle));
      fact(c,816,"処理待ち",quantity(source->operations.backlog," 件"),
           source->operations.lastSuccessAt[0]?"最終成功 "+v2::localTime(source->operations.lastSuccessAt,true):"");
      fact(c,909,"評価版",e.judgeVersionValid?e.judgeVersion:"未確認",
           e.fromValid?v2::localTime(e.from,true)+" ～ "+v2::localTime(e.to,true):"評価期間未確認");
      for(size_t i=0;!sourceStale&&i<source->alertCount;++i)if(source->criticalAlerts[i].state==v2::CostV2::AlertState::Active){
        paragraph(c,48,1027,21,704,2,std::string("要確認　")+source->criticalAlerts[i].reason,caution);
        break;
      }
    }else label(c,48,634,704,"評価・処理の集計データ未取得",28,muted);
    v2::serviceNav(c,{"推移","提供元","戻る"},true);
  }else{
    const bool providerDetail=ui.page==Page::CostProviders;
    title(c,providerDetail?"Sifto プロバイダー別費用":"Sifto 利用コスト",providerDetail?subtitle:asOf,providerDetail);
    hero(providerDetail?"今日の提供元別費用":"本日の推定費用",valid?v2::usd(d.todayUsd):"--","USD");
    label(c,48,404,704,comparison,25,sourceStale?caution:info);
    summary();
    if(providerDetail)providers(654,6);
    else if(sourceStale){
      fact(c,684,"評価件数",quantity(evaluation.evaluated," 件"));
      fact(c,765,"採用",quantity(evaluation.accepted," 件"));
    }else{
      const auto points=v2::costDays(source,day);
      const bool hasHistory=std::any_of(points.begin(),points.end(),[](const auto& point){return point.valid;});
      if(hasHistory){
        const bool hasProviders=source&&source->providerCount;
        v2::costBars(c,source,day,{48,705,704,hasProviders?208:310});
        if(hasProviders)providers(950,2);
      }else if(source&&source->providerCount)providers(654,5);
      else v2::costBars(c,source,day,{48,705,704,304});
    }
    if(!providerDetail&&ui.costBudgetUsd>0&&monthValid)
      label(c,48,1111,704,"予算 "+std::to_string(ui.costBudgetUsd)+" USD　"+number(d.monthUsd*100/ui.costBudgetUsd)+"%",19,muted);
    v2::serviceNav(c,{"推移",providerDetail?"戻る":"提供元","評価"},true);
  }
  featureFooter(c,source?"Sifto 推定値　／　"+v2::coverage(source->coverage)+"　・　請求は明細を参照":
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
      label(c,48,211,704,item.name,39,ink);
      v2::monitorRow(c,{48,248,704,95},"状態",v2::infraLabel(state,item),{},v2::infraColor(state));
      v2::monitorRow(c,{48,353,704,95},"最終確認",item.checkedAtValid?v2::localTime(item.checkedAt,true):"未確認");
      v2::monitorRow(c,{48,458,704,95},"処理の遅れ",state!=home_services::MyInfraState::Unknown?v2::duration(item.lagSeconds):"未確認");
      v2::monitorRow(c,{48,563,704,95},"理由",v2::entryReason(item,state,now,view.fresh));
      v2::monitorRow(c,{48,668,704,95},"報告の有効期限",item.expiresAtValid?v2::localTime(item.expiresAt,true):"未確認");
    }else label(c,48,422,704,"サービス詳細未取得",35);
    v2::infraServiceNavigation(c,data,ui.selected,true);
  }else{
    title(c,ambient?"自分のサービス":ui.page==Page::MyInfraAttention?"要確認のサービス":
      ui.page==Page::MyInfraNormal?"正常のサービス":"未確認のサービス",summary,!ambient);
    const std::string_view headline=ambient||ui.page==Page::MyInfraAttention?"要確認サービス":
      ui.page==Page::MyInfraNormal?"正常のサービス":"未確認のサービス";
    label(c,48,191,704,headline,29,muted);
    const std::string reading=ambient?known?std::to_string(view.attention):"--":view.fresh?std::to_string(view.size):"--";
    featureValue(c,48,355,704,reading,"件",174,52,ink,muted);
    if(ambient){
      v2::monitorMetric(c,48,464,340,"対象",data?v2::infraCount(total):"未確認");
      v2::monitorMetric(c,405,464,340,"正常",data?v2::infraCount(view.normal):"未確認");
      v2::monitorMetric(c,48,566,340,"未確認",data?v2::infraCount(view.unknown):"未確認");
    }else {
      label(c,48,396,704,data?"監視対象 "+v2::infraCount(total):"監視対象未確認",28,muted);
      v2::monitorMetric(c,48,469,330,"正常",data?v2::infraCount(view.normal):"未確認");
      v2::monitorMetric(c,405,469,330,"未確認",data?v2::infraCount(view.unknown):"未確認");
    }
    const int first=v2::infraStart(ui,view),n=v2::infraPageSize(ui.page);
    if(!view.size)label(c,edge,ambient?697:631,width,view.fresh?"該当サービスなし":"一覧未取得",31);
    if(data)for(int i=0;i<n&&first+i<view.size;++i){
      const int index=view.indices[first+i];
      const auto& item=data->services[index];
      const auto state=view.states[index];
      const auto r=personalRow(i,ambient,std::min(n,int(view.size)-first));
      const int offset=ambient?(r.h-62)/2:0;
      line(c,r.y);
      c.circle({r.x+9,r.y+offset+21},5,v2::infraColor(state));
      label(c,r.x+24,r.y+offset+29,420,item.name,23,ink);
      label(c,r.x+r.w,r.y+offset+29,245,v2::infraLabel(state,item),23,v2::infraColor(state),true);
      if(ambient){
        const auto reason=state==home_services::MyInfraState::Ok&&item.checkedAtValid?
          "確認 "+v2::localTime(item.checkedAt):v2::entryReason(item,state,now,view.fresh);
        label(c,r.x+24,r.y+offset+56,r.w-24,reason,19);
      }
    }
    if(first>0)controls::button(c,p,pageBack,"前へ",false);
    if(first+n<view.size)controls::button(c,p,pageNext,"次へ",false);
    if(ambient)v2::serviceNav(c,{"要確認一覧"},true);
  }
  featureFooter(c,"Pixovue　・　許可済みサービスの読み取り専用集計");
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
    if(const auto nav=v2::journeyDetailAction(ui.page,x,y,true);nav.action!=TapAction::None)return nav;
    if(ui.page==Page::JourneyAltitude&&column==0&&v2::altitudeAvailable(elevation,ui))
      return {TapAction::Open,Page::JourneyAltitude,static_cast<uint8_t>(v2::altitudeBasis(elevation,ui.selected)%3+1)};
    if(ui.page!=Page::Home)return {};
    if(const int nav=v2::serviceNavAt(x,y,4,true);nav>=0){
      constexpr Page pages[]={Page::JourneyMap,Page::JourneyHistory,Page::JourneyLogger,Page::JourneyAltitude};
      return {TapAction::Open,pages[nav]};
    }
    if(primaryTap.contains(x,y))return {TapAction::Open,Page::JourneyMap};
    if(column==0)return {TapAction::Open,Page::JourneyHistory};
    if(column==2)return {TapAction::Open,Page::JourneyLogger};
  }else if(scene==SceneId::Cost){
    if(const int nav=v2::serviceNavAt(x,y,3,true);nav>=0){
      constexpr Page pages[]={Page::CostHistory,Page::CostProviders,Page::CostEvaluation};
      if(ui.page==pages[nav])return {TapAction::Close};
      return {TapAction::Open,pages[nav]};
    }
    if(ui.page!=Page::Home)return {};
    column=-1;
    for(int i=0;i<3;++i)if(costMetric(i).contains(x,y))column=i;
    if(costPrimary.contains(x,y))return {TapAction::Open,Page::CostHistory};
    if(column==0)return {TapAction::Open,Page::CostProviders};
    if(column>0)return {TapAction::Open,Page::CostEvaluation};
  }else if(scene==SceneId::MyInfra&&ui.page==Page::MyInfraService){
    return v2::infraServiceAction(infra,ui.selected,x,y,true);
  }else if(scene==SceneId::MyInfra&&(v2::infraList(ui.page)||ui.page==Page::Home)){
    const auto view=v2::infraRows(infra,now,ui.page);
    if(ui.page==Page::Home){
      column=-1;
      if(v2::serviceNavAt(x,y,1,true)==0)return {TapAction::Open,Page::MyInfraAttention};
      if(Rect{405,436,340,100}.contains(x,y))return {TapAction::Open,Page::MyInfraNormal};
      if(Rect{48,538,340,113}.contains(x,y))return {TapAction::Open,Page::MyInfraUnknown};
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
