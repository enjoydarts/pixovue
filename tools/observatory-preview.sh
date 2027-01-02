#!/bin/sh
# Supply an archived source tree as $2 for the before/after review.
set -eu
cd "$(dirname "$0")/.."
out=${1:-build/observatory/after-scenes}
tree=${2:-.}
mkdir -p "$out" "$out/generated"
cp "$tree"/firmware/shared/*.hpp "$out/generated/"
png_cflags=${PNG_CFLAGS:-$(pkg-config --cflags libpng)}
png_libs=${PNG_LIBS:-$(pkg-config --libs libpng)}
# shellcheck disable=SC2086
"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror -DPIXOVUE_PORTRAIT_PREVIEW=1 \
  -DPIXOVUE_PREVIEW_BULLETIN_COVERAGE=1 -DPIXOVUE_PREVIEW_SATELLITE_REGION=1 \
  -I"$tree/tools" -I"$tree/firmware/pixovue" -I"$out" \
  -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src \
  $png_cflags tools/observatory-preview.cpp $png_libs -o "$out/preview"
"$out/preview" "$out"
python3 tools/ui-audit-trace.py "$out" "$out/candidates.csv"
