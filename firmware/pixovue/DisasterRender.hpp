#pragma once

#include <ctime>

#include "DisasterData.hpp"
#include "DisasterSnapshot.hpp"
#include "DisasterMap.hpp"
#include "EewState.hpp"
#include "TsunamiControls.hpp"
#include "render.hpp"

namespace pixovue::disaster_render {

struct EewNotice {
  char event[41]{}, hypocenter[121]{}, intensity[16]{};
  eew::Kind kind = eew::Kind::Warning;
  eew::Target target = eew::Target::Unknown;
  bool canceled = false;
  int64_t reportedAt = 0;
  uint32_t received = 0;
};

inline void warningTriangle(Canvas& c, int x, int y, int size, Color color) {
  const int half=size/2;
  c.line({x,y-half},{x-half,y+half},color,6);
  c.line({x-half,y+half},{x+half,y+half},color,6);
  c.line({x+half,y+half},{x,y-half},color,6);
  c.line({x,y-half/3},{x,y+half/3},color,7);
  c.circle({x,y+half*2/3},4,color);
}

inline void navigation(Canvas& c, int selectedTab) {
  constexpr const char* labels[]={"気象警報","台風情報","地震情報","津波情報"};
  for(int i=0;i<4;++i){
    const int x=40+i*216;const bool selected=selectedTab==i;
    c.rect(x,719,202,58,selected?rgb(0x3b4a59):rgb(0x202c38));
    if(selected)c.rect(x,719,202,4,rgb(0xcbd5e1));
    c.text(x+101,758,28,labels[i],rgb(selected?0xf1f5f9:0xb8c8d7),false,true);
  }
  c.rect(1008,719,232,58,rgb(0x354354));
  c.text(1124,758,30,"閉じる ×",rgb(0xf1f5f9),false,true);
}

inline int navigationTabAt(int x, int y) {
  if (y < 719 || y >= 777) return -1;
  for (int i = 0; i < 4; ++i) {
    const int left = 40 + i * 216;
    if (x >= left && x < left + 202) return i;
  }
  return -1;
}

inline bool navigationCloseAt(int x, int y) {
  return x >= 1008 && x < 1240 && y >= 719 && y < 777;
}

inline void actionButton(Canvas& c, int x, int y, int w, int h, std::string_view label,
                         Color accent, Color panel, int font = 24) {
  c.rect(x, y, w, h, panel);
  c.rect(x, y, 5, h, accent);
  c.text(x + w / 2, y + h / 2 + font / 3, font, label, accent, false, true);
}

inline void renderEewDetail(Canvas& c, int height, const EewNotice& e, bool connected,
                          bool majorTsunami, const std::string& reportedAt) {
  c.fill(rgb(0x231318));c.rect(0,0,12,height,rgb(0xf07768));
  c.rect(40,66,1200,138,rgb(0x6b2734));
  warningTriangle(c,93,135,74,rgb(0xffa196));
  c.text(160,159,62,e.kind==eew::Kind::Warning?"緊急地震速報（警報）":"緊急地震速報（予報）",rgb(0xffe3db));
  c.text(70,275,44,e.canceled?"取消":e.target==eew::Target::In?"監視地域が対象です":e.target==eew::Target::Out?"監視地域外の発表": "監視地域を確認できません",rgb(0xf2e7df));
  c.text(70,365,42,e.hypocenter[0]?std::string("震央　")+e.hypocenter:"震央情報　未確認",rgb(0xf2e7df));
  if(e.kind==eew::Kind::Forecast&&e.intensity[0])c.text(70,442,36,std::string("予想震度　")+e.intensity,rgb(0xffdcc8));
  c.text(70,490,30,"気象庁発表　"+reportedAt,rgb(0xd0b6af));
  c.text(70,550,26,"受信　"+std::string(connected?"接続中":"切断・復旧待ち"),rgb(0xd0b6af));
  if(majorTsunami){c.rect(40,582,1200,72,rgb(0x71353f));c.text(60,629,30,"津波情報発表中　海岸・河川の周辺では公式情報を確認",rgb(0xffe4ce));}
  c.rect(40,682,720,94,rgb(0x86404a));
  c.text(400,744,43,"音を止める",rgb(0xffe5df),false,true);
  c.rect(1008,682,232,94,rgb(0x3a3039));
  c.text(1124,744,32,"閉じる ×",rgb(0xe9dbd3),false,true);
}

inline void renderWeatherAlert(Canvas& c, int height, const ambient::WeatherAlerts& a, bool fresh,
                             int page, std::string (*formatTimestamp)(time_t)) {
  const auto ink=rgb(0xf1e9e7), sub=rgb(0xc4afb1);
  const bool major=a.count&&a.alerts[0].severity>=2&&fresh;
  const bool advisory=a.count&&!major&&fresh;
  const Color accent=major?rgb(0xf07768):advisory?rgb(0xe9bc5c):rgb(0xa8bac7);
  const Color bg=major?rgb(0x211217):advisory?rgb(0x241f16):rgb(0x111b27);
  const Color panel=major?rgb(0x52202b):advisory?rgb(0x43351c):rgb(0x263546);
  c.fill(bg);
  c.rect(0,0,12,height,accent);
  warningTriangle(c,76,95,65,accent);
  const char* heading=major?"気象警報 発表中":advisory?"気象注意報 発表中":fresh&&!a.meta.partial?"気象警報・注意報": "気象警報　確認が必要";
  c.text(132,116,49,heading,accent);
  if(a.count)c.text(1210,110,30,std::to_string(a.total)+" 件",ink,true);
  c.rect(40,144,1200,256,panel);
  c.rect(40,144,1200,6,accent);
  c.text(72,196,28,fresh?"気象庁発表":"最終確認時の情報",accent);
  if(a.count){
    const auto& top=a.alerts[0];
    c.text(72,274,62,top.name,ink);
    c.text(72,334,35,std::string(a.areaName)+(a.lastKnown?"":a.fixed?"（固定監視地域）":fresh?"（現在地）":"（前回の監視地域）"),ink);
    c.text(72,379,25,top.issuedAt?"発表　"+formatTimestamp(top.issuedAt):"発表時刻　未確認・継続",sub);
  }else{
    c.text(72,270,52,fresh?(a.meta.partial?"確認済み範囲に発表なし":"発表なし（対応範囲）"):"最新状況を確認できません",ink);
    c.text(72,334,35,a.areaName[0]?a.areaName:"監視地域未確認",sub);
  }
  c.text(1200,379,24,a.meta.fetchedAt?"最終確認　"+formatTimestamp(a.meta.fetchedAt):"最終確認　未取得",sub,true);
  if(!fresh || a.meta.partial)c.text(60,446,29,"注意：最新状況または一部情報が未確認です",rgb(0xe6bb78));
  const size_t first=1+size_t(page)*3;
  for(size_t i=0;i<3&&first+i<a.count;++i){
    const auto& item=a.alerts[first+i];int y=478+int(i)*58;
    c.rect(40,y-26,1200,49,major?rgb(0x361b23):rgb(0x26303a));
    c.rect(40,y-26,5,49,item.severity>=2?rgb(0xe47969):rgb(0xb8a15e));
    c.text(62,y+10,31,item.name,ink);
    c.text(1210,y+10,23,item.issuedAt?formatTimestamp(item.issuedAt):"発表時刻未確認",sub,true);
  }
  if(a.count>4){const size_t pages=(a.count-1+2)/3;actionButton(c,1060,625,180,44,std::to_string(page+1)+" / "+std::to_string(pages)+"　次へ",ink,rgb(0x354354),22);}
  c.text(60,695,22,"補助表示　気象庁の公式防災情報を確認してください",sub);
  c.rect(1010,675,230,35,rgb(0x354354));c.text(1125,700,24,"区域地図",ink,false,true);
  navigation(c, 0);
}

template <typename HistoryTime>
inline void renderTsunamiMap(Canvas& c, const ambient::Tsunami* selected, const unsigned (&counts)[4],
                             const std::vector<disaster_map::Coast>& coasts, const disaster_map::Viewport& viewport,
                             const disaster_map::GeoPoint* local, bool resolved, bool connected,
                             bool evacuate, HistoryTime historyTime) {
  const auto ink=rgb(0xe5eef8),sub=rgb(0x9fb7c9),accent=rgb(0x64ddce),panel=rgb(0x172a3b);
  c.text(42,87,38,"津波情報",ink);if(selected)c.text(1220,87,20,std::string("発表 ")+historyTime(selected->reportedAt),sub,true);c.rect(30,107,1220,74,selected?rgb(0x532335):panel);
  paragraph(c,50,156,34,evacuate?700:1150,1,selected?std::string(selected->kind)+"　"+selected->name:"津波の発表状況　確認中",ink);
  if(evacuate)c.text(1225,152,27,"海岸や川から離れ、高い所へ避難",rgb(0xffc1b2),true);
  const disaster_map::Rect map{30,194,736,465};
  disaster_map::renderBase(c, viewport, map, coasts);
  if(local)disaster_map::renderMarker(c, viewport, map, *local, false);
  c.rect(784,194,466,465,panel);c.text(807,233,24,"第1波到達予想 / 予報区",sub);
  c.text(807,284,38,selected&&selected->arrival[0]?selected->arrival:"未確認",ink);c.text(807,332,24,"予想される最大の波の高さ",sub);c.text(807,384,40,selected&&selected->wave[0]?selected->wave:"未確認",rgb(0xffb2a2));
  c.text(807,432,23,"観測情報 / 観測地点",sub);c.text(807,475,30,selected&&selected->stationWave[0]?selected->stationWave:"未発表または未確認",ink);
  c.text(807,522,24,selected&&selected->local?"監視地域の関連沿岸":resolved?"対応予報区に発表なし":"当地との対応未判定",sub);
  actionButton(c,kTsunamiAreasButton.x,kTsunamiAreasButton.y,kTsunamiAreasButton.w,kTsunamiAreasButton.h,"全国の発表情報一覧",accent,rgb(0x263546),23);
  c.text(807,645,20,"大津波 "+std::to_string(counts[3])+"区　警報 "+std::to_string(counts[2])+"区　注意報 "+std::to_string(counts[1])+"区",ink);
  c.rect(kTsunamiNationalButton.x,kTsunamiNationalButton.y,kTsunamiNationalButton.w,kTsunamiNationalButton.h,panel);c.text(105,697,25,"全国",accent,false,true);c.text(206,696,23,"紫 大津波　赤 警報　黄 注意報",sub);c.text(735,696,18,connected?"受信中":"更新停止",sub,true);
  c.rect(kTsunamiMuteButton.x,kTsunamiMuteButton.y,kTsunamiMuteButton.w,kTsunamiMuteButton.h,panel);c.text(857,703,22,"消音",ink,false,true);
  c.rect(kTsunamiAcknowledgeButton.x,kTsunamiAcknowledgeButton.y,kTsunamiAcknowledgeButton.w,kTsunamiAcknowledgeButton.h,panel);c.text(1007,703,22,"既読",ink,false,true);
  c.rect(kTsunamiHistoryButton.x,kTsunamiHistoryButton.y,kTsunamiHistoryButton.w,kTsunamiHistoryButton.h,panel);c.text(1167,703,22,"発表履歴",ink,false,true);navigation(c, 3);
}

template <typename HistoryTime>
inline void renderTyphoonMap(Canvas& c, const ambient::TyphoonStorm& storm, HistoryTime historyTime) {
  const auto ink=rgb(0xe5eef8),sub=rgb(0x9fb7c9);c.text(42,90,42,"台風情報　予報地図",ink);
  std::vector<disaster_map::GeoPoint> points;
  for(size_t i=0;i<storm.count;++i)if(storm.points[i].coordinates)points.push_back({storm.points[i].latitude,storm.points[i].longitude});
  disaster_map::Viewport viewport;if(!points.empty())viewport.bounds=disaster_map::boundsOf(points,4.);
  disaster_map::Rect map{30,135,736,525};disaster_map::renderBase(c,viewport,map);
  for(size_t i=0;i<storm.count;++i){const auto& p=storm.points[i];if(!p.coordinates)continue;disaster_map::GeoPoint center{p.latitude,p.longitude};
    disaster_map::renderRadius(c,viewport,map,center,p.radius,rgb(0x8ad9ff),2);
    disaster_map::renderRadius(c,viewport,map,center,p.stormRadius,rgb(0xf07768),3);
    disaster_map::renderRadius(c,viewport,map,center,p.warningRadius,rgb(0xf3be67),2);
    disaster_map::renderMarker(c,viewport,map,center,i==0);
  }
  paragraph(c,800,185,30,440,1,std::string(storm.number)+"　"+storm.name,ink);paragraph(c,800,225,24,440,1,storm.classification,sub);
  for(size_t i=0;i<std::min<size_t>(storm.count,5);++i){const auto& p=storm.points[i];c.text(800,276+int(i)*62,22,std::string(p.label)+"　"+historyTime(p.at),sub);c.text(800,302+int(i)*62,23,p.center,ink);}
  c.text(42,695,20,"水色 予報円　赤 暴風域　黄 暴風警戒域",sub);
  c.rect(1010,675,230,35,rgb(0x354354));c.text(1125,700,24,"台風本文",ink,false,true);navigation(c, 1);
}

}  // namespace pixovue::disaster_render
