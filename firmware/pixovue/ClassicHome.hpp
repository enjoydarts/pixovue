#pragma once
#include "ObservatoryClassic.hpp"
#include "ObservatoryIndoor.hpp"
#include "HomePrimary.hpp"
#include "NewsRender.hpp"

namespace pixovue {
inline void drawHomeTime(Canvas& c,const Data& d) {
  observatory::clockTime(c,d,false);
}

inline bool renderHome(Canvas& c,SceneId s,const Data& d,bool notificationVisible=false) {
  using namespace home;
  if(observatory::classicScene(c,s,d,false,notificationVisible))return true;
  // Legacy data-only previews. The product uses the service renderer.
  if(s!=SceneId::Journey&&s!=SceneId::Cost)return false;
  c.fill(observatory::palette(d).bg);
  switch(s) {
    case SceneId::Journey: {
      header(c,"今日の移動",d.journey);
      metric(c,d.journeyDistanceValid?number(d.journeyDistanceKm,1):"--","km");
      const bool map=d.journeyMap && c.mapPng(762,112,364,364,d.journeyMap.get(),d.journeyMapSize);
      if(!map)label(c,802,316,380,"地図未取得",36);
      const auto point=[](Point p){return Point{762+p.x*364/1000,112+p.y*364/1000};};
      const auto valid=[](Point p){return p.x>=0&&p.y>=0&&p.x<=1000&&p.y<=1000;};
      if(map && d.journeyRouteStatus!="insufficient") {
        for(size_t i=1;i<d.journeyPath.size();++i) {
          const auto a=d.journeyPath[i-1],b=d.journeyPath[i];
          if(valid(a)&&valid(b))c.line(point(a),point(b),rgb(0x2366be),4);
        }
        for(const auto p:d.journeyPath)if(valid(p))c.circle(point(p),6,rgb(0x4ca9ff));
      }
      divider(c);
      column(c,0,2,"更新時刻",d.journeyObserved.empty()?"未確認":d.journeyObserved);
      column(c,1,2,"移動軌跡",d.journeyRouteStatus=="insufficient"?"表示できる移動区間なし":
             d.journeyPath.empty()?"未取得":map?"表示中":"地図未取得");
      footer(c,d.journey.empty()
        ?"国土地理院の地理院タイルを加工して作成　https://maps.gsi.go.jp/development/siyou.html"
        :"出典：「位置参照情報ダウンロードサービス」（国土交通省）を加工して作成\n国土地理院の地理院タイルを加工して作成　https://maps.gsi.go.jp/development/siyou.html",
        notificationVisible);
      break;
    }
    case SceneId::Cost: {
      const auto amount=[&](double value) {
        if(!d.costValid)return std::string("--");
        if(value>0 && value<.0001)return std::string("<0.0001");
        return number(value,value>0 && value<.01?4:2);
      };
      header(c,"Sifto 利用コスト",d.costObserved);
      metric(c,amount(d.todayUsd),"USD",64,360,645,177);
      label(c,68,450,620,"今日の推定額",40,ink);
      label(c,779,233,410,"今月の累計",32);
      metric(c,amount(d.monthUsd),"USD",779,345,437,94);
      divider(c);
      column(c,0,2,d.costDate,d.costValid?std::to_string(d.todayCalls)+" 回":"未取得");
      column(c,1,2,d.costMonth,d.costValid?std::to_string(d.monthCalls)+" 回":"未取得");
      footer(c,"API 呼び出し回数と推定費用",notificationVisible);
      break;
    }
    default:return false;
  }
  return true;
}
} // namespace pixovue
