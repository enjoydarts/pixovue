#pragma once
#include "InternetHealthData.hpp"
#include "InfraWorldMap.hpp"
#include "DisasterMap.hpp"
#include "render.hpp"
#include <ctime>

namespace pixovue::internet_health {
inline Color qualityColor(Quality q,State s){if(q!=Quality::Fresh)return rgb(0x778493);switch(s){case State::WithinBaseline:return rgb(0x58b69a);case State::Watch:return rgb(0xd6ad58);case State::SuspectedDegradation:return rgb(0xe08d57);default:return rgb(0x778493);}}
inline const char* stateText(State s){switch(s){case State::WithinBaseline:return "通常範囲（観測対象）";case State::Watch:return "観測上の変動";case State::SuspectedDegradation:return "観測上の変動疑い";default:return "データ不足・未観測";}}
inline const char* familyStateText(const Family& f){return f.state==State::Unknown&&f.quality==Quality::Fresh&&!f.baselineReady?"基準作成中":stateText(f.state);}
inline const char* reasonText(Reason r){switch(r){case Reason::LowCoverage:return "対象Probeの観測率不足";case Reason::TooFewAsns:return "観測網の多様性不足";case Reason::NoSamples:return "この期間の観測なし";case Reason::FetchFailed:return "取得失敗";case Reason::SchemaInvalid:return "データ形式を確認できません";case Reason::BaselineWarming:return "比較基準を作成中";case Reason::MetadataStale:return "Probe情報が古い";case Reason::CohortChanged:return "対象集合が変更され基準を再作成中";case Reason::Unsupported:return "このアドレスファミリーは未対応";case Reason::Budget:return "観測枠のため一時停止中";case Reason::Stale:return "過去の観測";case Reason::DuplicateConflict:return "重複データに不整合";case Reason::TargetChanged:return "観測対象が変更されました";default:return "";}}
inline const Family* family(const Country* c,bool ipv6){if(!c)return nullptr;return ipv6?&c->v6:&c->v4;}
inline const Root* selectedRoot(const Family* f,size_t index){return f&&index<kRoots?&f->roots[index]:nullptr;}
inline std::string lossText(const Root* r){if(!r||!r->sent)return "—";char out[24]{};snprintf(out,sizeof(out),"%.1f%%",100.0*(r->sent-r->received)/r->sent);return out;}
inline std::string atText(int64_t value){if(!value)return "時刻未確認";const time_t t=static_cast<time_t>(value-9*3600);struct tm tm{};gmtime_r(&t,&tm);char out[32]{};strftime(out,sizeof(out),"%m/%d %H:%M JST",&tm);return out;}
inline void worldMap(Canvas& c,const Snapshot& s,const char* selected,bool stale,int x,int y,int w,int h){
  const auto sea=rgb(0x172633),land=rgb(0x2b3b48),edge=rgb(0x556878);c.rect(x,y,w,h,sea);
  const auto rect=disaster_map::Rect{x,y,w,h};
  for(const auto& path:infra_world::paths){std::vector<Point> pts;pts.reserve(path.count);for(size_t i=0;i<path.count;++i){const auto p=infra_world::vertices[path.offset+i];pts.push_back({x+p.x*w/1000,y+p.y*h/600});}
    Color color=land;if(!path.hole){const auto* row=find(s,path.country);if(row)color=stale?rgb(0x707b84):qualityColor(row->v4.quality,row->v4.state);}std::vector<disaster_map::ScreenPoint> screen;screen.reserve(pts.size());for(auto point:pts)screen.push_back({double(point.x-x),double(point.y-y)});disaster_map::fillPolygon(c,rect,screen,path.hole?sea:color);for(size_t i=1;i<screen.size();++i)disaster_map::clippedLine(c,rect,screen[i-1],screen[i],edge,1);
  }
  for(const auto& p:infra_world::countries){const auto* row=find(s,p.country);const Point at{x+p.x*w/1000,y+p.y*h/600};if(p.tiny){if(row)c.circle(at,3,stale?rgb(0x707b84):qualityColor(row->v4.quality,row->v4.state));else c.circle(at,1,land);}if(selected&&!strcmp(selected,p.country)){c.circle(at,8,rgb(0xeaf1f5));c.circle(at,5,row&&!stale?qualityColor(row->v4.quality,row->v4.state):rgb(0x707b84));}}
}
inline void render(Canvas& c,const Snapshot& s,const char* selected,bool ipv6,size_t root,bool clockSynced,int64_t now,int width=1280,int height=800){
  const auto bg=rgb(0x101923),panel=rgb(0x182835),ink=rgb(0xeaf1f5),sub=rgb(0x9fb5c4),accent=rgb(0x73d9c7);c.fill(bg);
  c.text(32,52,36,"通信実測 / INTERNET HEALTH",ink);c.text(32,85,18,"RIPE Atlas 公開ProbeによるDNS root宛ICMP観測",sub);
  c.rect(900,20,126,52,ipv6?rgb(0x263744):panel);c.text(963,55,23,ipv6?"IPv6 選択":"IPv4 選択",ipv6?accent:ink,false,true);
  constexpr const char* labels[]={"A","F","K"};for(size_t i=0;i<3;++i){int x=1040+66*i;c.rect(x,20,56,52,root==i?rgb(0x36515d):panel);c.text(x+28,55,25,labels[i],root==i?accent:ink,false,true);}
  const auto* country=find(s,selected);const Family* f=family(country,ipv6);const auto* r=selectedRoot(f,root);
  const bool stale=s.stale||(s.expiresAt&&now>s.expiresAt);worldMap(c,s,selected,stale,32,104,824,476);
  c.rect(880,104,368,536,panel);c.text(902,142,31,country?std::string(country->code)+(ipv6?" / IPv6":" / IPv4"):"国を選択",ink);
  if(!clockSynced){c.text(902,190,22,"時刻未同期のため状態は未確認",sub);}
  else if(s.unavailable){c.text(902,194,28,"観測データ未取得",sub);c.text(902,236,20,"取得設定・接続を確認",sub);}
  else if(!f){c.text(902,194,25,"この国は未観測",sub);}
  else if(country&&!(ipv6?country->v6Supported:country->v4Supported)){c.text(902,194,25,"このAFの観測情報なし",sub);c.text(902,232,19,"未対応または対象未選定",sub);}
  else {
    c.text(902,184,22,familyStateText(*f),qualityColor(f->quality,f->state));
    if(stale||f->quality==Quality::Stale)c.text(902,214,20,"過去の観測です",rgb(0xb7c0c8));
    for(size_t i=0;i<kRoots;++i){const auto* item=selectedRoot(f,i);const char* quality=item&&item->quality==Quality::Fresh?"fresh":item&&item->quality==Quality::Partial?"partial":item&&item->quality==Quality::Stale?"stale":"unknown";const std::string value=item&&item->hasP50?std::to_string(int(item->p50+0.5f))+"ms":"—";c.text(902,252+28*int(i),16,std::string(labels[i])+"  "+value+" · loss "+lossText(item)+" · "+quality,item?qualityColor(item->quality,State::Unknown):sub);}
    if(r){c.text(902,354,20,std::string("Root ")+labels[root],accent);c.text(902,403,42,r->hasP50?std::to_string(int(r->p50+0.5f))+" ms":"—",ink);
      c.text(902,438,18,"RTT 中央値",sub);c.text(902,472,21,r->hasP95?"p95  "+std::to_string(int(r->p95+0.5f))+" ms":"p95  —",ink);
      c.text(902,507,21,"loss  "+lossText(r),ink);
      c.text(902,540,17,std::to_string(r->reporting)+"/"+std::to_string(r->expected)+" probes · "+std::to_string(r->asns)+" ASNs",sub);
      c.text(902,574,17,reasonText(r->reason),sub);
    }
    if(f->hasLastKnown)c.text(902,606,16,std::string("最終確認時: ")+stateText(f->lastKnownState)+" · "+atText(f->lastKnownAt),sub);
    else c.text(902,606,16,"国の状態は3 rootの品質を集約",sub);
  }
  const struct {const char* label;Color color;int x;} legend[]={{"通常範囲",rgb(0x58b69a),32},{"変動",rgb(0xd6ad58),186},{"変動疑い",rgb(0xe08d57),296},{"不足",rgb(0x778493),438},{"過去",rgb(0x535e67),540}};
  for(const auto& item:legend){c.circle({item.x+8,616},7,item.color);c.text(item.x+23,622,17,item.label,sub);}
  c.text(32,660,18,"窓 "+atText(s.windowStart)+" – "+atText(s.windowEnd)+"　取得 "+atText(s.fetchedAt),sub);
  c.text(32,700,18,"表示対象 "+std::to_string(s.count)+"か国 · IPv4/IPv6別。障害判定ではありません。",sub);
  c.text(32,742,18,s.synthetic?"RIPE Atlas (RIPE NCC) · SYNTHETIC FIXTURE":"RIPE Atlas (RIPE NCC) · 公開測定データ",accent);
  if(s.synthetic)c.rect(1000,710,248,48,rgb(0x69582f)),c.text(1124,742,20,"合成データ",rgb(0xffe4a6),false,true);
  if(stale)c.text(width-32,height-28,17,"過去値・更新されていません",rgb(0xc0c7ce),true);
  (void)now;
}
}
