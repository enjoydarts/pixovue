"""Run the production Gallery dispatch gates with offline DNS and HTTP fakes."""

import os
from pathlib import Path
import shlex
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
FIRMWARE = ROOT / "firmware/pixovue"
SUPPORT = ROOT / "tests/support/cellular"


class CellularGalleryTests(unittest.TestCase):
    def test_gallery_dispatch_with_injected_dns_and_http(self):
        source = (FIRMWARE / "PixovueApp.hpp").read_text()
        # Preserve the implementation and its preprocessor guards verbatim.
        start = source.index("  bool galleryNetworkAllowed(")
        end = source.index("  static void otaProgressCallback(", start)
        with tempfile.TemporaryDirectory(prefix="pixovue-gallery-dispatch-") as tmp:
            work = Path(tmp)
            (work / "GalleryMethodsUnderTest.hpp").write_text(source[start:end])
            binary = work / "gallery-dns-replay"
            subprocess.run(
                shlex.split(os.environ.get("CXX", "c++"))
                + [
                    "-std=c++17", "-Wall", "-Wextra", "-Werror", "-pedantic",
                    "-DPIXOVUE_CELLULAR=1", f"-I{work}", f"-I{FIRMWARE}",
                    str(SUPPORT / "GalleryDnsReplay.cpp"),
                    "-o", str(binary),
                ],
                check=True,
            )
            subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    unittest.main()
