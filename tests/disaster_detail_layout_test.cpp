#include <cassert>
#include "../firmware/pixovue/TsunamiControls.hpp"

using namespace pixovue::disaster_render;

int main() {
  // The map ends before the action to open forecast areas.
  assert(kTsunamiAreasButton.x >= 48 + 730);
  assert(kTsunamiNationalButton.x >= 514);

  // Footer actions remain in the left information column, clear of the map legend.
  assert(kTsunamiMuteButton.x + kTsunamiMuteButton.w <= kTsunamiAcknowledgeButton.x);
  assert(kTsunamiAcknowledgeButton.x + kTsunamiAcknowledgeButton.w <= kTsunamiHistoryButton.x);
  assert(kTsunamiHistoryButton.x + kTsunamiHistoryButton.w <= 496);
  assert(kTsunamiHistoryButton.y == kTsunamiMuteButton.y);

  assert(tsunamiMapActionAt(820, 550) == TsunamiMapAction::ShowAreas);
  assert(tsunamiMapActionAt(520, 680) == TsunamiMapAction::NationalView);
  assert(tsunamiMapActionAt(800, 690) == TsunamiMapAction::None);
}
