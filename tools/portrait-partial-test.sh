#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p build/host/generated
cp firmware/shared/*.hpp build/host/generated/
# The test embeds the host preview canvas so it uses the same fonts as the gallery.
png_cflags=${PNG_CFLAGS:-$(pkg-config --cflags libpng)}
png_libs=${PNG_LIBS:-$(pkg-config --libs libpng)}
# shellcheck disable=SC2086
"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror -DPIXOVUE_PORTRAIT_PREVIEW=1 \
  -DPIXOVUE_PREVIEW_BULLETIN_COVERAGE=1 -DPIXOVUE_PREVIEW_SATELLITE_REGION=1 \
  -Ifirmware/pixovue -Ibuild/host -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src \
  $png_cflags tests/portrait_partial_test.cpp $png_libs -o build/host/portrait-partial
build/host/portrait-partial
