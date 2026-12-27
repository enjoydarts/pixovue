"""Exercise production Runtime::tick with host-owned USB, netif, clock and queues."""

import os
from pathlib import Path
import shlex
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
RUNTIME = ROOT / "firmware/pixovue/CellularRuntime.hpp"


class CellularRuntimeTests(unittest.TestCase):
    def test_runtime_with_injected_io(self):
        source = RUNTIME.read_text()
        dependency_start = source.index('#include "CellularRoute.hpp"')
        runtime_start = source.index("namespace pixovue::cellular {", dependency_start)
        source = (
            source[:dependency_start]
            + '#include "CellularRuntimeFakes.hpp"\n#if PIXOVUE_CELLULAR\n\n'
            + source[runtime_start:]
        )
        self.assertEqual(source.count("class Runtime {"), 1)
        source = source.replace("class Runtime {", "class Runtime {\n  friend struct RuntimeTest;", 1)
        with tempfile.TemporaryDirectory(prefix="pixovue-cellular-runtime-") as tmp:
            work = Path(tmp)
            (work / "CellularRuntimeUnderTest.hpp").write_text(source)
            variants = ((False, False), (True, False), (True, True))
            for approved, test_only in variants:
                with self.subTest(approved=approved, test_only=test_only):
                    binary = work / f"cellular-runtime-{int(approved)}-{int(test_only)}"
                    subprocess.run(
                        shlex.split(os.environ.get("CXX", "c++"))
                        + [
                            "-std=c++17", "-Wall", "-Wextra", "-Werror", "-pedantic",
                            "-DPIXOVUE_CELLULAR=1",
                            f"-DPIXOVUE_EC21J_TEST_ONLY={int(test_only)}",
                            f"-DPIXOVUE_EC21J_DIAL_APPROVED={int(approved)}",
                            f"-DPIXOVUE_EC21J_PROFILE_FINGERPRINT={int(approved)}",
                            f"-I{work}", f"-I{ROOT / 'tests/support/cellular'}",
                            f"-I{ROOT / 'firmware/pixovue'}",
                            f"-I{ROOT / 'firmware/platform/d1001'}",
                            str(ROOT / "tests/cellular_runtime_test.cpp"),
                            "-o", str(binary),
                        ],
                        check=True,
                    )
                    cases = subprocess.check_output([str(binary), "--list"], text=True).splitlines()
                    self.assertTrue(cases)
                    for case in cases:
                        with self.subTest(case=case):
                            subprocess.run([str(binary), case], check=True)


if __name__ == "__main__":
    unittest.main()
