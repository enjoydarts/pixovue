#!/bin/sh
set -eu

repo=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
m5gfx=${1:-"$repo/firmware/D1001/managed_components/m5stack__m5gfx"}
sdl_prefix=${2:-/opt/homebrew}
expected_hash=41da6213540c5ee6428713d2f5f31a56216fe111f84b1595c575c5bf161f8c4e
if [ ! -r "$m5gfx/.component_hash" ] || [ "$(cat "$m5gfx/.component_hash")" != "$expected_hash" ]; then
  echo "Specify the M5GFX 0.3.1 component directory from firmware/D1001/dependencies.lock." >&2
  exit 1
fi
if [ ! -f "$sdl_prefix/include/SDL2/SDL.h" ] && [ ! -f "$sdl_prefix/include/SDL.h" ]; then
  echo "Specify the SDL2 installation prefix as the second argument." >&2
  exit 1
fi

m5gfx=$(CDPATH= cd -- "$m5gfx" && pwd)
sdl_prefix=$(CDPATH= cd -- "$sdl_prefix" && pwd)
test_dir=$(mktemp -d "${TMPDIR:-/tmp}/pixovue-m5gfx-orientation.XXXXXX")
trap 'rm -rf "$test_dir"' 0
trap 'exit 1' HUP INT TERM
cd "$test_dir"

for source in "$m5gfx"/src/lgfx/Fonts/efont/lgfx_efont_*.c \
              "$m5gfx"/src/lgfx/Fonts/IPA/lgfx_font_japan.c \
              "$m5gfx"/src/lgfx/utility/lgfx_miniz.c \
              "$m5gfx"/src/lgfx/utility/lgfx_pngle.c \
              "$m5gfx"/src/lgfx/utility/lgfx_qoi.c \
              "$m5gfx"/src/lgfx/utility/lgfx_qrcode.c \
              "$m5gfx"/src/lgfx/utility/lgfx_tjpgd.c
do
  "${CC:-cc}" -O1 -c "$source" -o "$(basename "$source").o"
done

"${CXX:-c++}" -std=c++17 -O1 -I"$repo/firmware/pixovue" -I"$m5gfx/src" -I"$sdl_prefix/include" \
  "$m5gfx"/src/lgfx/v1/lgfx_v1*.cpp "$m5gfx"/src/lgfx/v1/LGFXBase.cpp \
  "$m5gfx"/src/lgfx/v1/lgfx_fonts.cpp "$repo/tests/optional/d1001_m5gfx_orientation_test.cpp" \
  ./*.o -L"$sdl_prefix/lib" -lSDL2 -o orientation_test
./orientation_test
