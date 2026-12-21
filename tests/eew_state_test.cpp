#include "EewState.hpp"
#include <cassert>
using namespace pixovue::eew;
Update sample(Kind kind,unsigned serial=1){Update u;u.kind=kind;u.serial=serial;u.eventId="event1";u.telegramId="telegram";u.receivedMs=2000;u.reportEpoch=100;u.trusted=true;u.target=Target::In;u.forecastIntensity="4";return u;}
int main(){
 State state;auto forecast=sample(Kind::Forecast);assert(state.apply(forecast,2000,101).sound==Sound::Forecast);
 assert(state.apply(forecast,2000,101).duplicate);auto warning=sample(Kind::Warning);assert(state.apply(warning,2000,101).sound==Sound::Warning);
 state.mute("event1");warning.serial=2;assert(state.apply(warning,2000,101).sound==Sound::None);
 forecast.serial=2;forecast.cancel=true;assert(state.apply(forecast,2000,101).canceled);assert(state.events[0].warning.active);
 warning.serial=3;warning.cancel=true;assert(state.apply(warning,2000,101).canceled);assert(!state.events[0].warning.active);
 State unknown;warning=sample(Kind::Warning);warning.target=Target::Unknown;Preferences night;night.night=true;assert(unknown.apply(warning,2000,101,night).volume==25);
 State stale;assert(stale.apply(warning,2000,116).sound==Sound::None);State test;warning.test=true;assert(!test.apply(warning,2000,101).accepted);
 assert(intensityRank("5強")>intensityRank("5弱")&&intensityRank("不明")==-1);
 State low;forecast=sample(Kind::Forecast);forecast.forecastIntensity="3";assert(low.apply(forecast,2000,101).sound==Sound::None);forecast.serial=2;forecast.forecastIntensity="5弱";assert(low.apply(forecast,2000,101).sound==Sound::Forecast);
}
