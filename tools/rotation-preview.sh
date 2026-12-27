#!/bin/sh
# Run tools/ui-audit.sh after first to prepare the synthetic JSON snapshots.
set -eu
cd "$(dirname "$0")/.."
[ -d build/ui-audit/fixtures/readme-fixture ] || sh tools/ui-audit.sh after
root=build/ui-rotation
mkdir -p "$root" build/host/generated
cp firmware/shared/*.hpp build/host/generated/
png_cflags=${PNG_CFLAGS:-$(pkg-config --cflags libpng)}
png_libs=${PNG_LIBS:-$(pkg-config --libs libpng)}
# shellcheck disable=SC2086
"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror -DPIXOVUE_PORTRAIT_PREVIEW=1 \
  -DPIXOVUE_PREVIEW_BULLETIN_COVERAGE=1 -DPIXOVUE_PREVIEW_SATELLITE_REGION=1 \
  -Ifirmware/pixovue -Ibuild/host -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src \
  $png_cflags tools/infra-preview.cpp $png_libs -o "$root/preview"
PIXOVUE_UI_TRACE=1 "$root/preview" - "$root" --portrait
python3 tools/ui-audit-trace.py "$root" "$root/candidates.csv"
