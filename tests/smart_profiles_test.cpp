#include "core.hpp"
#include <cassert>
#include <cstdio>
using namespace pixovue;
int main() {
  static_assert(static_cast<unsigned>(SceneId::Gallery)==23 && static_cast<unsigned>(SceneId::MyInfra)==24);
  Settings s;
  assert(!s.rotation.back().enabled && !s.smartRotation.profilesEnabled && !s.journeyExtras && !s.journeyElevation);
  auto& config=s.smartRotation;
  const uint32_t friday=1798124400; // 2026-12-25 00:00 JST
  constexpr uint32_t hour=3600;
  config.enabled=true;
  assert(activeProfile(config,friday+10*hour,false,false)==SmartProfile::Automatic);
  config.profilesEnabled=true;
  assert(activeProfile(config,0,true,false)==SmartProfile::Automatic);
  assert(activeProfile(config,friday+7*hour,false,false)==SmartProfile::Morning);
  assert(activeProfile(config,friday+10*hour,false,false)==SmartProfile::Work);
  assert(activeProfile(config,friday+34*hour,false,false)==SmartProfile::Holiday);
  assert(activeProfile(config,friday+34*hour,true,false)==SmartProfile::Travel);
  assert(activeProfile(config,friday+21*hour,false,false)==SmartProfile::Evening);
  config.profile=SmartProfile::Work;config.untilEpoch=friday+26*hour;
  assert(activeProfile(config,friday+25*hour,true,false)==SmartProfile::Work);
  assert(activeProfile(config,friday+25*hour,true,true)==SmartProfile::Night);
  assert(activeProfile(config,friday+26*hour,true,false)==SmartProfile::Travel);
  MotionEvidence movement;
  movement.update(100,20261225,0,true);movement.update(110,20261225,1,true);
  movement.update(110,20261225,2,true);assert(!movement.moving);
  movement.update(120,20261225,2,true);assert(movement.moving);
  movement.update(130,20261225,2,true);assert(movement.moving);
  movement.update(140,20261225,2,true);assert(!movement.moving);
  movement.update(150,20261225,3,true);movement.update(160,20261225,4,true);
  movement.update(180,20261225,5,false);assert(!movement.moving);
  config.profile=SmartProfile::Automatic;config.untilEpoch=0;
  for(auto& row:s.rotation){row.enabled=true;row.seconds=30;}
  s.allowHeadlines=true;s.nightEnabled=false;
  assert(valid(s));
  Controller controller(s);
  bool available[kSceneCount];std::fill_n(available,kSceneCount,true);
  // Simulate a held screen during an interruption, then release at the
  // regular dwell boundary. Profile weighting must not bypass suppression.
  {
    Controller held(s);
    SmartRotationInput input{};
    input.suppressed=true;
    weightProfile(input,SmartProfile::Morning,friday,config);
    for(auto score:input.priority)assert(score==0);
    held.tick(0,420,true,false,available,friday/60,&input,false);
    held.tick(31000,420,true,false,available,friday/60,&input,true);
    assert(held.scene()==SceneId::Clock && !held.smartPriority());
    input.suppressed=false;
    weightProfile(input,SmartProfile::Morning,friday+32,config);
    held.tick(32000,420,true,false,available,friday/60,&input,false);
    assert(held.smartReason()==SmartReason::Profile);
    Settings nightSettings=s;
    nightSettings.nightEnabled=true;
    Controller quiet(nightSettings);
    quiet.tick(0,0,true,false,available,friday/60,&input,false);
    quiet.tick(3600000,60,true,false,available,friday/60+60,&input,false);
    assert(quiet.scene()==SceneId::Night && !quiet.smartPriority());
  }
  // A profile may show the same scene after cooldown, but that cannot
  // make an already-consumed incident new again.
  {
    Controller events(s);
    const auto id=static_cast<size_t>(SceneId::Transit);
    int shown=0,preferences=0;
    for(unsigned sec=0;sec<=1500;sec+=30){
      SmartRotationInput in{};
      if(sec<300||sec>=1000){
        in.reason[id]=SmartReason::RegionalRailDisruption;
        in.priority[id]=75;
        in.evidence[id]=123;
      }else weightProfile(in,SmartProfile::Morning,friday+sec,config);
      events.tick(sec*1000,420+sec/60,true,false,available,(friday+sec)/60,&in,false);
      if(events.scene()!=SceneId::Transit)continue;
      shown+=events.smartReason()==SmartReason::RegionalRailDisruption;
      preferences+=events.smartReason()==SmartReason::Profile;
    }
    assert(shown==1 && preferences>0);
  }
  uint32_t last[kSceneCount]{},worst=0,priority=0,peak=0,switches=0;
  uint32_t left[kSceneCount]{},maxWait=0;
  bool rail=false;
  for(uint32_t sec=0;sec<=48*hour;sec++){
    const auto now=friday+sec;
    SmartRotationInput input{};
    const bool night=(sec%86400)<6*hour||sec%86400>=23*hour;
    if(sec==11*hour){config.profile=SmartProfile::Evening;config.untilEpoch=now+hour;}
    const auto active=activeProfile(config,now,sec%86400>=17*hour&&sec%86400<18*hour,night);
    const size_t transit=static_cast<size_t>(SceneId::Transit);
    if(sec>=8*hour&&sec<10*hour){
      input.priority[transit]=75;input.evidence[transit]=42;input.reason[transit]=SmartReason::RegionalRailDisruption;
    }
    weightProfile(input,active,now,config);
    const auto previous=controller.scene();
    controller.tick(sec*1000,(sec/60)%1440,true,false,available,now/60,&input,false);
    if(previous==controller.scene()) continue;
    switches++;
    left[static_cast<size_t>(previous)]=sec;
    const auto id=static_cast<size_t>(controller.scene());
    worst=std::max(worst,sec-last[id]); last[id]=sec;
    maxWait=std::max(maxWait,sec-left[id]);
    priority=controller.smartPriority()?priority+1:0;
    peak=std::max(peak,priority);
    if(controller.smartReason()==SmartReason::RegionalRailDisruption){assert(!rail);rail=true;}
  }
  for(auto& row:s.rotation)assert(last[static_cast<size_t>(row.id)]>0);
  assert(rail&&peak<=config.maxPriorityConsecutive && maxWait<=controller.smartStarvationSec(available));
  std::printf("48h transitions=%u max gap=%us max wait=%us peak priority=%u rail evidence=1\n",switches,worst,maxWait,peak);
}
