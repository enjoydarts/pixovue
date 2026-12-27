#pragma once

#include "CellularSettings.hpp"
#include <array>
#include <algorithm>
#include <cmath>
#include <string_view>

namespace pixovue::cellular {

struct LocalFix {
  static constexpr uint32_t maxAgeMs = 20u * 60000;
  double latitude{}, longitude{}, hdop{}, altitudeM{}, speedKmh{};
  int64_t utc{};
  uint32_t receivedMs{};
  unsigned satellites{}, dimension{};
  bool expired = false;
  bool current(uint32_t now) const { return utc && !expired && now - receivedMs <= maxAgeMs; }
  void observeAge(uint32_t now) {
    // Keep a previously aged fix from looking new after an entire millis cycle.
    if (utc && now - receivedMs > maxAgeMs) expired = true;
  }
};

namespace gnss {
inline bool digits(std::string_view field, unsigned& value) {
  if (field.empty() || field.size()>6) return false;
  value=0;
  for (char c:field) {
    if (c<'0'||c>'9') return false;
    value=value*10+unsigned(c-'0');
  }
  return true;
}
inline bool number(std::string_view s, double& value, bool sign=false) {
  if (s.empty() || s.size()>18) return false;
  bool negative=s.front()=='-';
  if (sign && (negative || s.front()=='+')) s.remove_prefix(1);
  if (s.empty() || s.front()=='.' || s.back()=='.') return false;
  double n=0, scale=1;
  bool fraction=false;
  for (char c:s) {
    if (c=='.' && !fraction) { fraction=true; continue; }
    if (c<'0'||c>'9') return false;
    n=n*10+(c-'0');
    if (fraction) scale*=10;
  }
  value=(negative?-n:n)/scale;
  return std::isfinite(value);
}
inline int64_t timestamp(std::string_view clock, std::string_view date) {
  if (date.size()!=6 || clock.size()<6 || clock.size()>10) return 0;
  unsigned hms,dmy,frac;
  if (!digits(clock.substr(0,6),hms) || !digits(date,dmy) ||
      (clock.size()>6 && (clock[6]!='.' || !digits(clock.substr(7),frac)))) return 0;
  unsigned dd=dmy/10000, mm=dmy/100%100, yy=dmy%100;
  unsigned h=hms/10000, m=hms/100%100, s=hms%100;
  if (!dd || !mm || mm>12 || h>23 || m>59 || s>59) return 0;
  constexpr unsigned lengths[]={31,28,31,30,31,30,31,31,30,31,30,31};
  const auto daysIn=[&](unsigned i){return lengths[i-1]+(i==2 && yy%4==0);};
  if (dd>daysIn(mm)) return 0;
  unsigned days=365*yy+(yy+3)/4+dd-1;
  for (unsigned i=1;i<mm;++i) days+=daysIn(i);
  return 946684800LL+days*86400LL+h*3600+m*60+s;
}
inline std::string_view fieldLine(std::string_view response,std::string_view prefix) {
  std::string_view found;
  bool seen=false;
  while (!response.empty()) {
    const auto end=response.find_first_of("\r\n");
    auto line=response.substr(0,end);
    if (line.substr(0,prefix.size())==prefix) {
      if (seen) return {};
      seen=true;
      found=line.substr(prefix.size());
      while (!found.empty()&&found.front()==' ') found.remove_prefix(1);
    }
    if (end==response.npos) break;
    response.remove_prefix(end+1);
  }
  return found;
}
// EC2x QGPSLOC mode 2. Parse the full record before replacing a previous fix.
inline bool parse(std::string_view response, int64_t trustedUtc, uint32_t now, LocalFix& out) {
  auto line=fieldLine(response,"+QGPSLOC:");
  if (line.empty()||line.size()>190) return false;
  std::array<std::string_view,11> cols{};
  for (size_t i=0;i<cols.size();++i) {
    auto end=line.find(',');
    if ((i==10)!=(end==line.npos)) return false;
    cols[i]=line.substr(0,end);
    if (i<10) line.remove_prefix(end+1);
  }
  LocalFix f{};
  double course, knots;
  f.utc=timestamp(cols[0],cols[9]);
  if (!f.utc || (trustedUtc && (trustedUtc < f.utc-5 || trustedUtc > f.utc+120)) ||
      !number(cols[1],f.latitude,true) || std::abs(f.latitude)>90 ||
      !number(cols[2],f.longitude,true) || std::abs(f.longitude)>180 ||
      !number(cols[3],f.hdop) || f.hdop<=0 || f.hdop>999 ||
      !number(cols[4],f.altitudeM,true) || f.altitudeM< -1000 || f.altitudeM>100000 ||
      !digits(cols[5],f.dimension) || (f.dimension!=2 && f.dimension!=3) ||
      !number(cols[6],course) || course>=360 || !number(cols[7],f.speedKmh) || f.speedKmh>=10000 ||
      !number(cols[8],knots) || knots>=10000 ||
      !digits(cols[10],f.satellites) || !f.satellites || f.satellites>99) return false;
  f.receivedMs=now;
  out=f;
  return true;
}

enum class Command : uint8_t { None, Capabilities, State, Start, Location, End };
enum class State : uint8_t { Idle, Locating, Fixed, NoFix, Unsupported, Busy };
class Session {
 public:
  static constexpr uint32_t interval=5000, timeout=180000;
  LocalFix fix{};
  State state=State::Idle;
  uint32_t locationPolls() const { return locationPolls_; }
  uint32_t cme516Count() const { return cme516Count_; }
  uint32_t parserRejects() const { return parserRejects_; }
  unsigned attemptSatellites() const { return attemptSatellites_; }
  uint32_t attemptHdopHundredths() const { return attemptHdopHundredths_; }
  bool active() const { return step_!=Command::None; }
  bool owned() const { return owned_; }
  uint32_t elapsed(uint32_t now) const { return active()?now-start_:duration_; }
  bool due(uint32_t now) const { return !active() && (!scheduled_ || int32_t(now-next_)>=0); }
  void start(uint32_t now) {
    if (active()) return;
    endTries_=0; locationPolls_=cme516Count_=parserRejects_=0;
    attemptSatellites_=attemptHdopHundredths_=0;
    start_=next_=now; state=State::Locating; step_=Command::Capabilities; stopping_=false;
  }
  void clear(uint32_t now) {
    fix={}; scheduled_=false; misses_=0; state=State::Idle;
    locationPolls_=cme516Count_=parserRejects_=0;
    attemptSatellites_=attemptHdopHundredths_=0;
    stopping_=true;
    if (!inflight_) finish(now);
  }
  void disconnected(uint32_t now) {
    owned_=false; inflight_=false;
    if (active()) { if (!stopping_) state=State::NoFix; finish(now); }
  }
  Command poll(uint32_t now) {
    fix.observeAge(now);
    if (inflight_||!active()) return Command::None;
    if (step_!=Command::End && now-start_>=timeout) {
      state=State::NoFix; finish(now);
    }
    if (int32_t(now-next_)<0) return Command::None;
    return step_;
  }
  void sent(uint32_t id) {
    id_=id; inflight_=true;
    if (step_==Command::Location) ++locationPolls_;
  }
  void complete(uint32_t now,uint32_t id,bool ok,int cme,std::string_view response,int64_t utc) {
    if (!inflight_ || id!=id_) return;
    inflight_=false;
    if (step_==Command::End) {
      if (!ok && ++endTries_<3) { next_=now+interval; return; }
      if (!ok) state=State::Busy;
      owned_=false; finish(now); return;
    }
    if (step_==Command::Start && ok) owned_=true;
    if (stopping_) { finish(now); return; }
    if (now-start_>=timeout) { state=State::NoFix; finish(now); return; }
    if (!ok && !(step_==Command::Location && cme==516)) {
      // CME 4 is an explicit modem rejection. A missing reply or a failure
      // after the capability check does not establish lack of GNSS support.
      state=(step_==Command::Capabilities && cme==4) ? State::Unsupported : State::NoFix;
      finish(now); return;
    }
    if (step_==Command::Location && !ok && cme==516) ++cme516Count_;
    next_=now;
    switch (step_) {
      case Command::Capabilities:
        if (fieldLine(response,"+QGPS:").empty()) {state=State::NoFix;finish(now);}
        else step_=Command::State;
        break;
      case Command::State: {
        auto v=fieldLine(response,"+QGPS:");
        if (v=="0") step_=Command::Start;
        else if (v=="1") step_=Command::Location;
        else {state=State::NoFix;finish(now);}
        break;
      }
      case Command::Start: step_=Command::Location; next_=now+interval; break;
      case Command::Location: {
        LocalFix candidate{};
        if (ok && parse(response,utc,now,candidate) && candidate.utc>fix.utc) {
          fix=candidate; state=State::Fixed;
          attemptSatellites_=candidate.satellites;
          attemptHdopHundredths_=static_cast<uint32_t>(candidate.hdop*100.0+0.5);
          finish(now);
        } else {
          if (ok) ++parserRejects_;
          next_=now+interval;
        }
        break;
      }
      default: break;
    }
  }
 private:
  void finish(uint32_t now) {
    if (owned_) {step_=Command::End;next_=now;return;}
    duration_=now-start_; step_=Command::None;
    if (stopping_) return;
    misses_=state==State::Fixed?0:std::min<unsigned>(misses_+1,3);
    scheduled_=true;
    next_=now+(kGnssIntervalSeconds*1000u<<misses_);
  }
  uint32_t start_=0,next_=0,id_=0,duration_=0;
  uint32_t locationPolls_=0,cme516Count_=0,parserRejects_=0,attemptHdopHundredths_=0;
  unsigned misses_=0,endTries_=0,attemptSatellites_=0;
  Command step_=Command::None;
  bool owned_=false,inflight_=false,stopping_=false,scheduled_=false;
};
}  // namespace gnss
}  // namespace pixovue::cellular
