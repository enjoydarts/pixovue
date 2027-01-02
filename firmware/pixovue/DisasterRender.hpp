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
    c.text(c.width() - inset, baseline, label.size, label.value, rgb(0xbcc7c1), true);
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

inline constexpr disaster_map::Rect seismicMap{514,194,736,465},weatherMap{514,135,736,525};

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
inline constexpr UiRect mapToggle{1010,668,230,46},weatherNext{1060,619,180,44},quakeNext{325,488,145,44};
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
  c.rect(0,132,c.width(),50,e.canceled?p.soft:p.danger);
  observatory::label(c,48,167,w,e.training?"訓練・合成データ　実際の警報ではありません":
    e.canceled?"発表取消":target,25,accent);
  observatory::label(c,48,257,w,e.canceled?"緊急地震速報　発表取消":
    forecast?"緊急地震速報（予報）":"緊急地震速報（警報）",52,accent);
  const auto epicenter=e.hypocenter[0]?std::string("震央　")+e.hypocenter:"震央情報　未確認";
  observatory::label(c,48,316,w,epicenter,29,p.muted);
  const bool intensity=!e.canceled&&forecast&&e.intensity[0];
  const int rank=intensity?eew::intensityRank(e.intensity):-1;
  const int hero=portrait?w:550;
  if(intensity){
    observatory::label(c,48,499,hero,rank<0?e.intensity:disaster_map::intensityLabel(rank),140,accent);
    observatory::label(c,48,553,hero,"予想震度",28,p.muted);
  }else if(e.canceled){
    observatory::label(c,48,429,hero,"先の速報は取り消されました",38,p.ink);
  }else{
    observatory::label(c,48,443,hero,e.target==eew::Target::In?"対象地域":
      e.target==eew::Target::Out?"対象外":"対象未確認",82,accent);
    observatory::label(c,48,522,hero,target,32,p.ink);
  }
  const int x=portrait?48:649,span=portrait?w:583,top=portrait?593:339;
  const auto row=[&](int i,const char* name,std::string_view value,Color color){
    const int y=top+i*59;
    c.rect(x,y,span,1,p.rule);
    observatory::label(c,x,y+40,106,name,23,p.muted);
    observatory::label(c,x+114,y+40,span-114,value,25,color,false,true);
  };
  row(0,"対象",e.canceled?"発表取消":target,p.ink);
  row(1,"通信",connected?(gap?"接続中・未受信区間あり":"接続中"):"切断・復旧待ち",connected&&!gap?p.secondary:p.warn);
  if(e.activeCount>1)row(2,"速報",std::to_string(e.activeCount)+" 件の速報",p.accent);
  if(major){
    const int y=portrait?783:578;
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
    const auto ink=rgb(0xf1f0e9),sub=rgb(0xbcc7c1),accent=rgb(0xd4b887),panel=rgb(0x20302b);
    const disaster_map::GeoPoint epicenter{e.latitude,e.longitude};
    c.fill(rgb(0x0b1112));c.text(48,77,34,"地震情報　震度地図",ink);c.rect(48,106,1184,1,rgb(0x344540));
    home::label(c,53,156,411,canceled?"発表取消":e.hypocenter[0]?e.hypocenter:"震央未確認",36,ink);
    c.text(1224,151,23,"青丸＝地域代表点　×＝震央",sub,true);
    constexpr auto map=seismicMap;disaster_map::renderBase(c,viewport,map);
    disaster_map::renderPoints(c,viewport,points,map.x,map.y,map.w,map.h);
    if(e.coordinates)disaster_map::renderMarker(c,viewport,map,epicenter,true);
    if(local)disaster_map::renderMarker(c,viewport,map,*local,false);
    c.alphaRect(490,194,2,465,sub,60);
    c.text(52,232,25,"全国最大震度",sub);
    intensityBadge(c,410,226,e.intensity,24);
    const auto row=[&](int y,std::string_view title,std::string_view value,Color color=rgb(0xf1f0e9)){
      c.rect(52,y-28,410,1,rgb(0x344540));
      home::label(c,52,y,152,title,23,sub);
      const auto text=uitext::fitText(value,252,25,18,0);
      c.text(464,y,text.size,text.value,color,true);
    };
    row(286,"規模",e.magnitude>=0?"M "+number(e.magnitude,1):"未確認");
    row(333,"深さ",e.depth>=0?number(e.depth,0)+" km":"未確認");
    row(380,e.occurred[0]?"発生":"発表",timestamp);
    row(427,lastKnown?"最終測位地域":"監視地域",
        e.localIntensity[0]?std::string("震度 ")+e.localIntensity:"未確認",accent);
    row(474,"津波情報",majorTsunami?"発表情報あり":"確認中");
    c.text(52,512,25,"観測地域・観測点",accent);if(detail&&detail->count>2)action(c,quakeNext,"次へ",accent,22);
    if(detail){for(size_t i=0;i<2&&offset+i<detail->count;++i){const auto& obs=detail->observations[offset+i];int y=562+int(i)*40;home::label(c,52,y,280,obs.name,22,sub);c.text(464,y,22,std::string("震度 ")+obs.intensity,ink,true);}}
    else c.text(52,562,23,"観測値取得中",sub);
    const char* controls[]={"自動",lastKnown?"最終測位":fixed?"設定地域":"現在地","全国"};for(int i=0;i<3;++i){int x=514+i*153;c.rect(x,667,145,45,panel);c.text(x+72,697,25,controls[i],accent,false,true);}
    c.rect(30,667,250,45,panel);c.text(155,697,27,"一覧に戻る",ink,false,true);navigation(c,2);
  }

inline void renderWeatherAlert(Canvas& c, int, const ambient::WeatherAlerts& a, bool fresh,
                             int page, std::string (*formatTimestamp)(time_t)) {
  const auto ink=rgb(0xf1f0e9), sub=rgb(0xbcc7c1);
  const bool major=a.count&&a.alerts[0].severity>=2;
  const bool advisory=a.count&&!major;
  const Color accent=major?rgb(0xf07768):advisory?rgb(0xe9bc5c):rgb(0xa8bac7);
  c.fill(rgb(0x0b1112));
  c.text(48,65,32,"防災　気象警報",ink);
  const auto heading=weatherStatusText(fresh,a.meta.partial,a.count!=0,major);
  home::label(c,48,106,980,heading,24,sub);
  if(a.count)c.text(1232,106,24,std::to_string(a.total)+" 件",ink,true);
  c.rect(48,123,1184,1,rgb(0x344540));
  c.rect(0,132,1280,50,major?rgb(0x25191a):rgb(0x20302b));
  c.text(48,167,24,fresh?"気象庁発表":"最終確認時の情報",accent);
  if(a.count){
    const auto& top=a.alerts[0];
    home::label(c,48,270,1184,top.name,65,accent);
    home::label(c,48,330,1184,std::string(a.areaName)+(a.lastKnown?"（最終測位）":a.fixed?"（固定監視地域）":fresh?"（現在地）":"（前回の監視地域）"),35,ink);
    c.text(72,379,25,top.issuedAt?"発表　"+formatTimestamp(top.issuedAt):"発表時刻　未確認・継続",sub);
  }else{
    c.text(72,270,52,fresh?(a.meta.partial?"確認範囲では発表なし":"発表なし"):"最新情報を取得できません",ink);
    c.text(72,334,35,a.areaName[0]?a.areaName:"監視地域未確認",sub);
  }
  c.text(1200,379,24,a.meta.fetchedAt?"最終確認　"+formatTimestamp(a.meta.fetchedAt):"最終確認　未取得",sub,true);
  if(!fresh || a.meta.partial)c.text(60,446,29,!fresh?"最新情報を取得できていません": "一部の情報を確認できていません",rgb(0xe6bb78));
  const size_t first=1+size_t(page)*3;
  for(size_t i=0;i<3&&first+i<a.count;++i){
    const auto& item=a.alerts[first+i];int y=478+int(i)*58;
    c.rect(48,y-26,1184,1,rgb(0x344540));
    c.rect(40,y-26,5,49,item.severity>=2?rgb(0xe47969):rgb(0xb8a15e));
    home::label(c,62,y+10,830,item.name,30,ink);
    c.text(1210,y+10,23,item.issuedAt?formatTimestamp(item.issuedAt):"発表時刻未確認",sub,true);
  }
  if(a.count>4){const size_t pages=(a.count-1+2)/3;action(c,weatherNext,std::to_string(page+1)+" / "+std::to_string(pages)+"　次へ",ink,22);}
  c.text(60,695,22,"補助表示　気象庁の公式防災情報を確認してください",sub);
  action(c,mapToggle,"区域地図",ink);
  navigation(c, 0);
}

template <typename HistoryTime>
inline void renderTsunamiMap(Canvas& c, const ambient::Tsunami* selected, const unsigned (&counts)[4],
                             const std::vector<disaster_map::Coast>& coasts, const disaster_map::Viewport& viewport,
                             const disaster_map::GeoPoint* local, bool resolved, bool connected,
                             bool evacuate, HistoryTime historyTime,
                             BulletinCoverage coverage = BulletinCoverage::Unavailable) {
  const auto ink=rgb(0xf1f0e9),sub=rgb(0xbcc7c1),accent=rgb(0xd4b887),panel=rgb(0x20302b);
  const bool hasActive = selected != nullptr || counts[0] || counts[1] || counts[2] || counts[3];
  std::string status(tsunamiStatusText(coverage, hasActive));
  if (selected) status += "　" + historyTime(selected->reportedAt);
  c.fill(rgb(0x0b1112));
  c.text(42,87,38,"津波情報",ink);
  c.text(1220,87,20,status,sub,true);
  c.rect(30,107,1220,74,selected?rgb(0x25191a):panel);
  paragraph(c,50,156,34,evacuate?700:1150,1,selected?std::string(selected->kind)+"　"+selected->name:status,ink);
  if(evacuate)c.text(1225,152,27,"海岸や川から離れ、高い所へ避難",rgb(0xffc1b2),true);
  constexpr auto map=seismicMap;
  disaster_map::renderBase(c, viewport, map, coasts);
  if(local)disaster_map::renderMarker(c, viewport, map, *local, false);
  c.rect(493,194,1,465,rgb(0x344540));
  if(coverage==BulletinCoverage::Partial)
    home::label(c,48,662,442,"部分取得　未確認区域は解除を意味しません",18,rgb(0xe8c18d));
  if (!hasActive && coverage == BulletinCoverage::Complete) {
    c.text(53,246,26,"現在の発表状況",sub);
    paragraph(c,53,304,34,410,3,"津波警報・注意報は発表されていません",ink);
    c.line({53,390},{470,390},rgb(0x344540),1);
    paragraph(c,53,435,25,410,3,"気象庁の津波情報を確認済みです",sub);
  } else {
    c.text(53,233,24,"第1波到達予想 / 予報区",sub);
    c.text(53,284,38,selected&&selected->arrival[0]?selected->arrival:"未確認",ink);
    c.text(53,332,24,"予想される最大の波の高さ",sub);
    c.text(53,384,40,selected&&selected->wave[0]?selected->wave:"未確認",rgb(0xffb2a2));
    c.text(53,432,23,"観測情報 / 観測地点",sub);
    c.text(53,475,30,selected&&selected->stationWave[0]?selected->stationWave:"未発表または未確認",ink);
    const char* relation = selected && selected->local ? "監視地域の関連沿岸"
                         : resolved && coverage == BulletinCoverage::Complete ? "地域との対応確認済み"
                         : "当地との対応未確認";
    c.text(53,522,24,relation,sub);
  }
  actionButton(c,kTsunamiAreasButton.x,kTsunamiAreasButton.y,kTsunamiAreasButton.w,kTsunamiAreasButton.h,"全国の発表情報一覧",accent,rgb(0x20302b),23);
  c.text(53,635,20,"大津波 "+std::to_string(counts[3])+"区　警報 "+std::to_string(counts[2])+"区　注意報 "+std::to_string(counts[1])+"区",ink);
  actionButton(c,kTsunamiNationalButton.x,kTsunamiNationalButton.y,kTsunamiNationalButton.w,kTsunamiNationalButton.h,"全国",accent,panel,25);
  c.text(686,696,22,"紫 大津波　赤 警報　黄 注意報",ink);c.text(1220,696,18,connected?"受信中":"更新停止",sub,true);
  actionButton(c,kTsunamiMuteButton.x,kTsunamiMuteButton.y,kTsunamiMuteButton.w,kTsunamiMuteButton.h,"消音",ink,panel,22);
  actionButton(c,kTsunamiAcknowledgeButton.x,kTsunamiAcknowledgeButton.y,kTsunamiAcknowledgeButton.w,kTsunamiAcknowledgeButton.h,"既読",ink,panel,22);
  actionButton(c,kTsunamiHistoryButton.x,kTsunamiHistoryButton.y,kTsunamiHistoryButton.w,kTsunamiHistoryButton.h,"発表履歴",ink,panel,22);navigation(c, 3);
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

template <typename HistoryTime>
inline void renderTyphoonMap(Canvas& c, const ambient::TyphoonStorm& storm, HistoryTime historyTime) {
  const auto ink=rgb(0xf1f0e9),sub=rgb(0xbcc7c1);c.fill(rgb(0x0b1112));c.text(48,78,34,"台風情報　予報地図",ink);c.rect(48,123,1184,1,rgb(0x344540));
  std::vector<disaster_map::GeoPoint> points;
  for(size_t i=0;i<storm.count;++i)if(storm.points[i].coordinates)points.push_back({storm.points[i].latitude,storm.points[i].longitude});
  disaster_map::Viewport viewport;if(!points.empty())viewport.bounds=disaster_map::boundsOf(points,4.);
  constexpr auto map=weatherMap;disaster_map::renderBase(c,viewport,map);
  for(size_t i=0;i<storm.count;++i){const auto& p=storm.points[i];if(!p.coordinates)continue;disaster_map::GeoPoint center{p.latitude,p.longitude};
    disaster_map::renderRadius(c,viewport,map,center,p.radius,rgb(0x8ad9ff),2);
    disaster_map::renderRadius(c,viewport,map,center,p.stormRadius,rgb(0xf07768),3);
    disaster_map::renderRadius(c,viewport,map,center,p.warningRadius,rgb(0xf3be67),2);
    disaster_map::renderMarker(c,viewport,map,center,i==0);
  }
  paragraph(c,50,185,30,430,1,std::string(storm.number)+"　"+storm.name,ink);paragraph(c,50,225,24,430,1,storm.classification,sub);
  for(size_t i=0;i<std::min<size_t>(storm.count,5);++i){const auto& p=storm.points[i];c.text(50,276+int(i)*62,22,std::string(p.label)+"　"+historyTime(p.at),sub);paragraph(c,50,302+int(i)*62,23,430,1,p.center,ink);}
  if(storm.count) {
    const auto metrics=uitext::wrapPixels(typhoonMapMetrics(storm.points[0]),430,22,2);
    for(size_t i=0;i<metrics.size();++i)home::label(c,50,597+int(i)*30,430,metrics[i],22,sub);
  }
  c.text(514,695,20,"水色 予報円　赤 暴風域　黄 暴風警戒域",sub);
  action(c,mapToggle,"台風本文",ink);navigation(c, 1);
}

}  // namespace pixovue::disaster_render
