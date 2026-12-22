#include "core.hpp"

#include <cassert>
#include <iostream>
using namespace pixovue;
int main() {
  assert(marketDate(20261220) == "2026/12/20");
  assert(marketDate(20260109) == "2026/01/09");
  assert(marketDate(0) == "—");
  Settings s;
  assert(valid(s));
  for(int row=0;row<2;++row)for(int column=0;column<2;++column){
    const auto minus=audio_controls::button(false,column,row),plus=audio_controls::button(true,column,row);
    const auto down=audio_controls::hitAt(minus.x+minus.width/2,minus.y+minus.height/2);
    const auto up=audio_controls::hitAt(plus.x+plus.width/2,plus.y+plus.height/2);
    assert(down.delta==-5&&down.column==column&&down.row==row);
    assert(up.delta==5&&up.column==column&&up.row==row);
    assert(audio_controls::hitAt(minus.x-1,minus.y+minus.height/2).delta==0);
    assert(audio_controls::hitAt(plus.x+plus.width,plus.y+plus.height/2).delta==0);
    assert(audio_controls::hitAt(minus.x,minus.y+minus.height).delta==0);
  }
  assert(audio_controls::adjustPercent(95,5)==100&&audio_controls::adjustPercent(100,5)==100);
  assert(audio_controls::adjustPercent(5,-5)==0&&audio_controls::adjustPercent(0,-5)==0);
  assert(s.rotation[5].enabled && !s.rotation[6].enabled && !s.chime.enabled);
  auto broken = s;
  broken.rotation[1].id = SceneId::Clock;
  assert(!valid(broken));
  broken = s;
  broken.hidePreciseLocation = false;
  assert(!valid(broken));
  assert(isNight(s, 1380) && isNight(s, 419) && !isNight(s, 420));
  Controller c(s);
  c.tick(0, 600, false, false);
  assert(c.scene() == SceneId::Clock && c.brightness() == 5);
  c.tick(123, 600, true, false);
  assert(c.scene() == SceneId::Clock);
  c.tick(60123, 600, true, false);
  assert(c.scene() == SceneId::Weather);
  c.next(61000);
  assert(c.scene() == SceneId::Forecast);
  c.tick(180999, 600, true, false);
  assert(c.scene() == SceneId::Forecast);
  c.tick(181000, 600, true, false);
  assert(c.scene() == SceneId::Markets);
  c.togglePause(181002);
  c.tick(999999, 600, true, false);
  assert(c.paused());
  c.tick(1000000, 1380, true, false);
  assert(c.scene() == SceneId::Night && c.brightness() == 5);
  c.togglePause(1000001);
  c.tick(1000002, 1380, true, false);
  assert(c.brightness() == 55);
  c.tick(1030001, 1380, true, false);
  assert(c.brightness() == 5);
  c.tick(1040000, 420, true, false);
  assert(c.scene() == SceneId::Clock && !c.paused());
  bool available[14] = {true};
  c.tick(1100000, 421, true, false, available);
  assert(c.scene() == SceneId::Clock);
  c.next(1100001, available);
  assert(c.scene() == SceneId::Clock);
  Controller held;
  held.tick(0,600,true,false);
  held.previous(1);
  const auto heldScene=held.scene();
  held.holdCurrent(30000);
  held.tick(30001,600,true,false);
  assert(held.scene()==heldScene);
  held.tick(30000+uint32_t(Settings{}.resumeAfterSec)*1000-1,600,true,false);
  assert(held.scene()==heldScene);
  held.tick(30000+uint32_t(Settings{}.resumeAfterSec)*1000,600,true,false);
  assert(held.scene()!=heldScene);
  Controller paged;
  bool pageAvailable[14]{};
  assert(!s.rotation[12].enabled&&s.rotation[12].id==SceneId::InternetHealth);
  pageAvailable[static_cast<unsigned>(SceneId::Clock)]=true;
  pageAvailable[static_cast<unsigned>(SceneId::Infra)]=true;
  pageAvailable[static_cast<unsigned>(SceneId::InfraWorld)]=true;
  paged.setInfraPageCount(4);
  paged.tick(0,600,true,false,pageAvailable);
  paged.tick(60000,600,true,false,pageAvailable);
  assert(paged.scene()==SceneId::Infra&&paged.infraPage()==0);
  for(size_t page=1;page<4;++page){
    paged.tick(60000+30000*page,600,true,false,pageAvailable);
    assert(paged.scene()==SceneId::Infra&&paged.infraPage()==page);
  }
  paged.tick(180000,600,true,false,pageAvailable);
  assert(paged.scene()==SceneId::InfraWorld&&paged.infraPage()==0);
  Controller rollover;
  rollover.tick(UINT32_MAX - 1000, 600, true, false);
  rollover.tick(59000, 600, true, false);
  assert(rollover.scene() == SceneId::Weather);
  s.chime.enabled = true;
  Controller ch(s);
  ch.tick(0, 540, true, true, nullptr, 540);
  assert(!ch.chimeDue());
  ch.tick(60000, 599, true, true, nullptr, 599);
  assert(!ch.chimeDue());
  ch.tick(120000, 600, true, true, nullptr, 600);
  assert(ch.chimeDue());
  ch.tick(120001, 600, true, true, nullptr, 600);
  assert(!ch.chimeDue());
  ch.tick(180000, 659, true, true, nullptr, 659);
  assert(!ch.chimeDue());
  ch.tick(240000, 660, true, true, nullptr, 660);
  assert(ch.chimeDue());
  ch.tick(300000, 1260, true, true, nullptr, 1260);
  assert(!ch.chimeDue());
  assert(ch.touch(0, 100, -100, 0) == Gesture::Next);
  assert(ch.touch(0, 800, 0, 0) == Gesture::OpenSettings);
  assert(ch.touch(0, 900, 100, 0) == Gesture::Previous);
  uint32_t failures = 0;
  assert(retryDelayMs(false, 429, 120, failures, 300000, 0) == 120000);
  assert(retryDelayMs(false, 503, 0, failures, 300000, 100) == 20100);
  assert(retryDelayMs(false, 401, 0, failures, 300000, 0) == 3600000);
  assert(retryDelayMs(true, 200, 0, failures, 300000, 0) == 300000 && failures == 0);
  // Accelerated 8-hour host exercise of the state machine, normal and sparse rotations.
  Controller longRun;
  bool all[kRotationCount];
  std::fill(std::begin(all), std::end(all), true);
  unsigned changes = 0;
  for (uint32_t now = 0; now < 8u * 3600000u; now += 1000) {
    const auto old = longRun.scene();
    longRun.tick(now, 600 + now / 60000, true, false, all);
    if (old != longRun.scene()) ++changes;
  }
  assert(changes >= 300);
  std::cout << "core: ok\n";
}
