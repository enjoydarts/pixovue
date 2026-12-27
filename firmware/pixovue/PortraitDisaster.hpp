#pragma once

#include "DisasterRender.hpp"
#include "LiveSeismic.hpp"

namespace pixovue::disaster_render::portrait {
using home::ink;
using home::muted;
using home::normal;
using home::caution;
using home::label;

inline constexpr disaster_map::Rect seismic{32,302,736,465};
inline constexpr disaster_map::Rect weather{32,260,736,525};
inline constexpr int navTop=1134;
inline constexpr Color background{0x10,0x1f,0x30};
inline constexpr Color separator{0x34,0x49,0x5b};
inline void rule(Canvas& c,int y){c.rect(48,y,704,2,separator);}

// Route to the established commands, including the existing ledger and mute
// handling. Only explicitly drawn controls have a destination.
struct Control {
  UiRect box;
  Point destination;
  void draw(Canvas& c,std::string_view text,Color color=home::ink,int size=24) const {
    actionButton(c,box.x,box.y,box.w,box.h,text,color,rgb(0x263b4c),size);
  }
  void tab(Canvas& c,std::string_view text,bool selected,Color inactive) const {
    draw(c,text,selected?normal:inactive);
    if(selected)home::portraitSelection(c,box,normal);
  }
};
inline constexpr Control nav(int i){return {{36+i*147,navTop,140,68},{80+i*216,745}};}
inline constexpr Control close{{624,navTop,140,68},{1100,745}};
inline constexpr Control mute{{36,915,728,98},{100,720}},nextEew{{36,1035,350,92},{850,720}},
    closeEew{{414,1035,350,92},{1120,720}};
inline constexpr Control toggle{{480,1010,284,64},{1120,690}},next{{36,1010,284,64},{1120,645}};
inline constexpr Control quakeView(int i){return {{36+i*184,1034,176,64},{i?540+(i-1)*153:120,683}};}
inline constexpr Control observations{{592,815,172,60},{386,500}};
inline constexpr Control newHistory{{504,48,260,60},{1000,75}},latest{{36,152,728,102},{130,150}};
inline constexpr Control period(int i){return {{36+i*146,276,140,62},{60+i*145,260}};}
inline constexpr Control localFilter{{474,276,125,62},{820,260}},intensityFilter{{605,276,159,62},{1000,260}};
inline constexpr Control event(int i){return {{36,365+i*117,728,108},{100,380+i*59}};}
inline constexpr Control previous{{36,1034,204,64},{875,685}},more{{560,1034,204,64},{1100,685}};
inline constexpr Control tsunamiControls[]={
  {{36,1034,132,64},{85,692}},{{180,1034,130,64},{220,692}},{{322,1034,130,64},{564,688}},
  {{464,1034,144,64},{120,562}},{{620,1034,144,64},{389,692}}};
inline constexpr Control coast(int i){return {{36,195+i*150,728,139},{120,172+i*96}};}
inline constexpr Control backMap{{524,1034,240,64},{1150,690}},
    prevCoasts{{36,1034,214,64},{100,690}},nextCoasts{{265,1034,214,64},{875,690}};
inline Point action(int x,int y,bool eew,int tab,int page,bool historyMap,bool weatherMap,bool typhoonMap){
  auto hit=[&](Control b){return contains(b.box,x,y);};
  if(eew){
    for(const auto& b:{mute,nextEew,closeEew})if(hit(b))return b.destination;
  }else{
    if(hit(close))return close.destination;
    for(int i=0;i<4;++i)if(hit(nav(i)))return nav(i).destination;
    if(tab<2){
      if(hit(toggle))return toggle.destination;
      if(!(tab?typhoonMap:weatherMap)&&hit(next))return next.destination;
    }else if(tab==2){
      if(historyMap){
        for(int i=0;i<4;++i)if(hit(quakeView(i)))return quakeView(i).destination;
        if(hit(observations))return observations.destination;
      }else{
        for(const auto& b:{newHistory,latest,localFilter,intensityFilter,previous,more})if(hit(b))return b.destination;
        for(int i=0;i<3;++i)if(hit(period(i)))return period(i).destination;
        for(int i=0;i<5;++i)if(hit(event(i)))return event(i).destination;
      }
    }else if(page==0){
      for(const auto& b:tsunamiControls)if(hit(b))return b.destination;
    }else{
      if(hit(backMap))return backMap.destination;
      if(hit(nextCoasts))return nextCoasts.destination;
      if(page==2){
        if(hit(prevCoasts))return prevCoasts.destination;
        for(int i=0;i<5;++i)if(hit(coast(i)))return coast(i).destination;
      }
    }
  }
  return {-1,-1};
}
inline constexpr home::Rect detailBack{36,24,128,66};
inline void drawBack(Canvas& c) {
  const auto& b=detailBack;
  actionButton(c,b.x,b.y,b.w,b.h,"戻る",ink,rgb(0x263b4c),25);
}
inline void heading(Canvas& c,std::string_view title,int tab){
  c.fill(background);
  label(c,48,86,444,title,39,ink);
  rule(c,107);
  constexpr const char* names[]={"気象警報","台風情報","地震情報","津波情報"};
  for(int i=0;i<4;++i)nav(i).tab(c,names[i],i==tab,muted);
  close.draw(c,"閉じる");
}
inline void eewDetail(Canvas& c,const EewNotice& e,bool connected,bool major,const std::string& stamp,bool gap){
  c.fill(rgb(0x161f2d));
  label(c,48,86,704,"緊急地震速報",39,ink);
  rule(c,122);
  const auto severity=e.canceled?"取消":e.kind==eew::Kind::Warning?"警報":"予報";
  const auto emphasis=e.canceled?muted:rgb(0xffa196);
  label(c,48,195,704,std::string(severity)+"　／　気象庁発表　"+stamp,30,emphasis);
  if (!e.canceled) warningTriangle(c,84,294,60,emphasis);
  label(c,e.canceled?48:136,318,e.canceled?704:616,e.canceled?"発表取消":e.target==eew::Target::In?
        "監視地域が対象です":e.target==eew::Target::Out?"監視地域外の発表":
        "監視地域を確認できません",48,ink);
  label(c,48,424,704,e.hypocenter[0]?std::string("震央　")+e.hypocenter:"震央情報　未確認",40,ink);
  rule(c,462);
  if (!e.canceled && e.intensity[0])
    label(c,48,535,704,std::string("予想震度　")+e.intensity,46,caution);
  label(c,48,629,704,std::string("受信　")+(connected?(gap?"接続中・未受信区間あり":"接続中"):
        "切断・復旧待ち"),27,muted);
  if(e.activeCount>1)c.text(48,696,27,std::to_string(e.activeCount)+" 件の速報",caution);
  if(major){
    c.rect(48,748,704,110,rgb(0x71353f));
    c.text(70,793,29,"津波情報発表中",ink);
    c.text(70,836,26,"海岸・河川の周辺では公式情報を確認",ink);
  }
  mute.draw(c,"音を止める",caution,40);
  if(e.activeCount>1)nextEew.draw(c,"次の速報",ink,30);
  closeEew.draw(c,"閉じる",ink,30);
}
inline void warnings(Canvas& c,const ambient::WeatherAlerts& a,bool fresh,int page,std::string (*stamp)(time_t)){
  heading(c,"気象警報",0);
  const bool major=a.count&&a.alerts[0].severity>=2;
  const auto accent=major?rgb(0xffaa9a):caution;
  label(c,36,162,728,weatherStatusText(fresh,a.meta.partial,a.count,major),32,accent);
  c.rect(48,206,704,major?299:2,major?rgb(0x52202b):separator);
  c.rect(48,206,704,major?5:2,accent);
  label(c,60,265,680,fresh?"気象庁発表":"最終確認時の情報",25,accent);
  label(c,60,342,680,a.count?a.alerts[0].name:!fresh?"最新情報を取得できません":
        a.meta.partial?"確認範囲では発表なし":"発表なし",47,ink);
  label(c,60,410,680,std::string(a.areaName[0]?a.areaName:"監視地域未確認")+
        (a.lastKnown?"（最終測位）":a.fixed?"（固定監視地域）":fresh?"（現在地）":"（前回の監視地域）"),29,ink);
  if(a.count)label(c,60,473,680,a.alerts[0].issuedAt?"発表　"+stamp(a.alerts[0].issuedAt):"発表時刻　未確認・継続",25,muted);
  label(c,36,560,728,a.meta.fetchedAt?"最終確認　"+stamp(a.meta.fetchedAt):"最終確認　未取得",25,muted);
  if(a.meta.partial||!fresh)c.text(36,607,24,!fresh?"最新情報を取得できていません":"一部の情報を確認できていません",caution);
  for(size_t i=0,idx=1+size_t(page)*3;i<3&&idx+i<a.count;++i){
    const auto& item=a.alerts[idx+i];int y=635+int(i)*94;
    c.rect(36,y,5,78,item.severity>=2?rgb(0xffaa9a):caution);
    label(c,58,y+33,700,item.name,29,ink);
    label(c,58,y+71,700,item.issuedAt?stamp(item.issuedAt):"発表時刻未確認",22,muted);
  }
  label(c,36,967,728,"補助表示　気象庁の公式防災情報を確認してください",23,muted);
  if(a.count>4)next.draw(c,std::to_string(page+1)+" / "+std::to_string((a.count+1)/3)+"　次へ");
  toggle.draw(c,"区域地図",normal);
}
inline void quake(Canvas& c,const history::Entry& e,const history::Detail* detail,
    const disaster_map::Viewport& view,const std::vector<disaster_map::MapPoint>& points,
    const disaster_map::GeoPoint* local,unsigned offset,bool lastKnown,bool fixed,bool canceled,
    bool major,const std::string& stamp) {
  heading(c,"地震情報　震度地図",2);
  label(c,36,170,610,canceled?"発表取消":e.hypocenter[0]?e.hypocenter:"震央未確認",39,ink);
  intensityBadge(c,711,163,e.intensity,39);
  label(c,36,209,620,(e.magnitude>=0?"M "+number(e.magnitude,1):"M 不明")+
    std::string("　深さ ")+(e.depth>=0?number(e.depth,0)+" km":"不明"),29,muted);
  label(c,36,264,728,stamp,26,muted);
  disaster_map::renderBase(c,view,seismic);
  disaster_map::renderPoints(c,view,points,seismic.x,seismic.y,seismic.w,seismic.h);
  if(e.coordinates)disaster_map::renderMarker(c,view,seismic,{e.latitude,e.longitude},true);
  if(local)disaster_map::renderMarker(c,view,seismic,*local,false);
  label(c,36,804,728,"青丸＝地域代表点　×＝震央",21,muted);
  label(c,36,851,542,std::string(lastKnown?"最終測位　":"監視地域　")+
        (e.localIntensity[0]?std::string("震度 ")+e.localIntensity:"未確認"),27,normal);
  if(detail&&detail->count>2)observations.draw(c,"次の観測");
  if(detail){
    for(size_t i=0;i<2&&offset+i<detail->count;++i){
      const auto& o=detail->observations[offset+i];
      label(c,36,894+int(i)*38,728,std::string(o.name)+"　震度 "+o.intensity,24,ink);
    }
  }else c.text(36,901,25,"観測値取得中",muted);
  c.text(36,979,24,major?"津波情報　発表情報あり":"津波情報　確認中",major?caution:muted);
  const char* labels[]={"一覧に戻る","自動",lastKnown?"最終測位":fixed?"設定地域":"現在地","全国"};
  for(int i=0;i<4;++i)quakeView(i).draw(c,labels[i]);
}
template<class Stamp>
inline void tsunami(Canvas& c,const ambient::Tsunami* a,const unsigned (&counts)[4],
    const std::vector<disaster_map::Coast>& coasts,const disaster_map::Viewport& view,
    const disaster_map::GeoPoint* local,bool resolved,bool connected,bool evacuate,
    Stamp stamp,BulletinCoverage coverage){
  heading(c,"津波情報",3);
  const bool active=a||counts[1]||counts[2]||counts[3];
  label(c,48,157,704,std::string(tsunamiStatusText(coverage,active))+(a?"　"+stamp(a->reportedAt):""),24,muted);
  c.rect(48,175,704,105,active?rgb(0x532335):rgb(0x24384a));
  label(c,58,213,682,a?std::string(a->kind)+"　"+a->name:std::string(tsunamiStatusText(coverage,active)),32,ink);
  if(evacuate)label(c,58,261,682,"海岸や川から離れ、高い所へ避難",28,rgb(0xffc1b2));
  disaster_map::renderBase(c,view,seismic,coasts);
  if(local)disaster_map::renderMarker(c,view,seismic,*local,false);
  if(active||coverage!=BulletinCoverage::Complete){
    label(c,36,814,728,std::string("第1波到達予想　")+(a&&a->arrival[0]?a->arrival:"未確認"),26,ink);
    label(c,36,855,728,std::string("予想最大波高　")+(a&&a->wave[0]?a->wave:"未確認"),26,caution);
    label(c,36,897,728,std::string("観測　")+(a&&a->stationWave[0]?a->stationWave:"未発表または未確認"),24,ink);
    label(c,36,938,728,a&&a->local?"監視地域の関連沿岸":resolved&&coverage==BulletinCoverage::Complete?
          "地域との対応確認済み":"当地との対応未確認",24,muted);
  }else c.text(36,846,28,"気象庁の津波情報を確認済みです",ink);
  label(c,36,979,728,"大津波 "+std::to_string(counts[3])+"区　警報 "+std::to_string(counts[2])+
        "区　注意報 "+std::to_string(counts[1])+"区　"+(connected?"受信中":"更新停止"),22,muted);
  const char* labels[]={"消音","既読","全国","発表区","履歴"};
  for(int i=0;i<5;++i)tsunamiControls[i].draw(c,labels[i]);
}

template<class Stamp>
inline void typhoon(Canvas& c,const ambient::TyphoonStorm* storm,Stamp stamp,bool showMap,
                    bool fresh=true,bool clear=false,bool multiple=false){
  heading(c,"台風情報",1);
  if(!fresh)c.text(764,75,25,"最新状況未確認",caution,true);
  if(!storm){
    c.text(36,195,34,clear?"発生中の台風なし（確認範囲）":"台風情報未取得",muted);
    return;
  }
  label(c,36,161,728,std::string(storm->number)+"　"+storm->name+"　"+storm->classification,32,ink);
  label(c,36,207,728,std::string(storm->size)+"　"+storm->strength+"　"+stamp(storm->reportedAt),24,muted);
  if(showMap){
    std::vector<disaster_map::GeoPoint> points;
    for(size_t i=0;i<storm->count;++i)if(storm->points[i].coordinates)
      points.push_back({storm->points[i].latitude,storm->points[i].longitude});
    disaster_map::Viewport v;
    if(!points.empty())v.bounds=disaster_map::boundsOf(points,4.);
    disaster_map::renderBase(c,v,weather);
    for(size_t i=0;i<storm->count;++i){
      const auto& p=storm->points[i];if(!p.coordinates)continue;
      disaster_map::GeoPoint center{p.latitude,p.longitude};
      disaster_map::renderRadius(c,v,weather,center,p.radius,rgb(0x8ad9ff),2);
      disaster_map::renderRadius(c,v,weather,center,p.stormRadius,rgb(0xf07768),3);
      disaster_map::renderRadius(c,v,weather,center,p.warningRadius,rgb(0xf3be67),2);
      disaster_map::renderMarker(c,v,weather,center,i==0);
    }
    label(c,36,839,728,"水色 予報円　赤 暴風域　黄 暴風警戒域",24,muted);
    if(storm->count)label(c,36,905,728,std::string(storm->points[0].label)+"　"+storm->points[0].center,27,ink);
  }else{
    for(size_t i=0;i<std::min<size_t>(storm->count,5);++i){
      const auto& p=storm->points[i];int y=273+int(i)*132;
      label(c,36,y,728,std::string(p.label)+"　"+stamp(p.at),24,muted);
      label(c,36,y+43,728,p.center,30,ink);
      label(c,36,y+82,728,(p.pressure>=0?std::to_string(p.pressure)+" hPa　":"")+
            (p.wind>=0?std::to_string(p.wind)+" m/s　":"")+p.direction,23,normal);
    }
    if(multiple)next.draw(c,"次の台風");
  }
  label(c,36,969,728,"補助表示　気象庁の公式情報を確認してください",23,muted);
  toggle.draw(c,showMap?"台風本文":"予報地図",normal);
}
template<class Stamp>
inline void historyList(Canvas& c,const history::Page* page,Stamp stamp,unsigned offset,
    bool hasPrevious,bool fresh,int days,bool local,int minimum,bool busy,bool failed){
  heading(c,"地震情報",2);
  if(fresh)newHistory.draw(c,"新着あり　更新",normal);
  if(page&&page->count){
    const auto& e=page->entries[0];
    c.rect(latest.box.x,latest.box.y,latest.box.w,latest.box.h,rgb(0x1e374b));
    label(c,56,189,684,"最新の地震　"+stamp(e.occurred[0]?e.occurred:e.reported),25,normal);
    label(c,56,233,508,e.canceled?"発表取消":e.hypocenter[0]?e.hypocenter:"震央未確認",33,ink);
    c.text(742,233,24,"地図を見る",normal,true);
  }
  const int spans[]={1,7,30};const char* labels[]={"24時間","7日間","30日間"};
  for(int i=0;i<3;++i)period(i).tab(c,labels[i],days==spans[i],ink);
  localFilter.draw(c,local?"当地":"全国");
  intensityFilter.draw(c,std::string("震度")+disaster_map::intensityLabel(minimum)+"以上",ink,21);
  if(!page||!page->meta.available){
    c.text(36,460,31,busy?"地震履歴を取得中":failed?"地震履歴の取得に失敗しました":"地震履歴は未取得です",muted);
    return;
  }
  if(!page->count)c.text(36,460,29,std::strcmp(page->coverage,"complete")?"収集済み範囲に該当データなし":"対象期間の地震なし",muted);
  for(unsigned i=0;i<5&&offset+i<page->count;++i){
    const auto& e=page->entries[offset+i];const auto b=event(i).box;
    c.rect(b.x,b.y+b.h-1,b.w,1,separator);
    intensityBadge(c,88,b.y+50,e.intensity,30);
    label(c,144,b.y+43,440,e.canceled?"発表取消":e.hypocenter[0]?e.hypocenter:"震央未確認",28,ink);
    c.text(737,b.y+43,23,e.magnitude>=0?"M "+number(e.magnitude,1):"M 不明",normal,true);
    label(c,144,b.y+86,580,stamp(e.occurred[0]?e.occurred:e.reported)+"　当地 "+
        (e.localIntensity[0]?e.localIntensity:"未確認"),22,muted);
  }
  label(c,36,982,728,std::string("取得済み　")+(page->coveredFrom[0]?stamp(page->coveredFrom):"未確認")+
        (std::strcmp(page->coverage,"complete")?"　部分取得":"　確認済み"),22,muted);
  if(hasPrevious)previous.draw(c,"前へ");
  if(offset+5<page->count||page->nextCursor[0])more.draw(c,"次へ");
}

template<class Stamp>
inline void tsunamiHistory(Canvas& c,const history::TsunamiPage* page,Stamp stamp,unsigned offset,
                            bool busy,bool failed){
  heading(c,"津波情報　発表履歴",3);
  c.text(36,150,26,"直近30日間　全国の発表・観測",muted);
  if(!page||!page->meta.available)c.text(36,280,30,busy?"取得中":failed?"履歴取得に失敗":"履歴未取得",muted);
  else{
    if(!page->count)c.text(36,280,29,std::strcmp(page->coverage,"complete")?"収集済み範囲に発表なし":"対象期間に発表なし",muted);
    for(unsigned i=0;i<5&&offset+i<page->count;++i){
      const auto& e=page->entries[offset+i];const auto b=coast(i).box;
      c.rect(b.x,b.y+b.h-1,b.w,1,separator);
      label(c,56,b.y+40,485,e.canceled?"発表取消":std::strcmp(e.type,"VTSE41")?"観測更新":
            e.kind[0]?e.kind:"津波予報更新",27,normal);
      c.text(741,b.y+40,23,std::to_string(e.areas)+" 予報区",muted,true);
      label(c,56,b.y+84,680,std::string(e.area)+"　"+e.wave,25,ink);
      label(c,56,b.y+120,680,stamp(e.reported),22,muted);
    }
    label(c,36,978,728,std::string("取得済み　")+(page->coveredFrom[0]?stamp(page->coveredFrom):"未確認")+
          (std::strcmp(page->coverage,"complete")?"　部分取得":"　確認済み"),22,muted);
    if(offset+5<page->count||page->nextCursor[0])nextCoasts.draw(c,"次へ");
  }
  backMap.draw(c,"地図に戻る");
}
inline void tsunamiAreas(Canvas& c,const ambient::Tsunami* areas,size_t count,unsigned offset,BulletinCoverage coverage){
  heading(c,"津波情報　全国の発表区",3);
  unsigned active=0;
  for(size_t i=0;i<count;++i){
    const auto& a=areas[i];if(!a.active||a.cancel)continue;
    const unsigned index=active++;
    if(index<offset||index>=offset+5)continue;
    const auto b=coast(index-offset).box;
    c.rect(b.x,b.y+b.h-1,b.w,1,separator);
    c.rect(b.x,b.y,6,b.h,disaster_map::coastColor(ambient::tsunamiSeverity(a)));
    label(c,58,b.y+43,650,a.name,29,ink);
    label(c,58,b.y+88,663,std::string(a.kind)+"　"+a.wave,25,caution);
    label(c,58,b.y+123,560,a.local?"監視地域の関連沿岸":a.arrival,22,muted);
    c.text(740,b.y+122,23,"地図",normal,true);
  }
  label(c,36,155,728,tsunamiStatusText(coverage,active>0),27,muted);
  if(offset)prevCoasts.draw(c,"前へ");
  if(offset+5<active)nextCoasts.draw(c,"次へ");
  backMap.draw(c,"地図に戻る");
}
inline void weatherArea(Canvas& c,const ambient::WeatherAlerts& alerts,bool fresh,const char* area,
    const disaster_map::Viewport& view,const disaster_map::GeoPoint* local,uint32_t code,int severity){
  heading(c,"気象警報　区域地図",0);
  label(c,36,153,728,area[0]?area:"監視地域未確認",32,ink);
  label(c,36,214,728,weatherStatusText(fresh,alerts.meta.partial,alerts.count,severity>=2),26,muted);
  disaster_map::renderBase(c,view,weather,{},code,std::min(severity,3));
  if(local)disaster_map::renderMarker(c,view,weather,*local,false);
  rule(c,810);
  for(size_t i=0;i<std::min<size_t>(alerts.count,5);++i)
    label(c,36+int(i%2)*370,850+int(i/2)*55,350,alerts.alerts[i].name,25,ink);
  toggle.draw(c,"警報本文",normal);
}
} // namespace pixovue::disaster_render::portrait
