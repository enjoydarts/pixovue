#include <cassert>
#include "../firmware/pixovue/TsunamiControls.hpp"

using namespace pixovue::disaster_render;

int main() {
  // The key tsunami metrics occupy the left column and the map starts at x=514.
  assert(kTsunamiAreasButton.x + kTsunamiAreasButton.w <= 496);
  assert(kTsunamiNationalButton.x >= 514);

  // Footer actions remain in the left information column, clear of the map legend.
  assert(kTsunamiMuteButton.x + kTsunamiMuteButton.w <= kTsunamiAcknowledgeButton.x);
  assert(kTsunamiAcknowledgeButton.x + kTsunamiAcknowledgeButton.w <= kTsunamiHistoryButton.x);
  assert(kTsunamiHistoryButton.x + kTsunamiHistoryButton.w <= 496);
  assert(kTsunamiHistoryButton.y == kTsunamiMuteButton.y);

  assert(tsunamiMapActionAt(40, 550) == TsunamiMapAction::ShowAreas);
  assert(tsunamiMapActionAt(520, 680) == TsunamiMapAction::NationalView);
  assert(tsunamiMapActionAt(800, 690) == TsunamiMapAction::None);
}
