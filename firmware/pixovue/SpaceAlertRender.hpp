#pragma once
#include <cstdio>
#include <ctime>
#include <string>
#include "SpaceAlertData.hpp"
#include "UiControls.hpp"
#include "ObservatoryStyle.hpp"
namespace pixovue::spacealert::render {
inline std::string localTime(int64_t epoch) {
  if (epoch <= 0) return "時刻未確認";
  const time_t at = static_cast<time_t>(epoch + 9 * 3600);
  struct tm value{};
  if (!gmtime_r(&at, &value)) return "時刻未確認";
  char out[24]{};
  strftime(out, sizeof(out), "%m/%d %H:%M JST", &value);
  return out;
}
inline const char* coverageLabel(Coverage c) {
  switch (c) {
    case Coverage::Fresh:
      return "最新データを確認";
    case Coverage::Partial:
      return "一部データのみ確認";
    case Coverage::Disabled:
      return "配信停止中";
    case Coverage::Unknown:
      return "現在の状態を未確認";
  }
  return "現在の状態を未確認";
}
inline const char* originLabel(const Event& e) {
  if (e.origin == Origin::Official) return "NOAA SWPC";
  return e.kind == Kind::Published ? "NOAA公表値" : "Pixovue観測判定";
}
inline const char* lifecycleLabel(Lifecycle s) {
  switch (s) {
    case Lifecycle::Alert:
      return "速報中";
    case Lifecycle::Watch:
      return "監視情報";
    case Lifecycle::Warning:
      return "警戒情報";
    case Lifecycle::Observed:
      return "観測判定";
    case Lifecycle::Ended:
      return "終了";
    case Lifecycle::Canceled:
      return "取消";
    case Lifecycle::Expired:
      return "期限終了";
    case Lifecycle::Downgraded:
      return "引下げ";
    case Lifecycle::Conflict:
      return "内容確認中";
  }
  return "未確認";
}
inline void header(Canvas& c, const controls::Palette& p, const Snapshot& s, Coverage coverage, const char* title) {
  c.rect(48, 184, 1184, 1, p.grid);
  c.text(72, 167, 26, title, p.ink);
  c.text(1208, 165, 20, coverageLabel(s.valid ? coverage : Coverage::Unknown),
         s.valid && coverage == Coverage::Fresh ? home::info : home::caution, true);
  c.text(72, 206, 17, "最終取得 " + localTime(s.revision ? s.snapshotAt : 0), p.muted);
  if (s.synthetic) c.text(1208, 206, 17, "合成データ", home::caution, true);
}
inline const char* kindLabel(Kind k) {
  switch (k) {
    case Kind::Observed:
      return "観測";
    case Kind::Estimated:
      return "推定";
    case Kind::Forecast:
      return "予報";
    case Kind::Published:
      return "公式発表";
  }
  return "種別未確認";
}
inline void eventCard(Canvas& c,const controls::Palette& p,const Event& e,int x,int y,int w) {
  const bool official=e.origin==Origin::Official;
  c.rect(x,y,w,1,p.grid);
  observatory::label(c,x,y+28,w,std::string(originLabel(e))+" / "+kindLabel(e.kind)+" / "+
                     lifecycleLabel(e.lifecycle)+" "+std::to_string(e.level),20,official?home::info:p.accent);
  observatory::label(c,x,y+65,w,e.summaryJa,24,p.ink);
  const std::string source=e.sourceRef[0]?std::string(e.sourceRef)+" / ":"";
  observatory::label(c,x,y+97,w,source+(official?"発表 ":"観測 ")+
                     localTime(official?e.issuedAt:e.evidenceAt),18,p.muted);
}
inline void eventRow(Canvas& c,const controls::Palette& p,const Event& e,int y) {
  const bool official=e.origin==Origin::Official;
  const auto accent=official?home::info:p.accent;
  const auto at=official?e.issuedAt:e.evidenceAt;
  c.rect(641,y,591,1,p.grid);
  observatory::label(c,641,y+24,114,std::string(official?"発表 ":"観測 ")+localTime(at),17,p.muted);
  observatory::label(c,765,y+24,342,e.summaryJa,21,p.ink);
  observatory::label(c,765,y+46,342,std::string(originLabel(e))+" / "+kindLabel(e.kind)+" / "+e.sourceRef,17,p.muted);
  observatory::label(c,1112,y+30,120,std::string(lifecycleLabel(e.lifecycle))+" "+std::to_string(e.level),
                     21,accent,false,true);
}
inline void alerts(Canvas& c, const controls::Palette& p, const Snapshot& s, Coverage coverage, bool history) {
  header(c, p, s, coverage, history ? "速報履歴" : "宇宙天気速報");
  if (s.valid && coverage == Coverage::Unknown)
    c.text(1208, 230, 17, "保存済み情報 / 現況未確認", home::caution, true);
  if (!s.valid || coverage == Coverage::Disabled) {
    c.text(640, 410, 34, coverage == Coverage::Disabled ? "速報配信を停止中" : "現在の状態を未確認",
           p.muted, false, true);
    return;
  }
  const Event* rows[8]{};
  size_t count = 0;
  if (history) {
    for (size_t i = 0; i < s.recentCount && count < 8; ++i) rows[count++] = &s.recent[i];
  } else {
    for (size_t i = 0; i < s.activeCount && count < 8; ++i) rows[count++] = &s.active[i];
  }
  if (!count) {
    c.text(640, 390, 36, history ? "履歴はありません" : "有効な速報はありません", p.ink, false, true);
    c.text(640, 438, 21, coverage == Coverage::Fresh ? "取得できた範囲の情報です" : "現在の状態を未確認",
           p.muted, false, true);
    return;
  }
  const size_t total=history?s.recentCount:s.activeCount;
  observatory::label(c,48,270,540,history?"受信した速報履歴":"受信した掲載速報",26,p.muted);
  home::metric(c,std::to_string(total),"件",48,413,532,140,p.ink);
  if(coverage!=Coverage::Fresh)
    observatory::label(c,48,473,545,"保存済み情報　・　現在の状態は未確認",23,home::caution);
  for(size_t i=0;i<count;++i)eventRow(c,p,*rows[i],235+int(i)*55);
  if (s.truncated||(!history&&s.activeCount>count)) c.text(1208, 698, 18, "一部のみ表示", p.accent, true);
}
inline const char* nictStationName(const char* stationId) {
  if (!std::strcmp(stationId, "WK546")) return "稚内 WK546";
  if (!std::strcmp(stationId, "TO536")) return "国分寺 TO536";
  if (!std::strcmp(stationId, "YG431")) return "山川 YG431";
  if (!std::strcmp(stationId, "OK426")) return "大宜味 OK426";
  return stationId;
}
inline void stationRow(Canvas& c,const controls::Palette& p,const NictStation* station,const char* stationId,
                       int y,int64_t now) {
  c.rect(641,y,591,1,p.grid);
  c.text(641,y+28,23,nictStationName(station?station->station:stationId),p.ink);
  if(!station){
    c.text(1232,y+28,23,"観測値 未取得",p.muted,true);
    c.text(641,y+53,17,"観測点の値を確認できていません",home::caution);
    return;
  }
  const NictPoint* previousValue=nullptr;
  if(!station->hasFoF2)for(size_t i=station->pointCount;i>0;--i)
    if(station->points[i-1].hasValue){previousValue=&station->points[i-1];break;}
  const bool hasDisplayValue=station->hasFoF2||previousValue;
  const int64_t displayedAt=station->hasFoF2?station->observedAt:previousValue?previousValue->epoch:station->observedAt;
  const float displayedValue=station->hasFoF2?station->foF2MHz:previousValue?previousValue->value:0;
  if(hasDisplayValue){
    char value[32]{};
    std::snprintf(value, sizeof(value), station->hasFoF2?"%.2f MHz":"前回 %.2f MHz", displayedValue);
    observatory::label(c,973,y+27,259,value,24,p.ink,false,true);
  }else c.text(1232,y+28,22,"最新 foF2 未取得",p.muted,true);
  const bool archived=displayedAt<=0||displayedAt>now||now-displayedAt>3*3600;
  c.text(641,y+55,16, std::string(archived?"アーカイブ / 前回 ":"観測 ")+localTime(displayedAt), p.muted);
  if (station->pointCount < 2) return;
  float minimum = 100.f, maximum = 0.f;
  bool any = false;
  for (size_t i = 0; i < station->pointCount; ++i)
    if (station->points[i].hasValue) {
      minimum = std::min(minimum, station->points[i].value);
      maximum = std::max(maximum, station->points[i].value);
      any = true;
    }
  if (!any) return;
  const float span = std::max(0.5f, maximum - minimum);
  const int left=959,top=y+38,width=262,height=24;
  c.rect(left, top + height, width, 1, p.grid);
  const float step = float(width) / std::max(1, int(station->pointCount) - 1);
  bool hasPrevious = false;
  Point previous{};
  for (size_t i = 0; i < station->pointCount; ++i) {
    const auto& point = station->points[i];
    if (!point.hasValue) {
      hasPrevious = false;
      continue;
    }
    const Point current{left + int(std::lround(i * step)),
                        top + height - int(std::lround((point.value - minimum) / span * height))};
    if (hasPrevious) c.line(previous, current, home::info, 3);
    c.circle(current, 3, home::info);
    previous = current;
    hasPrevious = true;
  }
}
inline bool importedWdc(const NictPublicSnapshot* nict) {
  if(!nict||!nict->valid||nict->synthetic)return false;
  for(size_t i=0;i<nict->sourceCount;++i)
    if(!std::strcmp(nict->sources[i].id,"nict_wdc_archive")&&
       !std::strcmp(nict->sources[i].state,"imported"))return true;
  return false;
}
inline void domestic(Canvas& c, const controls::Palette& p, const NictPublicSnapshot* nict,int64_t now) {
  c.rect(48,184,1184,1,p.grid);
  c.text(72,167,26,"国内電離圏 / NICT WDC",p.ink);
  const bool imported=importedWdc(nict);
  const bool showStations=imported||(nict&&nict->valid&&nict->synthetic);
  const unsigned count=imported?unsigned(nict->stationCount):0;
  c.text(1208,165,20,imported?std::string("アーカイブ / ")+std::to_string(count)+"観測点":nict&&nict->synthetic?"合成データ":"観測データ未取得",imported?home::info:home::caution,true);
  c.text(72,206,17,imported?"公式WDC観測値 / I-scaleの公式速報とは別の観測データ":nict&&nict->synthetic?"テスト用の合成観測値":"公式I-scale未連携 / NICT WDC観測データ未取得",p.muted);
  static constexpr const char* stationIds[] = {"WK546", "TO536", "YG431", "OK426"};
  observatory::label(c,48,258,545,"国内電離圏の対象観測局",27,p.muted);
  home::metric(c,std::to_string(std::size(stationIds)),"局",48,397,540,144,p.ink);
  observatory::label(c,48,455,540,showStations?"foF2 観測値　・　周波数 MHz":"観測値は未取得",23,p.muted);
  for (int i = 0; i < 4; ++i) {
    const NictStation* station = nullptr;
    if (showStations)
      for (size_t j = 0; j < nict->stationCount; ++j)
        if (!std::strcmp(nict->stations[j].station, stationIds[i])) station = &nict->stations[j];
    stationRow(c,p,station,stationIds[i],224+i*72,now);
  }
  c.rect(48,520,1184,1,p.grid);
  c.text(76, 557, 20, "放射線観測（SEDA）", p.ink);
  if (nict && nict->radiationCount) {
    for (size_t i = 0; i < nict->radiationCount; ++i) {
      const auto& row = nict->radiation[i];
      char radiationValue[44]{};
      std::snprintf(radiationValue, sizeof(radiationValue), "%+.3g %s", row.value, row.unit);
      const int y = 592 + int(i) * 38;
      c.text(76, y, 19, !std::strcmp(row.particle, "electron") ? "電子" : "プロトン", home::info);
      c.text(184, y, 19, radiationValue, p.ink);
      c.text(592, y, 14, std::string(row.channel) + (nict->synthetic ? " / 合成試験値" : " / " + std::string(row.quality)), p.muted, true);
    }
  } else {
    c.text(76, 600, 18, "SEDA の観測値は未取得", home::caution);
  }
  c.rect(640,536,1,139,p.grid);
  c.text(672, 557, 20, "宇宙天気レポート", p.ink);
  const NictReport* dailyReport=nullptr;
  if(nict&&nict->valid&&!nict->synthetic)
    for(size_t i=0;i<nict->reportCount;++i)
      if(!std::strcmp(nict->reports[i].category,"daily")&&nict->reports[i].issuedAt>0&&nict->reports[i].receivedAt>0)
        dailyReport=&nict->reports[i];
  if(dailyReport) {
    home::label(c,672,591,350,dailyReport->label,16,p.ink);
    c.text(1030,591,15,"日報",home::info,true);
    c.text(672,626,15,std::string("発表 ")+localTime(dailyReport->issuedAt),p.muted);
    c.text(1204,626,15,std::string("受信 ")+localTime(dailyReport->receivedAt),p.muted,true);
  } else if (nict && nict->reportCount) {
    for (size_t i = 0; i < nict->reportCount; ++i) {
      const auto& report = nict->reports[i];
      const int y = 596 + int(i) * 36;
      c.text(672, y, 16, std::string("受信 ") + localTime(report.receivedAt), p.muted);
      home::label(c, 842, y, 360, report.label, 18, p.ink);
    }
  } else {
    c.text(672, 600, 18, "メール配信データは未取得", home::caution);
  }
}
inline void page(Canvas& c, const Snapshot& s, bool dark, int mode, Coverage coverage) {
  const auto p = controls::palette(dark);
  if (mode == 4)
    domestic(c, p, s.valid&&s.nict.valid?&s.nict:nullptr,s.snapshotAt);
  else
    alerts(c, p, s, coverage, mode == 3);
}
inline void page(Canvas& c, const Snapshot& s, bool dark, int mode = 2) { page(c, s, dark, mode, s.coverage); }
inline constexpr home::Rect portraitClose{283,1129,234,52};
inline constexpr home::Rect landscapeClose{423,649,434,52};
inline const char* interruptFamily(const Event& e) {
  const std::string_view family=e.family;
  if(family=="geomagnetic")return "地磁気活動";
  if(family=="radiation")return "太陽放射線";
  if(family=="radio")return "電波環境";
  if(family=="flare")return "太陽フレア";
  if(family=="ionosphere")return "電離圏";
  return "宇宙天気";
}
inline void interrupt(Canvas& c,const Event& e) {
  const bool vertical=c.width()<c.height();
  const int width=c.width()-96;
  const bool official=e.origin==Origin::Official;
  constexpr auto p=observatory::palette(true);
  const auto accent=e.level>=3?p.alert:e.level>0?p.warn:official?p.secondary:p.accent;
  observatory::header(c,p,vertical,"宇宙天気速報","割り込み速報");
  c.alphaRect(48,137,width,47,accent,32);
  observatory::label(c,63,169,width-30,std::string(originLabel(e))+"　・　"+kindLabel(e.kind)+
    "　・　"+lifecycleLabel(e.lifecycle),22,accent);
  observatory::label(c,48,vertical?296:284,width,std::string(interruptFamily(e))+"　レベル "+
                     std::to_string(e.level),vertical?60:64,accent);
  const auto lines=uitext::wrapPixels(e.summaryJa,width,34,vertical?7:3);
  for(size_t i=0;i<lines.size();++i)
    observatory::label(c,48,(vertical?385:366)+int(i)*47,width,lines[i],34,p.ink);
  const int facts=vertical?743:511;
  c.rect(48,facts,width,1,p.rule);
  observatory::label(c,48,facts+39,width/2,std::string(official?"発表":"観測"),24,p.muted);
  observatory::label(c,48+width/2,facts+39,width/2,localTime(official?e.issuedAt:e.evidenceAt),25,p.ink,false,true);
  c.rect(48,facts+59,width,1,p.rule);
  observatory::label(c,48,facts+98,width/2,"情報元",24,p.muted);
  observatory::label(c,48+width/2,facts+98,width/2,
    e.sourceRef[0]?e.sourceRef:originLabel(e),23,p.ink,false,true);
  const auto b=vertical?portraitClose:landscapeClose;
  c.rect(48,b.y,width,1,p.rule);
  observatory::label(c,b.x,b.y+35,b.w,"閉じる",24,p.accent,true);
  observatory::footer(c,p,vertical,false,official?"公式発表　・　通信や測位への影響の可能性":
    "観測判定　・　公式速報は提供元で確認");
}
}  // namespace pixovue::spacealert::render
