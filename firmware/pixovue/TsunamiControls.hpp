#pragma once

namespace pixovue::disaster_render {

enum class TsunamiMapAction { None, ShowAreas, Mute, Acknowledge, ShowHistory, NationalView };
struct UiRect { int x; int y; int w; int h; };
inline constexpr UiRect kTsunamiAreasButton{30,545,445,48};
inline constexpr UiRect kTsunamiMuteButton{30,679,140,31};
inline constexpr UiRect kTsunamiAcknowledgeButton{175,679,140,31};
inline constexpr UiRect kTsunamiHistoryButton{320,679,155,31};
inline constexpr UiRect kTsunamiNationalButton{514,667,150,43};
inline constexpr UiRect kTsunamiHistoryNextButton{805,667,250,45};
inline constexpr UiRect kTsunamiReturnMapButton{1085,679,165,31};
inline constexpr UiRect kTsunamiAreasPreviousButton{40,666,220,46};
inline constexpr UiRect kTsunamiAreasNextButton{805,666,250,46};
constexpr bool contains(UiRect rect,int x,int y){return x>=rect.x&&x<rect.x+rect.w&&y>=rect.y&&y<rect.y+rect.h;}
constexpr TsunamiMapAction tsunamiMapActionAt(int x,int y){
  if(contains(kTsunamiAreasButton,x,y))return TsunamiMapAction::ShowAreas;
  if(contains(kTsunamiMuteButton,x,y))return TsunamiMapAction::Mute;
  if(contains(kTsunamiAcknowledgeButton,x,y))return TsunamiMapAction::Acknowledge;
  if(contains(kTsunamiHistoryButton,x,y))return TsunamiMapAction::ShowHistory;
  if(contains(kTsunamiNationalButton,x,y))return TsunamiMapAction::NationalView;
  return TsunamiMapAction::None;
}

}
