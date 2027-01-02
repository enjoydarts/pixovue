#!/bin/sh
# Run tools/ui-audit.sh after first. Optionally pass the pre-redesign source
# archive as $2. Build products and generated adapters stay under $1.
set -eu
cd "$(dirname "$0")/.."
out=${1:-build/observatory/phase2/after}
tree=${2:-.}
mkdir -p "$out/generated"
cp "$tree"/firmware/shared/*.hpp "$out/generated/"
python3 tools/observatory-adapter.py "$tree" "$out"
flags=
if [ -f "$tree/firmware/pixovue/ObservatoryClassic.hpp" ]; then flags=-DPIXOVUE_OBSERVATORY_AFTER=1; fi
png_cflags=${PNG_CFLAGS:-$(pkg-config --cflags libpng)}
png_libs=${PNG_LIBS:-$(pkg-config --libs libpng)}
# shellcheck disable=SC2086
"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror -DPIXOVUE_PORTRAIT_PREVIEW=1 \
  -DPIXOVUE_PREVIEW_BULLETIN_COVERAGE=1 -DPIXOVUE_PREVIEW_SATELLITE_REGION=1 \
  $flags ${REVIEW_FLAGS:-} -Itools -Itools/observatory-host -I"$tree/firmware/pixovue" -I"$out" \
  -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src \
  $png_cflags tools/observatory-all.cpp $png_libs -o "$out/preview"
PIXOVUE_UI_TRACE=1 "$out/preview" "$out"
python3 tools/ui-audit-trace.py "$out" "$out/candidates.csv"
