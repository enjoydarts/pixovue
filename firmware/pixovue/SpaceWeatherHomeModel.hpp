#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <ctime>
#include <new>

#include "SceneData.hpp"
#include "SpaceAlertData.hpp"

namespace pixovue::spacehome {

enum class Family : uint8_t { Flare, Geomagnetic, Radio, Radiation, Ionosphere };
enum class ValueState : uint8_t { Unknown, Stale, Below, Current };
enum class Origin : uint8_t { None, Official, Observed, Estimated, Published };

struct Primary {
  Family family = Family::Geomagnetic;
  ValueState state = ValueState::Unknown;
  Origin origin = Origin::None;
  uint8_t tier = 0, level = 0;
  char value[33] = "--";
  char unit[17]{};
  char summary[65] = "現況未確認";
  char source[25]{};
  int64_t observedAt = 0;
  char eventKey[65]{};
};

struct Row {
  Family family = Family::Flare;
  ValueState state = ValueState::Unknown;
  Origin origin = Origin::None;
  uint8_t level = 0;
  char label[25]{};
  char value[33]{};
  char status[33]{};
  char source[25]{};
  int64_t observedAt = 0;
  char eventKey[65]{};
  bool selected = false;
};

struct Auxiliary {
  ValueState state = ValueState::Unknown;
  char label[25]{};
  char value[25]{};
  char unit[17]{};
  char secondary[33]{};
  int64_t observedAt = 0;
  int64_t secondaryAt = 0;
};

struct TrendPoint { int64_t at = 0; float value = 0; bool valid = false; bool forecast = false; };
struct Health { char source[25]{}; char state[25]{}; int64_t observedAt = 0; bool available = false; };
struct Focus {
  Family family = Family::Geomagnetic;
  uint8_t tier = 0;
  uint32_t selectedAt = 0;
  Family pendingFamily = Family::Geomagnetic;
  uint8_t pendingTier = 0;
  uint32_t pendingAt = 0;
  bool valid = false;
  bool pending = false;
  Primary lastKnown{};
};
struct Model {
  Primary primary{};
  Row rows[5]{};
  Auxiliary auxiliary[3]{};
  TrendPoint trend[48]{};
  uint8_t trendCount = 0;
  Health sourceHealth[5]{};
  uint8_t selectedRow = 1;
  char footerLeft[64] = "NOAA SWPC";
  char footerRight[64]{};
  uint64_t visualKey = 0;
  bool synthetic = false;
};

inline void select(Model& output, const scenedata::SpaceWeather& space, const spacealert::Snapshot* alerts,
                   spacealert::Coverage coverage, int64_t trustedUtc, uint32_t monotonicMs,
                   Focus& focus, bool synthetic = false);
inline Model select(const scenedata::SpaceWeather& space, const spacealert::Snapshot* alerts,
                    spacealert::Coverage coverage, int64_t trustedUtc, uint32_t monotonicMs,
                    Focus& focus, bool synthetic = false);

namespace detail {
inline void copy(char* out, size_t capacity, const char* value) {
  if (!capacity) return;
  const auto* text = reinterpret_cast<const uint8_t*>(value ? value : "");
  size_t written = 0;
  for (size_t i = 0; text[i] && written + 1 < capacity;) {
    const uint8_t lead = text[i];
    const size_t length = lead < 0x80 ? 1 : (lead & 0xe0) == 0xc0 ? 2 : (lead & 0xf0) == 0xe0 ? 3 : (lead & 0xf8) == 0xf0 ? 4 : 1;
    if (written + length >= capacity) break;
    bool valid = true;
    for (size_t j = 1; j < length; ++j) {
      if (!text[i + j] || (text[i + j] & 0xc0) != 0x80) { valid = false; break; }
    }
    if (!valid) break;
    for (size_t j = 0; j < length; ++j) out[written++] = static_cast<char>(text[i++]);
  }
  out[written] = '\0';
}
inline bool equal(const char* a, const char* b) { return std::strcmp(a, b) == 0; }
inline bool snapshotUsable(const spacealert::Snapshot* snapshot, spacealert::Coverage coverage, bool allowSynthetic) {
  return snapshot && snapshot->valid && snapshot->synthetic == allowSynthetic &&
         coverage != spacealert::Coverage::Unknown && coverage != spacealert::Coverage::Disabled &&
         snapshot->coverage != spacealert::Coverage::Unknown && snapshot->coverage != spacealert::Coverage::Disabled;
}
inline const spacealert::SourceHealth* feed(const spacealert::Snapshot* snapshot, const char* name) {
  if (!snapshot || !snapshot->valid) return nullptr;
  for (size_t i = 0; i < snapshot->sourceCount; ++i)
    if (equal(snapshot->sources[i].source, name)) return &snapshot->sources[i];
  return nullptr;
}
inline bool feedFresh(const spacealert::Snapshot* snapshot, const char* name, int64_t now, int64_t maxAge) {
  const auto* item = feed(snapshot, name);
  if (!item || !equal(item->state, "fresh")) return false;
  const int64_t at = equal(name, "noaa-alerts") ? item->lastSuccessAt : item->observedAt;
  return at > 0 && at <= now && now - at <= maxAge;
}
inline int tier(uint8_t level) { return std::min<int>(level, 4); }
inline int gLevel(float kp) {
  if (kp >= 9) return 5;
  if (kp >= 8) return 4;
  if (kp >= 7) return 3;
  if (kp >= 6) return 2;
  return kp >= 5 ? 1 : 0;
}
inline int rLevel(float flux) {
  if (flux < 1.0e-5f) return 0;
  if (flux < 5.0e-5f) return 1;
  if (flux < 1.0e-4f) return 2;
  if (flux < 1.0e-3f) return 3;
  if (flux < 2.0e-3f) return 4;
  return 5;
}
inline bool signalFresh(const scenedata::SpaceWeather& space, bool valid, int64_t at, int64_t now, int64_t age) {
  return valid && space.meta.available && !space.meta.stale && space.meta.fetchedAt > 0 &&
         space.meta.fetchedAt <= now && at > 0 && at <= now && now - at <= age;
}
inline bool timestampUsable(int64_t at, int64_t now) { return at > 0 && at <= now; }
inline bool finiteRange(float value, float minimum, float maximum) {
  return std::isfinite(value) && value >= minimum && value <= maximum;
}
struct Candidate { Primary primary{}; bool available = false; };
inline bool activeEvidence(const spacealert::Snapshot& snapshot,const spacealert::Event& item,
                           const char* feedName,int64_t now,int64_t age) {
  const bool official=item.origin==spacealert::Origin::Official;
  if(!item.level||item.level>5)return false;
  if(official?(item.kind!=spacealert::Kind::Published||item.lifecycle!=spacealert::Lifecycle::Alert):
      ((item.kind!=spacealert::Kind::Observed&&item.kind!=spacealert::Kind::Estimated)||
       item.lifecycle!=spacealert::Lifecycle::Observed))return false;
  const int64_t at=official?item.issuedAt:item.evidenceAt;
  if(at<=0||at>now||now-at>(official?600:age)||
     !feedFresh(&snapshot,official?"noaa-alerts":feedName,now,official?180:age))return false;
  for(size_t i=0;i<snapshot.recentCount;++i) {
    const auto& closed=snapshot.recent[i];
    if(closed.eventAt<at||closed.eventAt>now||!equal(closed.family,item.family))continue;
    if(closed.lifecycle!=spacealert::Lifecycle::Ended&&closed.lifecycle!=spacealert::Lifecycle::Canceled&&
       closed.lifecycle!=spacealert::Lifecycle::Expired)continue;
    if((item.id[0]&&equal(item.id,closed.id))||
       (item.correlationId[0]&&equal(item.correlationId,closed.correlationId)))return false;
  }
  return true;
}
inline const spacealert::Event* event(const spacealert::Snapshot* snapshot, spacealert::Coverage coverage, const char* family,
                                       const char* feedName, int64_t now, int64_t age, bool allowSynthetic) {
  if (!snapshotUsable(snapshot, coverage, allowSynthetic)) return nullptr;
  const spacealert::Event* best = nullptr;
  for (size_t i = 0; i < snapshot->activeCount; ++i) {
    const auto& item = snapshot->active[i];
    if(!equal(item.family,family)||!activeEvidence(*snapshot,item,feedName,now,age))continue;
    if(!best||item.level>best->level||(item.level==best->level&&
       (item.eventAt>best->eventAt||(item.eventAt==best->eventAt&&std::strcmp(item.id,best->id)<0))))best=&item;
  }
  return best;
}
inline Candidate fromEvent(const spacealert::Snapshot* snapshot, spacealert::Coverage coverage, const char* family, Family target,
                           const char* source, const char* feedName, int64_t now, int64_t age, bool allowSynthetic) {
  Candidate out{};
  const auto* item = event(snapshot, coverage, family, feedName, now, age, allowSynthetic);
  if (!item) return out;
  out.available = true;
  auto& value = out.primary;
  value.family = target;
  value.state = ValueState::Current;
  value.origin = item->origin == spacealert::Origin::Official ? Origin::Official :
                 item->kind == spacealert::Kind::Estimated ? Origin::Estimated : Origin::Observed;
  value.tier = static_cast<uint8_t>(tier(item->level));
  value.level=item->level;
  value.observedAt = item->origin == spacealert::Origin::Official ? item->issuedAt : item->evidenceAt;
  copy(value.eventKey, sizeof(value.eventKey), item->id);
  copy(value.summary, sizeof(value.summary), item->summaryJa);
  copy(value.source, sizeof(value.source), value.origin==Origin::Official?"NOAA 公式発表":source);
  const char* scale = target == Family::Geomagnetic ? "G" : target == Family::Radio ? "R" : target == Family::Radiation ? "S" : "";
  if(target==Family::Flare)copy(value.value,sizeof(value.value),"--");
  else{
    std::snprintf(value.value,sizeof(value.value),"%s%u",scale,item->level);
    if(value.origin!=Origin::Official)copy(value.unit,sizeof(value.unit),"相当");
  }
  return out;
}
inline void number(char* output, size_t size, float value, unsigned decimals) {
  if (decimals == 0) std::snprintf(output, size, "%.0f", static_cast<double>(value));
  else std::snprintf(output, size, "%.1f", static_cast<double>(value));
}
inline bool same(const Primary& a, const Primary& b) {
  if (a.eventKey[0] || b.eventKey[0]) return equal(a.eventKey, b.eventKey);
  return a.family == b.family;
}
inline uint64_t hashBytes(uint64_t hash, const void* data, size_t size) {
  const auto* bytes = static_cast<const uint8_t*>(data);
  for (size_t i = 0; i < size; ++i) hash = (hash ^ bytes[i]) * 1099511628211ull;
  return hash;
}
inline uint64_t hashText(uint64_t hash, const char* value) {
  return hashBytes(hash, value, std::strlen(value) + 1);
}
inline const Candidate* find(const Candidate* values, size_t count, Family family) {
  const Candidate* best = nullptr;
  for (size_t i = 0; i < count; ++i) {
    if (!values[i].available || values[i].primary.family != family) continue;
    if (!best || values[i].primary.tier > best->primary.tier ||
        (values[i].primary.tier == best->primary.tier && values[i].primary.origin == Origin::Official &&
         best->primary.origin != Origin::Official)) best = &values[i];
  }
  return best;
}
inline int indexOf(Family family) { return static_cast<int>(family); }
}  // namespace detail

inline void select(Model& model, const scenedata::SpaceWeather& space, const spacealert::Snapshot* alerts,
                   spacealert::Coverage coverage, int64_t trustedUtc, uint32_t monotonicMs,
                   Focus& focus, bool synthetic) {
  new (&model) Model{};
  model.primary.family = Family::Geomagnetic;
  model.primary.state = ValueState::Unknown;
  detail::copy(model.primary.value, sizeof(model.primary.value), "--");
  detail::copy(model.primary.summary, sizeof(model.primary.summary), "現況未確認");
  model.selectedRow = 1;
  model.synthetic = synthetic;
  const int64_t now = trustedUtc;
  detail::Candidate candidates[5]{};
  size_t candidateCount = 0;
  auto add = [&](detail::Candidate candidate) {
    if (!candidate.available) return;
    const detail::Candidate* existing = detail::find(candidates, candidateCount, candidate.primary.family);
    if (existing) {
      detail::Candidate* target = const_cast<detail::Candidate*>(existing);
      if (candidate.primary.tier > target->primary.tier ||
          (candidate.primary.tier == target->primary.tier &&
           ((candidate.primary.origin == Origin::Official && target->primary.origin != Origin::Official) ||
            (candidate.primary.origin == Origin::Observed && candidate.primary.family == Family::Flare &&
             target->primary.family == Family::Flare && target->primary.eventKey[0]))))
        *target = candidate;
      return;
    }
    if (candidateCount < sizeof(candidates) / sizeof(candidates[0])) candidates[candidateCount++] = candidate;
  };

  add(detail::fromEvent(alerts, coverage, "flare", Family::Flare, "NOAA 公式速報", "noaa-alerts", now, 600, model.synthetic));
  add(detail::fromEvent(alerts, coverage, "geomagnetic", Family::Geomagnetic, "NOAA 公表・観測", "noaa-kp", now, 4 * 3600, model.synthetic));
  add(detail::fromEvent(alerts, coverage, "radio", Family::Radio, "NOAA 公式速報", "noaa-alerts", now, 600, model.synthetic));
  add(detail::fromEvent(alerts, coverage, "radiation", Family::Radiation, "NOAA 観測", "noaa-protons", now, 1200, model.synthetic));

  const bool xrayFresh = detail::signalFresh(space, space.xrayValid, space.xrayAt, now, 300);
  const bool xrayKnown = space.xrayValid && detail::timestampUsable(space.xrayAt, now) &&
                         detail::finiteRange(space.xrayFlux, 0.0f, 1.0f);
  if (xrayFresh && space.xrayFlux >= 1.0e-5f) {
    detail::Candidate flare{};
    flare.available = true;
    flare.primary.family = Family::Flare;
    flare.primary.state = ValueState::Current;
    flare.primary.origin = Origin::Observed;
    flare.primary.level=static_cast<uint8_t>(detail::rLevel(space.xrayFlux));
    flare.primary.tier=static_cast<uint8_t>(detail::tier(flare.primary.level));
    flare.primary.observedAt = space.xrayAt;
    detail::copy(flare.primary.source, sizeof(flare.primary.source), "GOES X線 観測相当");
    detail::copy(flare.primary.summary, sizeof(flare.primary.summary), "太陽X線フレア / 観測相当");
    detail::copy(flare.primary.value, sizeof(flare.primary.value), space.xrayClass[0] ? space.xrayClass : "X線観測相当");
    add(flare);

    detail::Candidate radio{};
    radio.available = true;
    radio.primary.family = Family::Radio;
    radio.primary.state = ValueState::Current;
    radio.primary.origin = Origin::Observed;
    radio.primary.level=flare.primary.level;
    radio.primary.tier=flare.primary.tier;
    radio.primary.observedAt = space.xrayAt;
    detail::copy(radio.primary.source, sizeof(radio.primary.source), "GOES X線 換算相当");
    detail::copy(radio.primary.summary, sizeof(radio.primary.summary), "昼側HFへの影響尺度の観測相当");
    std::snprintf(radio.primary.value,sizeof(radio.primary.value),"R%u",radio.primary.level);
    detail::copy(radio.primary.unit,sizeof(radio.primary.unit),"相当");
    add(radio);
  }

  const int kpLevel = detail::gLevel(space.kp.value);
  const int64_t kpAge = space.kp.kind == scenedata::KpKind::Estimated ? 90 * 60 : 4 * 3600;
  const bool kpFresh = detail::signalFresh(space, space.kp.valid && space.kp.kind != scenedata::KpKind::Forecast &&
                                              space.kp.kind != scenedata::KpKind::Unknown,
                                           space.kp.time, now, kpAge);
  const bool kpKnown = space.kp.valid && space.kp.kind != scenedata::KpKind::Forecast &&
                       space.kp.kind != scenedata::KpKind::Unknown &&
                       detail::timestampUsable(space.kp.time, now) && detail::finiteRange(space.kp.value, 0.0f, 9.0f);
  if (kpFresh) {
    detail::Candidate geomagnetic{};
    geomagnetic.available = true;
    geomagnetic.primary.family = Family::Geomagnetic;
    geomagnetic.primary.state = ValueState::Current;
    geomagnetic.primary.origin = space.kp.kind == scenedata::KpKind::Estimated ? Origin::Estimated : Origin::Observed;
    geomagnetic.primary.tier=static_cast<uint8_t>(detail::tier(kpLevel));
    geomagnetic.primary.level=static_cast<uint8_t>(kpLevel);
    geomagnetic.primary.observedAt = space.kp.time;
    detail::copy(geomagnetic.primary.source,sizeof(geomagnetic.primary.source),"NOAA Kp");
    const bool estimated=geomagnetic.primary.origin==Origin::Estimated;
    detail::copy(geomagnetic.primary.summary,sizeof(geomagnetic.primary.summary),
                 estimated?"地磁気活動 / Kp推定値":"地磁気活動 / Kp観測値");
    if(kpLevel>0){
      std::snprintf(geomagnetic.primary.value,sizeof(geomagnetic.primary.value),"G%d",kpLevel);
      detail::copy(geomagnetic.primary.unit,sizeof(geomagnetic.primary.unit),"相当");
    }
    else {
      detail::number(geomagnetic.primary.value, sizeof(geomagnetic.primary.value), space.kp.value, 1);
      detail::copy(geomagnetic.primary.unit, sizeof(geomagnetic.primary.unit), "Kp");
      geomagnetic.primary.state = ValueState::Below;
    }
    add(geomagnetic);
  }

  detail::Candidate best{};
  for (size_t i = 0; i < 5; ++i) {
    const auto* candidate = detail::find(candidates, candidateCount, static_cast<Family>(i));
    if (!candidate) continue;
    if (!best.available || candidate->primary.tier > best.primary.tier ||
        (candidate->primary.tier == best.primary.tier && candidate->primary.origin == Origin::Official &&
         best.primary.origin != Origin::Official) ||
        (candidate->primary.tier == best.primary.tier && candidate->primary.origin == best.primary.origin &&
         static_cast<uint8_t>(candidate->primary.family) < static_cast<uint8_t>(best.primary.family))) best = *candidate;
  }

  const detail::Candidate* current = focus.valid ? detail::find(candidates, candidateCount, focus.family) : nullptr;
  detail::Candidate chosen = best;
  const bool sameTierAlternative=current&&best.available&&best.primary.tier==current->primary.tier&&
      !detail::same(current->primary,best.primary);
  const bool promotesOfficial=sameTierAlternative&&best.primary.origin==Origin::Official&&current->primary.origin!=Origin::Official;
  if(sameTierAlternative)chosen=*current;
  if(promotesOfficial){
    if(!focus.pending||focus.pendingFamily!=best.primary.family||focus.pendingTier!=best.primary.tier){
      focus.pending=true;
      focus.pendingFamily=best.primary.family;
      focus.pendingTier=best.primary.tier;
      focus.pendingAt=monotonicMs;
    }
    if(static_cast<uint32_t>(monotonicMs-focus.pendingAt)>=60'000){chosen=best;focus.pending=false;}
  }else focus.pending=false;

  if (chosen.available) {
    if (!focus.valid || focus.family != chosen.primary.family || focus.tier != chosen.primary.tier ||
        !detail::same(focus.lastKnown, chosen.primary)) focus.selectedAt = monotonicMs;
    focus.family = chosen.primary.family;
    focus.tier = chosen.primary.tier;
    focus.lastKnown = chosen.primary;
    focus.valid = true;
    model.primary = chosen.primary;
  } else if (focus.valid) {
    model.primary = focus.lastKnown;
    model.primary.state = ValueState::Stale;
    detail::copy(model.primary.summary, sizeof(model.primary.summary), "現況未確認 / 前回確認値");
  }

  static constexpr Family families[5] = {Family::Flare, Family::Geomagnetic, Family::Radio, Family::Radiation, Family::Ionosphere};
  static constexpr const char* labels[5] = {"太陽フレア", "磁気嵐", "電波障害", "放射線嵐", "電離圏観測"};
  static constexpr const char* feedNames[5] = {"noaa-xray", "noaa-kp", "noaa-alerts", "noaa-protons", "nict"};
  static constexpr const char* shortSources[5]={"GOES","NOAA Kp","NOAA","GOES","NICT"};
  static constexpr int64_t feedAges[5] = {300, 4 * 3600, 600, 1200, 0};

  for (size_t i = 0; i < 5; ++i) {
    Row& row = model.rows[i];
    row.family = families[i];
    detail::copy(row.label, sizeof(row.label), labels[i]);
    detail::copy(row.source,sizeof(row.source),shortSources[i]);
    const auto* health = detail::feed(alerts, feedNames[i]);
    const int64_t healthAt = health ? (i == 2 ? health->lastSuccessAt : health->observedAt) : 0;
    bool fresh = health && detail::equal(health->state, "fresh") && healthAt > 0 && healthAt <= now &&
                 now - healthAt <= feedAges[i];
    if (i == 0) fresh = xrayFresh;
    if (i == 1) fresh = kpFresh;
    if (i == 4) fresh = false;
    model.sourceHealth[i].available = fresh;
    detail::copy(model.sourceHealth[i].source, sizeof(model.sourceHealth[i].source), feedNames[i]);
    detail::copy(model.sourceHealth[i].state, sizeof(model.sourceHealth[i].state),
                 i == 4 ? "verification_pending" : fresh ? "fresh" : health ? health->state : "unavailable");
    model.sourceHealth[i].observedAt = i == 0 ? (xrayFresh ? space.xrayAt : 0) : i == 1 ? (kpFresh ? space.kp.time : 0) : healthAt;

    const detail::Candidate* candidate = detail::find(candidates, candidateCount, families[i]);
    if (candidate) {
      row.state = candidate->primary.state;
      row.origin = candidate->primary.origin;
      row.level = candidate->primary.level;
      row.observedAt = candidate->primary.observedAt;
      if (row.family == Family::Flare && candidate->primary.origin == Origin::Official &&
          (!xrayKnown || !space.xrayClass[0]))
        detail::copy(row.value, sizeof(row.value), "速報あり");
      else if (row.state == ValueState::Below && row.family == Family::Geomagnetic && kpKnown) {
        detail::number(row.value, sizeof(row.value), space.kp.value, 1);
        detail::copy(row.status, sizeof(row.status), space.kp.kind == scenedata::KpKind::Estimated ? "Kp推定値" : "Kp観測値");
      } else if(row.state==ValueState::Below)detail::copy(row.value,sizeof(row.value),"閾値未満");
      else if(detail::equal(candidate->primary.unit,"相当"))
        std::snprintf(row.value,sizeof(row.value),"%.8s相当",candidate->primary.value);
      else detail::copy(row.value,sizeof(row.value),candidate->primary.value);
      if(row.origin==Origin::Official)detail::copy(row.source,sizeof(row.source),"NOAA");
      if (!(row.family == Family::Geomagnetic && row.state == ValueState::Below && kpKnown)) {
        const char* method=row.origin==Origin::Official?"公式発表":row.origin==Origin::Estimated?"推定":
          row.family==Family::Radio?"X線換算":row.state==ValueState::Below?"観測":"観測相当";
        detail::copy(row.status,sizeof(row.status),method);
      }
      detail::copy(row.eventKey, sizeof(row.eventKey), candidate->primary.eventKey);
    } else if (i == 0 && xrayKnown) {
      row.state = xrayFresh ? ValueState::Below : ValueState::Stale;
      row.origin = Origin::Observed;
      row.observedAt = space.xrayAt;
      detail::copy(row.value, sizeof(row.value), space.xrayClass[0] ? space.xrayClass : "X線観測");
      detail::copy(row.status,sizeof(row.status),xrayFresh ? "X線観測" : "前回観測");
    } else if (i == 1 && kpKnown) {
      row.state = kpFresh ? (kpLevel > 0 ? ValueState::Current : ValueState::Below) : ValueState::Stale;
      row.origin = space.kp.kind == scenedata::KpKind::Estimated ? Origin::Estimated : Origin::Observed;
      row.level = static_cast<uint8_t>(kpLevel);
      row.observedAt = space.kp.time;
      if (kpLevel > 0) std::snprintf(row.value, sizeof(row.value), "G%d", kpLevel);
      else detail::number(row.value, sizeof(row.value), space.kp.value, 1);
      detail::copy(row.source, sizeof(row.source), "NOAA Kp");
      detail::copy(row.status, sizeof(row.status), kpFresh
          ? (space.kp.kind == scenedata::KpKind::Estimated ? "Kp推定値" : "Kp観測値")
          : (space.kp.kind == scenedata::KpKind::Estimated ? "前回推定" : "前回観測"));
    } else if (i == 2 && xrayKnown) {
      const int radioLevel = detail::rLevel(space.xrayFlux);
      row.state = xrayFresh ? ValueState::Below : ValueState::Stale;
      row.origin = Origin::Observed;
      row.level = static_cast<uint8_t>(radioLevel);
      row.observedAt = space.xrayAt;
      if (radioLevel > 0) std::snprintf(row.value, sizeof(row.value), "R%d相当", radioLevel);
      else detail::copy(row.value, sizeof(row.value), "閾値未満");
      detail::copy(row.source,sizeof(row.source),"GOES");
      detail::copy(row.status,sizeof(row.status),xrayFresh ? "X線換算" : "前回換算");
    } else if (i == 3 && space.protonValid && detail::timestampUsable(space.protonObservedAt, now) &&
               detail::finiteRange(space.protonPfu, 0.0f, 1.0e9f)) {
      const bool protonFresh = space.meta.available && !space.meta.stale && space.meta.fetchedAt > 0 &&
                               space.meta.fetchedAt <= now && now - space.protonObservedAt <= 1200;
      row.state = protonFresh && space.protonPfu < 10.0f ? ValueState::Below
                  : protonFresh ? ValueState::Current : ValueState::Stale;
      row.origin = Origin::Observed;
      row.observedAt = space.protonObservedAt;
      if (protonFresh && space.protonPfu < 10.0f) detail::copy(row.value, sizeof(row.value), "閾値未満");
      else {
        detail::number(row.value, sizeof(row.value), space.protonPfu, 1);
        std::strncat(row.value, " PFU", sizeof(row.value) - std::strlen(row.value) - 1);
      }
      detail::copy(row.source, sizeof(row.source), "GOES");
      detail::copy(row.status, sizeof(row.status), protonFresh ? "陽子実測" : "前回観測");
    } else if (i == 4) {
      detail::copy(row.value,sizeof(row.value),"--");
      detail::copy(row.status,sizeof(row.status),"観測値未取得");
      if(space.nict.valid&&!space.nict.synthetic){
        bool imported=false;
        for(size_t n=0;n<space.nict.sourceCount;++n)
          imported=imported||(detail::equal(space.nict.sources[n].id,"nict_wdc_archive")&&
                              detail::equal(space.nict.sources[n].state,"imported"));
        unsigned observedStations=0;int64_t latestStationAt=0;
        if(imported)for(size_t n=0;n<space.nict.stationCount;++n){
          const auto& station=space.nict.stations[n];
          bool hasUsablePoint=false;
          int64_t stationAt=station.hasFoF2?station.observedAt:0;
          for(size_t point=0;point<station.pointCount;++point){
            const auto& sample=station.points[point];
            if(sample.hasValue&&detail::timestampUsable(sample.epoch,now)&&detail::finiteRange(sample.value,0.0f,100.0f)){
              hasUsablePoint=true;stationAt=std::max(stationAt,sample.epoch);
            }
          }
          const bool hasUsableFoF2=station.hasFoF2&&detail::timestampUsable(station.observedAt,now)&&
                                   detail::finiteRange(station.foF2MHz,0.0f,100.0f);
          if(!hasUsableFoF2&&!hasUsablePoint)continue;
          ++observedStations;
          latestStationAt=std::max(latestStationAt,stationAt);
        }
        if(imported&&observedStations){
          row.state=ValueState::Stale;
          std::snprintf(row.value,sizeof(row.value),"%u局",observedStations);
          detail::copy(row.status,sizeof(row.status),"WDC前回観測");
          detail::copy(row.source,sizeof(row.source),"NICT WDC");
          row.observedAt=latestStationAt;
        }
      }
    } else {
      const auto lastAt=i==0?space.xrayAt:i==1?space.kp.time:healthAt;
      row.observedAt=lastAt>0&&lastAt<=now?lastAt:0;
      row.state=row.observedAt&&!fresh?ValueState::Stale:ValueState::Unknown;
      detail::copy(row.value,sizeof(row.value),"--");
      detail::copy(row.status,sizeof(row.status),row.state==ValueState::Stale?"現況未確認":"未取得");
    }
    if (model.primary.state!=ValueState::Unknown&&model.primary.family==row.family) {
      row.selected = true;
      model.selectedRow = static_cast<uint8_t>(i);
    }
  }

  Auxiliary& wind = model.auxiliary[0];
  detail::copy(wind.label, sizeof(wind.label), "太陽風速度");
  detail::copy(wind.unit, sizeof(wind.unit), "km/s");
  if (detail::signalFresh(space, space.solarWindValid, space.solarWindAt, now, 60 * 60)) {
    wind.state = ValueState::Current;
    wind.observedAt = space.solarWindAt;
    detail::number(wind.value, sizeof(wind.value), space.solarWindSpeed, 0);
  } else if (space.solarWindValid && space.solarWindAt > 0) {
    wind.state = ValueState::Stale;
    wind.observedAt = space.solarWindAt;
    detail::number(wind.value,sizeof(wind.value),space.solarWindSpeed,0);
  }else{
    detail::copy(wind.value,sizeof(wind.value),"--");
  }

  Auxiliary& magnetic = model.auxiliary[1];
  detail::copy(magnetic.label, sizeof(magnetic.label), "磁場 Bz");
  detail::copy(magnetic.unit, sizeof(magnetic.unit), "nT");
  if (detail::signalFresh(space, space.magneticBzValid, space.magneticAt, now, 60 * 60)) {
    magnetic.state = ValueState::Current;
    magnetic.observedAt = space.magneticAt;
    detail::number(magnetic.value, sizeof(magnetic.value), space.magneticBz, 1);
  } else if (space.magneticBzValid && space.magneticAt > 0) {
    magnetic.state = ValueState::Stale;
    magnetic.observedAt = space.magneticAt;
    detail::number(magnetic.value,sizeof(magnetic.value),space.magneticBz,1);
  }else{
    detail::copy(magnetic.value,sizeof(magnetic.value),"--");
  }
  if (detail::signalFresh(space, space.magneticBtValid, space.magneticAt, now, 60 * 60)) {
    std::snprintf(magnetic.secondary,sizeof(magnetic.secondary),"Bt %.1f nT",static_cast<double>(space.magneticBt));
    magnetic.secondaryAt = space.magneticAt;
  } else {
    detail::copy(magnetic.secondary, sizeof(magnetic.secondary), "Bt 未確認");
  }

  Auxiliary& proton = model.auxiliary[2];
  detail::copy(proton.label, sizeof(proton.label), "陽子フラックス");
  detail::copy(proton.unit, sizeof(proton.unit), "PFU");
  detail::copy(proton.value,sizeof(proton.value),"--");
  detail::copy(proton.secondary,sizeof(proton.secondary),">=10 MeV / 観測値未取得");
  const bool protonCurrent=space.meta.available&&!space.meta.stale&&
      space.protonValid&&space.protonObservedAt>0&&space.protonObservedAt<=now&&now-space.protonObservedAt<=1200;
  const bool protonStale=space.protonValid&&space.protonObservedAt>0&&space.protonObservedAt<=now;
  if(protonCurrent||protonStale){
    proton.state=protonCurrent?ValueState::Current:ValueState::Stale;
    proton.observedAt=space.protonObservedAt;
    detail::number(proton.value,sizeof(proton.value),space.protonPfu,1);
    std::snprintf(proton.secondary,sizeof(proton.secondary),">=10 MeV / %s",protonCurrent?"実測":"前回観測");
  }

  if(model.primary.family==Family::Radiation&&protonCurrent){
    for(size_t i=0;i<space.protonHistoryCount&&model.trendCount<48;++i){
      const auto& point=space.protonHistory[i];
      if(point.at<now-24*3600||point.at>now)continue;
      model.trend[model.trendCount++]={point.at,point.pfu,point.valid&&point.pfu>0,false};
    }
  } else if (model.primary.family == Family::Geomagnetic) {
    for (size_t i = 0; i < space.historyCount && model.trendCount < 48; ++i) {
      const auto& point = space.history[i];
      if (point.time < now - 48 * 3600 || point.time > now) continue;
      model.trend[model.trendCount++] = {point.time, point.value,
        point.valid && (point.kind == scenedata::KpKind::Observed || point.kind == scenedata::KpKind::Estimated), false};
    }
  } else if (model.primary.family == Family::Flare || model.primary.family == Family::Radio) {
    for (size_t i = 0; i < space.xrayHistoryCount && model.trendCount < 48; ++i) {
      const auto& point = space.xrayHistory[i];
      if (point.time < now - 24 * 3600 || point.time > now) continue;
      model.trend[model.trendCount++] = {point.time, point.flux, point.valid && point.flux > 0, false};
    }
  }

  detail::copy(model.footerLeft,sizeof(model.footerLeft),"NOAA SWPC / NICT");
  if(coverage==spacealert::Coverage::Disabled){
    detail::copy(model.footerRight,sizeof(model.footerRight),"速報データ取得 OFF");
  }else if(!detail::snapshotUsable(alerts,coverage,synthetic)||!detail::feedFresh(alerts,"noaa-alerts",now,180)){
    detail::copy(model.footerRight,sizeof(model.footerRight),"速報データ未確認");
  }else{
    const spacealert::Event* counted[spacealert::kMaxActiveEvents]{};
    unsigned count=0;
    for(size_t i=0;i<alerts->activeCount;++i){
      const auto& item=alerts->active[i];
      if(item.origin!=spacealert::Origin::Official||detail::equal(item.family,"ionosphere")||
         !detail::activeEvidence(*alerts,item,"noaa-alerts",now,180))continue;
      bool duplicate=false;
      for(unsigned j=0;j<count;++j){
        const auto& old=*counted[j];
        if(detail::equal(item.id,old.id)||
           (item.correlationId[0]&&detail::equal(item.correlationId,old.correlationId)))duplicate=true;
      }
      if(!duplicate)counted[count++]=&item;
    }
    const bool partial=coverage==spacealert::Coverage::Partial||alerts->truncated;
    if(partial&&count==0)detail::copy(model.footerRight,sizeof(model.footerRight),"速報データ一部未確認");
    else {
      char time[8]{};
      const time_t jst=static_cast<time_t>(alerts->snapshotAt+9*3600);
      struct tm clock{};
      if(alerts->snapshotAt>0&&alerts->snapshotAt<=now&&gmtime_r(&jst,&clock))
        strftime(time,sizeof(time),"%H:%M",&clock);
      std::snprintf(model.footerRight,sizeof(model.footerRight),"確認した公式速報 %u件%s%s",count,
                    partial?" / 一部未確認":time[0]?" / 取得 ":"",partial?"":time);
    }
  }

  uint64_t key = 1469598103934665603ull;
  key = detail::hashBytes(key, &model.primary.family, sizeof(model.primary.family));
  key = detail::hashBytes(key, &model.primary.state, sizeof(model.primary.state));
  key = detail::hashBytes(key, &model.primary.origin, sizeof(model.primary.origin));
  key = detail::hashBytes(key, &model.primary.tier, sizeof(model.primary.tier));
  key = detail::hashBytes(key, &model.primary.level, sizeof(model.primary.level));
  key = detail::hashText(key, model.primary.value);
  key = detail::hashText(key, model.primary.unit);
  key = detail::hashText(key, model.primary.summary);
  key = detail::hashText(key, model.primary.source);
  key = detail::hashText(key, model.primary.eventKey);
  key = detail::hashBytes(key, &model.primary.observedAt, sizeof(model.primary.observedAt));
  for (const auto& row : model.rows) {
    key = detail::hashBytes(key, &row.state, sizeof(row.state));
    key = detail::hashBytes(key, &row.origin, sizeof(row.origin));
    key = detail::hashBytes(key, &row.level, sizeof(row.level));
    key = detail::hashText(key, row.source);
    key = detail::hashText(key, row.value);
    key = detail::hashText(key, row.status);
    key = detail::hashBytes(key, &row.observedAt, sizeof(row.observedAt));
  }
  for (const auto& value : model.auxiliary) {
    key = detail::hashBytes(key, &value.state, sizeof(value.state));
    key = detail::hashText(key, value.value);
    key = detail::hashText(key, value.secondary);
    key = detail::hashBytes(key, &value.observedAt, sizeof(value.observedAt));
    key = detail::hashBytes(key, &value.secondaryAt, sizeof(value.secondaryAt));
  }
  key = detail::hashBytes(key, &model.trendCount, sizeof(model.trendCount));
  for(size_t i=0;i<model.trendCount;++i){
    const auto& point=model.trend[i];
    key=detail::hashBytes(key,&point.at,sizeof(point.at));
    key=detail::hashBytes(key,&point.value,sizeof(point.value));
    key=detail::hashBytes(key,&point.valid,sizeof(point.valid));
    key=detail::hashBytes(key,&point.forecast,sizeof(point.forecast));
  }
  key = detail::hashBytes(key, &model.synthetic, sizeof(model.synthetic));
  key = detail::hashText(key, model.footerRight);
  model.visualKey = key;
}

inline Model select(const scenedata::SpaceWeather& space, const spacealert::Snapshot* alerts,
                    spacealert::Coverage coverage, int64_t trustedUtc, uint32_t monotonicMs,
                    Focus& focus, bool synthetic) {
  Model model{};
  select(model, space, alerts, coverage, trustedUtc, monotonicMs, focus, synthetic);
  return model;
}

}  // namespace pixovue::spacehome
