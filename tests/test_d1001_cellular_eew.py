"""Exercise the production EEW route-change branch with small host fakes."""

import os
from pathlib import Path
import shlex
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "firmware/pixovue/PixovueApp.hpp"


class CellularEewRouteTests(unittest.TestCase):
    def test_initial_route_and_active_subscription_route_switch(self):
        source = APP.read_text()
        start = source.index("      if (socketRoute!=cellular::generation()) {")
        end = source.index("      if(generation!=ambientGeneration_){", start)
        route_change = source[start:end]
        harness = r'''#include <cassert>
#include <cstdint>
namespace pixovue::cellular { uint32_t current=2; uint32_t generation(){return current;} }
struct Result { bool eewGap; bool seismicGap; int recoveries; };
Result run(bool initiallyConnecting) {
  using namespace pixovue;
  uint32_t socketRoute=1, now=50;
  [[maybe_unused]] uint32_t next=0, regionAt=0, snapshotAt=0;
  uint32_t failures=0, regionFailures=0, snapshotFailures=0;
  bool connecting=initiallyConnecting, eligibleBefore=true, eewEnabled_=true;
  bool eewGap_=false, seismicGap_=false;
  [[maybe_unused]] bool eewConnected_=initiallyConnecting, eewApiPriority_=initiallyConnecting;
  int recoveries=0;
  auto stopSocket=[]{};
  auto requestSeismicRecovery=[&]{++recoveries;};
  auto refreshGalleryRequestCancel=[]{};
''' + route_change + r'''
  return {eewGap_, seismicGap_, recoveries};
}
int main() {
  auto firstRoute=run(false);
  assert(!firstRoute.eewGap);
  assert(firstRoute.seismicGap && firstRoute.recoveries==1);
  auto switchedDuringSubscription=run(true);
  assert(switchedDuringSubscription.eewGap);
  assert(switchedDuringSubscription.seismicGap && switchedDuringSubscription.recoveries==1);
}
'''
        with tempfile.TemporaryDirectory(prefix="pixovue-eew-route-") as tmp:
            work = Path(tmp)
            cpp = work / "eew-route.cpp"
            binary = work / "eew-route"
            cpp.write_text(harness)
            subprocess.run(
                shlex.split(os.environ.get("CXX", "c++"))
                + ["-std=c++17", "-Wall", "-Wextra", "-Werror", "-pedantic", str(cpp), "-o", str(binary)],
                check=True,
            )
            subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    unittest.main()
