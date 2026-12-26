#pragma once

namespace pixovue::smart_controls {
struct Rect {
  int x,y,w,h;
  bool contains(int px,int py) const {return px>=x&&px<x+w&&py>=y&&py<y+h;}
};
enum class Action { None, Fixed, Smart, Quiet, Reason, Rain, Infra, Air, Space, Earth, Streak, Wait, Profile };
struct Control {Rect box;Action action;};
inline constexpr Control mode[]={{ {540,126,300,72},Action::Fixed },{{854,126,346,72},Action::Smart}};
inline constexpr Control rules[]={
  {{80,222,530,60},Action::Quiet},{{640,222,560,60},Action::Reason},
  {{80,294,530,60},Action::Rain},{{640,294,560,60},Action::Infra},
  {{80,366,530,60},Action::Air},{{640,366,560,60},Action::Space},
  {{80,438,530,60},Action::Earth},{{80,530,530,60},Action::Streak},{{640,530,560,60},Action::Wait},
  {{640,438,560,60},Action::Profile},
};
inline constexpr Rect journeyExtras{80,544,520,62},journeyElevation{640,544,520,62},costBudget{640,466,520,62};
inline Action at(int x,int y) {
  for(const auto& item:mode)if(item.box.contains(x,y))return item.action;
  for(const auto& item:rules)if(item.box.contains(x,y))return item.action;
  return Action::None;
}
} // namespace pixovue::smart_controls
