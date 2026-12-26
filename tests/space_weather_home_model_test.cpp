#include "SpaceWeatherHomeModel.hpp"
#include <cassert>
#include <cstring>

namespace {
using namespace pixovue;
using namespace pixovue::spacehome;
constexpr int64_t now = 1'800'000'000;
const scenedata::SpaceWeather emptySpaceWeather{};
void feed(spacealert::Snapshot& s, const char* name) {
  auto& h=s.sources[s.sourceCount++]; std::strncpy(h.source,name,sizeof(h.source)-1);
  std::strcpy(h.state,"fresh"); h.lastSuccessAt=now; h.observedAt=now;
}
void setup(spacealert::Snapshot& s,bool synthetic=false,bool truncated=false) {
  s.valid=true; s.synthetic=synthetic; s.coverage=spacealert::Coverage::Fresh; s.truncated=truncated;
  feed(s,"noaa-alerts"); feed(s,"noaa-kp"); feed(s,"noaa-xray"); feed(s,"noaa-protons");
}
void event(spacealert::Snapshot& s,const char* id,const char* family,uint8_t level,
           spacealert::Origin origin,spacealert::Kind kind=spacealert::Kind::Published,
           spacealert::Lifecycle life=spacealert::Lifecycle::Alert) {
  auto& e=s.active[s.activeCount++]; std::strncpy(e.id,id,sizeof(e.id)-1); std::strncpy(e.family,family,sizeof(e.family)-1);
  e.origin=origin; e.kind=kind; e.lifecycle=life; e.level=level; e.eventAt=e.issuedAt=e.evidenceAt=now;
  std::strcpy(e.summaryJa,"fixture");
}
void kp(scenedata::SpaceWeather& d,float value,int64_t at=now,scenedata::KpKind kind=scenedata::KpKind::Observed) {
  d.meta.available=true; d.meta.fetchedAt=now; d.kp.valid=true; d.kp.kind=kind; d.kp.value=value; d.kp.time=at;
}
Model run(const scenedata::SpaceWeather& d,const spacealert::Snapshot* s,Focus& f,uint32_t ms=0,bool synthetic=false) {
  Model m{}; select(m,d,s,s?s->coverage:spacealert::Coverage::Unknown,now,ms,f,synthetic); return m;
}
}
int main() {
  // H01: synthetic event snapshots stay isolated from live selection.
  { spacealert::Snapshot s{}; setup(s,true); event(s,"fixture-g3","geomagnetic",3,spacealert::Origin::Official);
    scenedata::SpaceWeather d{}; kp(d,2); Focus f{}; auto m=run(d,&s,f);
    assert(m.primary.family==Family::Geomagnetic && m.primary.origin==Origin::Observed && m.primary.tier==0); }
  // H02: capped recent history does not invalidate a fresh active official alert.
  { spacealert::Snapshot s{}; setup(s,false,true); event(s,"flare-x2","flare",2,spacealert::Origin::Official);
    Focus f{}; auto m=run(emptySpaceWeather,&s,f); assert(m.primary.family==Family::Flare && m.primary.origin==Origin::Official);
    assert(m.primary.tier==2 && std::strstr(m.footerRight,"一部未確認")); }
  // H03: forecast-only entries are ignored as active evidence.
  { spacealert::Snapshot s{}; setup(s); event(s,"future-g4","geomagnetic",4,spacealert::Origin::Official,spacealert::Kind::Forecast);
    scenedata::SpaceWeather d{}; kp(d,2); Focus f{}; auto m=run(d,&s,f);
    assert(m.primary.origin==Origin::Observed && m.primary.tier==0); }
  // H04: a fresh Kp baseline replaces a remembered stale higher tier.
  { scenedata::SpaceWeather d{}; kp(d,2.3f); Focus f{}; f.valid=true; f.family=Family::Radiation; f.tier=3;
    f.lastKnown.family=Family::Radiation; f.lastKnown.tier=3; f.lastKnown.origin=Origin::Official;
    std::strcpy(f.lastKnown.value,"S3"); auto m=run(d,nullptr,f);
    assert(m.primary.family==Family::Geomagnetic && m.primary.origin==Origin::Observed);
    assert(m.primary.state==ValueState::Below && std::strstr(m.primary.value,"2.3")); }
  // A same-tier official bulletin can replace observed focus after 60 seconds.
  // The other official family at the same tier does not displace valid focus.
  { spacealert::Snapshot s{}; setup(s);
    event(s,"radiation-a","radiation",2,spacealert::Origin::Derived,spacealert::Kind::Observed,spacealert::Lifecycle::Observed);
    Focus f{}; assert(run(emptySpaceWeather,&s,f,1000).primary.family==Family::Radiation);
    event(s,"geomagnetic-a","geomagnetic",2,spacealert::Origin::Official);
    assert(run(emptySpaceWeather,&s,f,2000).primary.family==Family::Radiation);
    assert(run(emptySpaceWeather,&s,f,62'000).primary.family==Family::Geomagnetic);
    event(s,"radio-a","radio",2,spacealert::Origin::Official);
    assert(run(emptySpaceWeather,&s,f,125'000).primary.family==Family::Geomagnetic);
    event(s,"radio-b","radio",4,spacealert::Origin::Official);
    const auto raised=run(emptySpaceWeather,&s,f,126'000);
    assert(raised.primary.family==Family::Radio&&raised.primary.tier==4); }
  // H06: highest event in a family wins and keeps the event key.
  { spacealert::Snapshot s{}; setup(s); event(s,"low","flare",1,spacealert::Origin::Official);
    event(s,"high","flare",3,spacealert::Origin::Official); Focus f{}; auto m=run(emptySpaceWeather,&s,f);
    assert(m.primary.tier==3 && !std::strcmp(m.primary.eventKey,"high")); }
  { spacealert::Snapshot s{}; setup(s); event(s,"gen-a","geomagnetic",3,spacealert::Origin::Official);
    auto& live=s.active[0];
    std::strcpy(live.correlationId,"storm-a");
    s.recentCount=1; s.recent[0]=live; s.recent[0].lifecycle=spacealert::Lifecycle::Canceled;
    scenedata::SpaceWeather d{}; kp(d,2.3f); Focus f{};
    assert(run(d,&s,f).primary.state==ValueState::Below); }
  { spacealert::Snapshot s{}; setup(s);
    event(s,"geo-g3","geomagnetic",3,spacealert::Origin::Official);
    event(s,"solar-s4","radiation",4,spacealert::Origin::Official);
    auto& unmatched=s.active[2];
    event(s,"unverified-ionosphere","ionosphere",5,spacealert::Origin::Official);
    std::strcpy(unmatched.summaryJa,"未確認の国内参考値");
    Focus f{}; const auto m=run(emptySpaceWeather,&s,f);
    assert(m.primary.family==Family::Radiation&&m.primary.level==4);
    assert(m.rows[4].state==ValueState::Unknown); }
  { spacealert::Snapshot s{}; setup(s);
    event(s,"flare","flare",3,spacealert::Origin::Official);
    event(s,"radio","radio",3,spacealert::Origin::Official);
    std::strcpy(s.active[0].correlationId,"same-episode");
    std::strcpy(s.active[1].correlationId,"same-episode");
    Focus f{}; const auto m=run(emptySpaceWeather,&s,f);
    assert(m.rows[0].state==ValueState::Current&&m.rows[2].state==ValueState::Current);
    assert(std::strstr(m.footerRight,"1件")); }
  // H07: negative Bz stays signed; Kp chart filters old points and masks forecast points.
  { scenedata::SpaceWeather d{}; kp(d,2); d.magneticBzValid=true; d.magneticBz=-8.4f; d.magneticAt=now;
    d.historyCount=3; d.history[0]={now-49*3600,8,scenedata::KpKind::Observed,true};
    d.history[1]={now-24*3600,2,scenedata::KpKind::Observed,true};
    d.history[2]={now-3600,3,scenedata::KpKind::Forecast,true}; Focus f{}; auto m=run(d,nullptr,f);
    assert(!std::strcmp(m.auxiliary[1].value,"-8.4")); assert(m.trendCount==2&&m.trend[0].valid&&!m.trend[1].valid); }
  // H08: below threshold retains the real class without inventing an event tier.
  { scenedata::SpaceWeather d{}; d.meta.available=true; d.meta.fetchedAt=now; d.xrayValid=true;
    d.xrayAt=now; d.xrayFlux=9.9e-6f; std::strcpy(d.xrayClass,"C9.9"); Focus f{}; auto m=run(d,nullptr,f);
    assert(m.rows[0].state==ValueState::Below && !std::strcmp(m.rows[0].value,"C9.9"));
    assert(m.primary.family==Family::Geomagnetic && m.primary.state==ValueState::Unknown); }
  // H09: a real zero PFU is current data and opens the radiation detail from the lower PFU card.
  { scenedata::SpaceWeather d{};d.meta.available=true;d.meta.fetchedAt=now;d.protonValid=true;d.protonPfu=0;d.protonObservedAt=now;
    d.protonHistoryCount=2;d.protonHistory[0]={now-3600,0,true};d.protonHistory[1]={now,2.5f,true};Focus f{};const auto m=run(d,nullptr,f);
    assert(m.auxiliary[2].state==ValueState::Current&&!std::strcmp(m.auxiliary[2].value,"0.0"));
    scenedata::SpaceWeather absent{};Focus g{};const auto unknown=run(absent,nullptr,g);
    assert(unknown.auxiliary[2].state==ValueState::Unknown); }
  // H10: imported foF2 availability is reported without turning it into an I-scale alert.
  { scenedata::SpaceWeather d{};d.meta.available=true;d.meta.fetchedAt=now;d.nict.valid=true;
    d.nict.sourceCount=1;std::strcpy(d.nict.sources[0].id,"nict_wdc_archive");
    std::strcpy(d.nict.sources[0].state,"imported");d.nict.stationCount=4;
    for(size_t i=0;i<4;++i){d.nict.stations[i].hasFoF2=true;d.nict.stations[i].foF2MHz=2.5f;
      d.nict.stations[i].observedAt=now-10*3600;}
    Focus f{};const auto m=run(d,nullptr,f);
    assert(m.rows[4].state==ValueState::Stale&&!std::strcmp(m.rows[4].label,"電離圏観測"));
    assert(!std::strcmp(m.rows[4].value,"4局")&&!std::strcmp(m.rows[4].source,"NICT WDC"));
    assert(std::strstr(m.rows[4].status,"WDC前回観測")&&m.rows[4].observedAt==now-10*3600); }
  // H11: the five home rows retain measured values when their feeds age out.
  // This mirrors the production mix: stale X-ray/Kp, fresh sub-threshold proton data,
  // and imported historical ionosphere samples. Values and timestamps are synthetic.
  { scenedata::SpaceWeather d{};d.meta.available=true;d.meta.fetchedAt=now;d.xrayValid=true;
    d.xrayAt=now-15*60;d.xrayFlux=4.3e-7f;std::strcpy(d.xrayClass,"B4.3");
    d.kp.valid=true;d.kp.kind=scenedata::KpKind::Estimated;d.kp.value=3.3f;d.kp.time=now-2*3600;
    d.protonValid=true;d.protonPfu=0.3f;d.protonObservedAt=now-10*60;
    d.nict.valid=true;d.nict.sourceCount=1;std::strcpy(d.nict.sources[0].id,"nict_wdc_archive");
    std::strcpy(d.nict.sources[0].state,"imported");d.nict.stationCount=4;
    for(size_t i=0;i<4;++i){auto& station=d.nict.stations[i];station.station[0]='A'+static_cast<char>(i);
      station.pointCount=1;station.points[0].epoch=now-12*3600;station.points[0].value=4.0f;
      station.points[0].hasValue=true;}
    Focus f{};const auto m=run(d,nullptr,f);
    assert(m.rows[0].state==ValueState::Stale&&!std::strcmp(m.rows[0].value,"B4.3")&&m.rows[0].observedAt==now-15*60);
    assert(m.rows[1].state==ValueState::Stale&&!std::strcmp(m.rows[1].value,"3.3")&&
           std::strstr(m.rows[1].status,"前回推定")&&m.rows[1].observedAt==now-2*3600);
    assert(m.rows[2].state==ValueState::Stale&&!std::strcmp(m.rows[2].value,"閾値未満")&&
           std::strstr(m.rows[2].status,"前回換算"));
    assert(m.rows[3].state==ValueState::Below&&!std::strcmp(m.rows[3].value,"閾値未満")&&
           std::strstr(m.rows[3].status,"陽子実測"));
    assert(m.rows[4].state==ValueState::Stale&&!std::strcmp(m.rows[4].value,"4局")&&
           !std::strcmp(m.rows[4].source,"NICT WDC")&&m.rows[4].observedAt==now-12*3600); }
  // An above-threshold X-ray sample keeps its previous radio level as it ages.
  { scenedata::SpaceWeather d{};d.meta.available=true;d.meta.fetchedAt=now;d.xrayValid=true;
    d.xrayAt=now-301;d.xrayFlux=1.2e-4f;std::strcpy(d.xrayClass,"X1.2");
    Focus f{};const auto previous=run(d,nullptr,f);
    assert(previous.rows[2].state==ValueState::Stale&&previous.rows[2].level==3&&
           !std::strcmp(previous.rows[2].value,"R3相当")&&previous.rows[2].observedAt==d.xrayAt);
    assert(previous.primary.state==ValueState::Unknown&&!f.valid);
    spacealert::Snapshot s{};setup(s);event(s,"fixture-r2","radio",2,spacealert::Origin::Official);
    const auto official=run(d,&s,f);
    assert(official.rows[2].state==ValueState::Current&&official.rows[2].origin==Origin::Official&&
           !std::strcmp(official.rows[2].value,"R2")); }
  // A station containing only null placeholders is not counted as an observation.
  { scenedata::SpaceWeather d{};d.meta.available=true;d.meta.fetchedAt=now;d.nict.valid=true;
    d.nict.sourceCount=1;std::strcpy(d.nict.sources[0].id,"nict_wdc_archive");
    std::strcpy(d.nict.sources[0].state,"imported");d.nict.stationCount=1;
    d.nict.stations[0].observedAt=now;d.nict.stations[0].pointCount=2;
    d.nict.stations[0].points[0].epoch=now-3600;d.nict.stations[0].points[1].epoch=now;
    Focus f{};const auto m=run(d,nullptr,f);
    assert(m.rows[4].state==ValueState::Unknown&&!std::strcmp(m.rows[4].value,"--")); }
}
