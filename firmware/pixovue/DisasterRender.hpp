#pragma once

#include <cstdint>
#include <ctime>
#include <string>
#include <string_view>

#include "DisasterData.hpp"
#include "DisasterHistory.hpp"
#include "DisasterSnapshot.hpp"
#include "DisasterMap.hpp"
#include "EewState.hpp"
#include "ObservatoryStyle.hpp"
#include "TsunamiControls.hpp"
#include "render.hpp"

namespace pixovue::disaster_render {

enum class BulletinCoverage : uint8_t { Unavailable, Partial, Complete };

enum class Reception : uint8_t { Disabled, Receiving, Subscribing, Disconnected };

inline constexpr int bannerTop(bool portrait) { return portrait ? 1220 : 755; }

inline int bannerTextAdvance(std::string_view text, int size) {
  const auto metrics = aa::SmoothFont::measureScaled(text, size, aa::SmoothFont::kUiSize);
  return metrics.complete ? metrics.advance : uitext::conservativeTextAdvance(text, size);
}

inline void drawReceptionGlyph(Canvas& c, int x, int baseline) {
  const auto color = rgb(0x89dfae);
  const Point center{x + 12, baseline - 14};
  c.circle(center, 3, color);
  c.line({center.x, center.y + 2}, {center.x, baseline - 1}, color, 3);
  for (int side : {-1, 1}) {
    for (int r : {7, 12}) {
      Point previous{center.x + side * (r * 2 / 3), center.y - r * 3 / 4};
      for (int step = -5; step <= 6; ++step) {
        const Point next{center.x + side * (r - r * step * step / 108), center.y + r * step / 8};
        c.line(previous, next, color, 2);
        previous = next;
      }
    }
  }
}

// The warning and receiver share a baseline. Preserve explicit failure states
// even when the warning needs the entire line.
inline void drawBanner(Canvas& c, Color color, std::string_view summary, Reception reception) {
  const bool portrait = c.height() > c.width();
  const int y = bannerTop(portrait), inset = portrait ? 36 : 24;
  const int width = c.width() - 2 * inset, baseline = y + (portrait ? 38 : 32);
  if (c.height() <= y || width <= 0) return;
  c.rect(0, y, c.width(), c.height() - y, rgb(0x25191a));
  c.rect(0, y, portrait ? 7 : 6, c.height() - y, color);

  const bool disconnected = reception == Reception::Disconnected;
  if (disconnected) c.rect(0, y, c.width(), 2, rgb(0xff9d96));
  constexpr int gap = 12, glyphWidth = 24;
  const int minWarning = portrait ? 19 : 18, minStatus = portrait ? 17 : 18;
  std::string_view status;
  switch (reception) {
    case Reception::Receiving: break;
    case Reception::Subscribing: status = "速報 購読中"; break;
    case Reception::Disconnected: status = "速報 未接続・復旧待ち"; break;
    case Reception::Disabled: break;
  }
  int reserved = status.empty() ? 0 : gap + bannerTextAdvance(status, minStatus);
  if (reception == Reception::Receiving) {
    reserved = gap + glyphWidth;
    drawReceptionGlyph(c, c.width() - inset - glyphWidth, baseline);
  } else if (reserved && bannerTextAdvance(summary, minWarning) + reserved > width) {
    status = reception == Reception::Disconnected ? "未接続" : "購読中";
    reserved = gap + bannerTextAdvance(status, minStatus);
  }
  const auto warning = uitext::fitText(summary, width - reserved, portrait ? 27 : 25, minWarning, 0);
  c.text(inset, baseline, warning.size, warning.value, rgb(0xf1f0e9));
  if (!status.empty()) {
    const int available = width - gap - bannerTextAdvance(warning.value, warning.size);
    const auto label = uitext::fitText(status, available, portrait ? 23 : 22, minStatus, 0);
    c.text(c.width() - inset, baseline, label.size, label.value, disconnected ? rgb(0xff9d96) : rgb(0xbcc7c1), true);
  }
}

inline std::string_view tsunamiStatusText(BulletinCoverage coverage, bool hasActive) {
  if (hasActive) {
    switch (coverage) {
      case BulletinCoverage::Complete: return "津波警報・注意報 発表中";
      case BulletinCoverage::Partial: return "発表あり・一部未確認";
      case BulletinCoverage::Unavailable: return "最終確認時の発表";
    }
  }
  switch (coverage) {
    case BulletinCoverage::Complete: return "津波警報・注意報 発表なし";
    case BulletinCoverage::Partial: return "確認範囲では発表なし・一部未確認";
    case BulletinCoverage::Unavailable: return "最新情報未取得";
  }
  return "最新情報未取得";
}

inline std::string_view weatherStatusText(bool fresh, bool partial, bool hasBulletins, bool hasWarning) {
  if (hasBulletins) {
    if (!fresh) return hasWarning ? "気象警報 最終確認時の発表" : "気象注意報 最終確認時の発表";
    if (partial) return hasWarning ? "気象警報 発表中・一部未確認" : "気象注意報 発表中・一部未確認";
    return hasWarning ? "気象警報 発表中" : "気象注意報 発表中";
  }
  if (!fresh) return "気象警報・注意報 最新情報未取得";
  if (partial) return "確認範囲では発表なし・一部未確認";
  return "気象警報・注意報 発表なし";
}

inline constexpr disaster_map::Rect seismicMap{48,264,730,382},weatherMap{48,263,730,383};

struct EewNotice {
  char event[41]{}, hypocenter[121]{}, intensity[16]{};
  eew::Kind kind = eew::Kind::Warning;
  eew::Target target = eew::Target::Unknown;
  bool canceled = false;
  int64_t reportedAt = 0;
  uint32_t received = 0;
  size_t activeCount = 0;
  uint64_t serial=0;
  char receivedTime[9]{};
  bool muted=false,training=false;
};

inline void actionButton(Canvas& c, int x, int y, int w, int h, std::string_view label,
                         Color accent, Color panel, int font = 24);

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
    actionButton(c,x,719,202,58,labels[i],selected?rgb(0xd4b887):rgb(0xbcc7c1),
                 selected?rgb(0x20302b):rgb(0x0b1112),26);
    if(selected)c.rect(x+12,719,178,3,rgb(0xd4b887));
  }
  actionButton(c,1008,719,232,58,"閉じる ×",rgb(0xf1f0e9),rgb(0x20302b),27);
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
                         Color accent, Color panel, int font) {
  c.rect(x,y,w,h,panel);
  c.rect(x,y+h-2,w,2,accent);
  const auto fitted=uitext::fitText(label,w-28,font,std::min(17,font),0);
  c.text(x + w / 2, y + h / 2 + fitted.size / 3, fitted.size, fitted.value, accent, false, true);
}

inline void intensityBadge(Canvas& c,int x,int y,const char* value,int radius=22){int rank=eew::intensityRank(value);c.circle({x,y},radius,rank<0?rgb(0x526575):disaster_map::intensityColor(rank));const int size=rank>=5?19:28;c.text(x,y+size/2,size,rank<0?"--":disaster_map::intensityLabel(rank),rgb(0x10222e),false,true);}

inline constexpr UiRect eewMute{40,682,720,94},eewNext{780,682,208,94},eewClose{1008,682,232,94};
inline constexpr UiRect mapToggle{1010,668,230,46},weatherNext{1060,619,180,44},quakeNext{1085,538,145,44};
inline void action(Canvas& c,UiRect r,std::string_view text,Color color,int px=24) {
  actionButton(c,r.x,r.y,r.w,r.h,text,color,rgb(0x20302b),px);
}

inline void bulletin(Canvas& c,const EewNotice& e,bool connected,bool major,
    const std::string& stamp,bool gap,bool portrait) {
  const auto p=observatory::palette(true);
  const int w=portrait?704:1184;
  const bool forecast=e.kind==eew::Kind::Forecast;
  const auto accent=e.canceled?p.accent:forecast?p.warn:p.alert;
  const auto target=e.target==eew::Target::In?"監視地域が対象です":e.target==eew::Target::Out?
    "監視地域外の発表":"監視地域を確認できません";
  const auto report=(e.canceled?"取消前の発表　":"気象庁発表　")+stamp+
    (e.serial?"　第"+std::to_string(e.serial)+"報":std::string{});
  observatory::header(c,p,portrait,"防災",report+
    (e.receivedTime[0]?std::string("　受信 ")+e.receivedTime:std::string{}));
  c.rect(0,132,c.width(),50,e.canceled&&!e.training?p.soft:p.danger);
  observatory::label(c,48,167,w,e.training?"訓練・合成データ　実際の警報ではありません":
    e.canceled?"発表取消":target,25,e.training?p.alert:accent);
  observatory::label(c,48,257,w,e.canceled?"緊急地震速報　発表取消":
    forecast?"緊急地震速報（予報）":"緊急地震速報（警報）",52,accent);
  const auto epicenter=e.hypocenter[0]?std::string("震央　")+e.hypocenter:"震央情報　未確認";
  observatory::label(c,48,316,w,epicenter,29,p.muted);
  const bool intensity=!e.canceled&&forecast&&e.intensity[0];
  const int rank=intensity?eew::intensityRank(e.intensity):-1;
  const int hero=portrait||e.canceled?w:550;
  if(intensity){
    observatory::label(c,48,499,hero,rank<0?e.intensity:disaster_map::intensityLabel(rank),140,accent);
    observatory::label(c,48,553,hero,"予想震度",28,p.muted);
  }else if(e.canceled){
    observatory::label(c,48,406,hero,"先の速報は取り消されました",38,p.ink);
  }else{
    observatory::label(c,48,portrait?500:473,hero,e.target==eew::Target::In?"対象地域":
      e.target==eew::Target::Out?"対象外":"対象未確認",portrait?124:113,accent);
    observatory::label(c,48,portrait?558:531,hero,target,29,p.ink);
  }
  const int x=portrait||e.canceled?48:649,span=portrait||e.canceled?w:583;
  const int top=e.canceled?(portrait?562:445):(portrait?617:332);
  const int rowHeight=portrait?44:55;
  const auto row=[&](int i,const char* name,std::string_view value,Color color){
    const int y=top+i*rowHeight;
    c.rect(x,y,span,1,p.rule);
    observatory::label(c,x,y+31,110,name,23,p.muted);
    observatory::label(c,x+118,y+31,span-118,value,25,color,false,true);
  };
  row(0,e.canceled?"受信":"対象地域",e.canceled?(e.receivedTime[0]?e.receivedTime:"時刻未確認"):target,p.ink);
  row(1,e.canceled?"対象":"発表",e.canceled?"発表取消":stamp,p.ink);
  row(2,"通信",connected?(gap?"接続中・未受信区間あり":"接続中"):"切断・復旧待ち",connected&&!gap?p.secondary:p.warn);
  if(!e.canceled)row(3,"音声",e.muted?"消音済み":"消音していません",e.muted?p.muted:p.accent);
  if(e.activeCount>1) {
    const int y=e.canceled?438:portrait?596:565;
    observatory::label(c,48,y,hero,std::to_string(e.activeCount)+" 件の速報",22,p.muted);
  }
  if(major){
    const int y=portrait?787:593;
    c.rect(48,y,w,portrait?105:74,p.danger);
    observatory::label(c,64,y+47,w-32,portrait?"津波情報発表中":"津波情報発表中　海岸・河川の周辺では公式情報を確認",29,p.alert);
    if(portrait)observatory::label(c,64,y+86,w-32,"海岸・河川の周辺では公式情報を確認",23,p.ink);
  }
}
inline void renderEewDetail(Canvas& c,int,const EewNotice& e,bool connected,
                           bool majorTsunami,const std::string& reportedAt,bool gap=false) {
  bulletin(c,e,connected,majorTsunami,reportedAt,gap,false);
  if(!e.canceled)action(c,eewMute,e.muted?"消音済み":"音を止める",rgb(0xe8c18d),36);
  if(e.activeCount>1)action(c,eewNext,"次の速報",rgb(0xf1f0e9),27);
  action(c,eewClose,"閉じる",rgb(0xf1f0e9),29);
}

inline void renderQuakeMap(Canvas& c,const history::Entry& e,const history::Detail* detail,
    const disaster_map::Viewport& viewport,const std::vector<disaster_map::MapPoint>& points,
    const disaster_map::GeoPoint* local,unsigned offset,bool lastKnown,bool fixed,bool canceled,
    bool majorTsunami,const std::string& timestamp) {
  const auto p=observatory::palette(true);
  observatory::header(c,p,false,"防災","地震情報　震度地図");
  observatory::label(c,48,232,1184,canceled?"地震情報　発表取消":
    std::string("地震情報　")+(e.hypocenter[0]?e.hypocenter:"震央未確認"),41,p.ink);
  constexpr auto map=seismicMap;
  disaster_map::renderBase(c,viewport,map);
  disaster_map::renderPoints(c,viewport,points,map.x,map.y,map.w,map.h);
  if(e.coordinates)disaster_map::renderMarker(c,viewport,map,{e.latitude,e.longitude},true);
  if(local)disaster_map::renderMarker(c,viewport,map,*local,false);

  const auto row=[&](int i,std::string_view title,std::string_view value,Color color=rgb(0xf1f0e9)) {
    const int y=264+i*44;
    c.rect(817,y,415,1,p.rule);
    observatory::label(c,817,y+30,147,title,23,p.muted);
    observatory::label(c,969,y+30,263,value,25,color,false,true);
  };
  const int rank=eew::intensityRank(e.intensity);
  row(0,"最大震度",rank>=0?disaster_map::intensityLabel(rank):"未確認",
      rank>=0?disaster_map::intensityColor(rank):p.muted);
  row(1,"規模",e.magnitude>=0?"M "+number(e.magnitude,1):"未確認");
  row(2,"深さ",e.depth>=0?number(e.depth,0)+" km":"未確認");
  row(3,e.occurred[0]?"発生":"発表",timestamp);
  row(4,lastKnown?"最終測位地域":"監視地域",
      e.localIntensity[0]?std::string("震度 ")+e.localIntensity:"未確認",p.accent);
  row(5,"津波情報",majorTsunami?"発表情報あり":"確認中",majorTsunami?p.alert:p.muted);
  observatory::label(c,817,556,250,"観測地域・観測点",22,p.accent);
  if(detail&&detail->count>2)action(c,quakeNext,"次の観測",p.accent,22);
  if(detail){
    for(size_t n=0;n<2&&offset+n<detail->count;++n){
      const auto& obs=detail->observations[offset+n];
      observatory::label(c,817,609+int(n)*35,291,obs.name,22,p.muted);
      observatory::label(c,1112,609+int(n)*35,120,std::string("震度 ")+obs.intensity,22,p.ink,false,true);
    }
  }else observatory::label(c,817,609,415,"観測値取得中",23,p.muted);

  c.text(48,658,17,"青丸＝地域代表点　×＝震央",p.muted);
  const char* controls[]={"自動",lastKnown?"最終測位":fixed?"設定地域":"現在地","全国"};
  for(int n=0;n<3;++n)action(c,{514+n*153,667,145,45},controls[n],p.accent);
  action(c,{30,667,250,45},"一覧に戻る",p.ink,27);
  navigation(c,2);
}

inline void renderWeatherAlert(Canvas& c, int, const ambient::WeatherAlerts& a, bool fresh,
                             int page, std::string (*formatTimestamp)(time_t)) {
  const auto p=observatory::palette(true);
  const bool major=a.count&&a.alerts[0].severity>=2;
  const auto tone=major?p.alert:a.count?p.warn:p.muted;
  const auto heading=weatherStatusText(fresh,a.meta.partial,a.count!=0,major);
  observatory::header(c,p,false,"防災",heading,!fresh||a.meta.partial);
  if(a.count)c.text(1232,104,24,std::to_string(a.total)+" 件",p.ink,true);
  c.rect(0,132,1280,50,major?p.danger:p.soft);
  c.text(48,167,24,fresh?"気象庁発表":"最終確認時の情報",tone);
  observatory::label(c,48,239,1184,"気象警報",42,p.ink);
  const auto area=std::string(a.areaName[0]?a.areaName:"監視地域未確認")+
    (a.lastKnown?"（最終測位）":a.fixed?"（固定監視地域）":fresh?"（現在地）":"（前回の監視地域）");
  observatory::label(c,48,280,1184,area,25,p.muted);
  const auto row=[&](int n,const ambient::WeatherAlert& item,bool primary){
    const int y=301+int(n)*71;
    const auto color=item.severity>=2?p.alert:p.warn;
    c.rect(48,y,1184,1,p.rule);
    c.rect(48,y+11,3,51,color);
    observatory::label(c,66,y+47,710,item.name,primary?42:31,primary?color:p.ink);
    observatory::label(c,786,y+47,446,
      item.issuedAt?"発表　"+formatTimestamp(item.issuedAt):"発表時刻　未確認・継続",24,p.muted,false,true);
  };
  if(a.count)row(0,a.alerts[0],true);
  else observatory::label(c,48,366,1184,heading,42,tone);
  const size_t first=1+size_t(page)*3;
  for(size_t n=0;n<3&&first+n<a.count;++n)row(n+1,a.alerts[first+n],false);
  observatory::label(c,48,620,650,
      a.meta.fetchedAt?"最終確認　"+formatTimestamp(a.meta.fetchedAt):"最終確認　未取得",23,p.muted);
  if(!fresh||a.meta.partial)observatory::label(c,48,653,650,
      !fresh?"最新情報を取得できていません":"一部の情報を確認できていません",24,p.warn);
  if(a.count>4)action(c,weatherNext,std::to_string(page+1)+" / "+std::to_string((a.count+1)/3)+"　次へ",p.ink,22);
  c.text(48,695,22,"補助表示　気象庁の公式防災情報を確認してください",p.muted);
  action(c,mapToggle,"区域地図",p.accent);
  navigation(c,0);
}

template <typename HistoryTime>
inline void renderTsunamiMap(Canvas& c, const ambient::Tsunami* selected, const unsigned (&counts)[4],
                             const std::vector<disaster_map::Coast>& coasts, const disaster_map::Viewport& viewport,
                             const disaster_map::GeoPoint* local, bool resolved, bool connected,
                             bool evacuate, HistoryTime historyTime,
                             BulletinCoverage coverage = BulletinCoverage::Unavailable) {
  const auto p=observatory::palette(true);
  const bool active=selected||counts[0]||counts[1]||counts[2]||counts[3];
  const auto status=tsunamiStatusText(coverage,active);
  const auto tone=evacuate?p.alert:active?p.warn:p.muted;
  observatory::header(c,p,false,"防災",status,coverage!=BulletinCoverage::Complete);
  c.rect(0,132,1280,50,active?p.danger:p.soft);
  if(evacuate)observatory::label(c,48,166,1184,"海岸や川から離れ、高い所へ避難",29,p.alert);
  else observatory::label(c,48,166,1184,status,25,tone);
  observatory::label(c,48,232,1184,selected?std::string(selected->kind)+"　"+selected->name:"津波情報",41,tone);
  constexpr auto map=seismicMap;
  disaster_map::renderBase(c,viewport,map,coasts);
  if(local)disaster_map::renderMarker(c,viewport,map,*local,false);

  const auto row=[&](int n,std::string_view name,std::string_view value,Color color) {
    const int y=264+n*59;
    c.rect(817,y,415,1,p.rule);
    observatory::label(c,817,y+38,174,name,22,p.muted);
    observatory::label(c,998,y+38,234,value,24,color,false,true);
  };
  if(active||coverage!=BulletinCoverage::Complete){
    row(0,"第1波到達予想",selected&&selected->arrival[0]?selected->arrival:"未確認",p.ink);
    row(1,"予想最大波高",selected&&selected->wave[0]?selected->wave:"未確認",tone);
    row(2,"観測情報",selected&&selected->stationWave[0]?selected->stationWave:"未発表または未確認",p.ink);
    row(3,"発表",selected?historyTime(selected->reportedAt):"時刻未確認",p.ink);
    const char* relation=selected&&selected->local?"監視地域の関連沿岸":
      resolved&&coverage==BulletinCoverage::Complete?"地域との対応確認済み":"当地との対応未確認";
    observatory::label(c,817,527,415,relation,23,p.muted);
  }else observatory::label(c,817,329,415,"気象庁の津波情報を確認済みです",27,p.ink);
  action(c,kTsunamiAreasButton,"全国の発表情報一覧",p.accent,23);
  observatory::label(c,817,621,415,coverage==BulletinCoverage::Partial?
      "部分取得　未確認区域は解除を意味しません":"紫 大津波　赤 警報　黄 注意報",20,
      coverage==BulletinCoverage::Partial?p.warn:p.muted);
  observatory::label(c,817,648,415,"大津波 "+std::to_string(counts[3])+"区　警報 "+
      std::to_string(counts[2])+"区　注意報 "+std::to_string(counts[1])+"区",21,p.muted);
  action(c,kTsunamiNationalButton,"全国",p.accent,25);
  c.text(1232,696,21,connected?"受信中":"更新停止",p.muted,true);
  action(c,kTsunamiMuteButton,"消音",p.ink,22);
  action(c,kTsunamiAcknowledgeButton,"既読",p.ink,22);
  action(c,kTsunamiHistoryButton,"発表履歴",p.ink,22);
  navigation(c,3);
}

inline std::string typhoonMapMetrics(const ambient::TyphoonPoint& point) {
  std::string text;
  if(point.pressure>=0)text="中心気圧 "+std::to_string(point.pressure)+" hPa";
  if(point.wind>=0){
    if(!text.empty())text+="　";
    text+="最大風速 "+std::to_string(point.wind)+" m/s";
  }
  return text;
}

inline void drawTyphoonTrack(Canvas& c,const ambient::TyphoonStorm& storm,disaster_map::Rect map){
  std::vector<disaster_map::GeoPoint> points;
  for(size_t i=0;i<storm.count;++i){
    const auto& point=storm.points[i];
    if(point.coordinates)points.push_back({point.latitude,point.longitude});
  }
  disaster_map::Viewport view;
  if(!points.empty())view.bounds=disaster_map::boundsOf(points,4.);
  disaster_map::renderBase(c,view,map);
  const auto bounds=disaster_map::effective(view,map.w,map.h);
  for(size_t i=1;i<storm.count;++i){
    const auto& previous=storm.points[i-1];
    const auto& current=storm.points[i];
    if(previous.coordinates&&current.coordinates){
      disaster_map::clippedLine(c,map,
        disaster_map::project({previous.latitude,previous.longitude},bounds,map.w,map.h),
        disaster_map::project({current.latitude,current.longitude},bounds,map.w,map.h),rgb(0x9eb7bd),2);
    }
  }
  for(size_t i=0;i<storm.count;++i){
    const auto& point=storm.points[i];
    if(!point.coordinates)continue;
    const disaster_map::GeoPoint center{point.latitude,point.longitude};
    disaster_map::renderRadius(c,view,map,center,point.radius,rgb(0x8ad9ff),2);
    disaster_map::renderRadius(c,view,map,center,point.stormRadius,rgb(0xf07768),3);
    disaster_map::renderRadius(c,view,map,center,point.warningRadius,rgb(0xf3be67),2);
    disaster_map::renderMarker(c,view,map,center,i==0);
  }
}

inline std::string typhoonMotion(const ambient::TyphoonPoint& point) {
  std::string value=point.direction;
  if(point.speed>=0){
    if(!value.empty())value+=' ';
    value+=std::to_string(point.speed)+" km/h";
  }
  return value;
}

template <typename HistoryTime>
inline void renderTyphoonMap(Canvas& c,const ambient::TyphoonStorm& storm,HistoryTime historyTime) {
  const auto p=observatory::palette(true);
  observatory::header(c,p,false,"防災","気象庁　台風情報");
  observatory::label(c,48,231,1184,"台風予報地図",41,p.ink);
  drawTyphoonTrack(c,storm,weatherMap);
  observatory::label(c,48,689,730,"水色 予報円　赤 暴風域　黄 暴風警戒域",21,p.muted);
  const auto row=[&](int y,std::string_view name,std::string_view value){
    if(value.empty())return;
    c.rect(817,y,415,1,p.rule);
    observatory::label(c,817,y+32,146,name,22,p.muted);
    observatory::label(c,967,y+32,265,value,25,p.ink,false,true);
  };
  row(263,"台風",std::string(storm.number)+"　"+storm.name);
  row(311,"発表",historyTime(storm.reportedAt));
  if(storm.count){
    const auto& current=storm.points[0];
    if(current.pressure>=0)row(359,"中心気圧",std::to_string(current.pressure)+" hPa");
    if(current.wind>=0)row(407,"最大風速",std::to_string(current.wind)+" m/s");
    row(455,current.label,current.center);
  }
  for(size_t i=0;i<std::min<size_t>(storm.count,5);++i){
    const auto& point=storm.points[i];
    observatory::label(c,817,523+int(i)*30,108,point.label,20,p.muted);
    observatory::label(c,930,523+int(i)*30,302,historyTime(point.at),22,p.ink,false,true);
  }
  action(c,mapToggle,"台風本文",p.accent);
  navigation(c,1);
}
}  // namespace pixovue::disaster_render
