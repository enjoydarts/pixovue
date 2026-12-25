#include "Chime.hpp"
#include <cassert>

using Player = pixovue::d1001::D1001Chime;
using Result = Player::Result;

int main() {
  Player player;
  failOpen=true;
  assert(!player.begin());
  failOpen=false;
  assert(player.begin());
  unsigned starts=0;
  auto started=[&](){++starts;};
  auto allowed=[](){return true;};
  auto stopped=[](){return false;};
  assert(player.playTracked(40,Player::Tone::Warning,stopped,started)==Result::Interrupted);
  assert(writes==0&&starts==0);
  failWrite=true;
  assert(player.playTracked(40,Player::Tone::Warning,allowed,started)==Result::Failed);
  assert(writes==1&&starts==0);
  player.recover();
  assert(closes==2);
  failWrite=false;
  assert(player.begin());
  writes=0;
  assert(player.playTracked(40,Player::Tone::Warning,[]{return writes<2;},started)==Result::Interrupted);
  assert(writes==2&&starts==1);
  writes=0;
  assert(player.playTracked(40,Player::Tone::Warning,allowed,started)==Result::Completed);
  assert(writes>2&&starts==2);
  assert(Player::priority(Player::Tone::Warning)>Player::priority(Player::Tone::TsunamiWarning));
  assert(Player::priority(Player::Tone::TsunamiWarning)>Player::priority(Player::Tone::Forecast));
  assert(Player::priority(Player::Tone::Forecast)>Player::priority(Player::Tone::TsunamiAdvisory));
  assert(Player::priority(Player::Tone::TsunamiAdvisory)>Player::priority(Player::Tone::SpaceWeather));
  assert(Player::priority(Player::Tone::SpaceWeather)>Player::priority(Player::Tone::Chime));
  writes=0;
  assert(player.playTracked(20,Player::Tone::SpaceWeather,[]{return writes<2;},started)==Result::Interrupted);
  assert(writes==2&&starts==3);
  writes=0;
  assert(player.playTracked(20,Player::Tone::SpaceWeather,allowed,started)==Result::Completed);
  assert(writes==14&&starts==4);
}
