#!/bin/sh
# Render home observation fixtures through the current or archived firmware headers.
set -eu
cd "$(dirname "$0")/.."
phase=${1:-after}
root=build/home-check
case "$phase" in
  before)
    revision=${2:-73d70e3c6f0cd309e9f9921c8737a75c89a1fd8a}
    baseline="build/ui-audit/baseline-source-$revision"
    source="$baseline/firmware/pixovue"
    if [ ! -f "$source/ClassicHome.hpp" ]; then
      mkdir -p "$baseline"
      git archive "$revision" firmware/pixovue | tar -x -C "$baseline"
    fi
    ;;
  after)
    revision="$(git rev-parse HEAD)+working-tree"
    source=firmware/pixovue
    ;;
  *) echo 'Usage: sh tools/home-observations-preview.sh before [revision] | after' >&2; exit 2 ;;
esac
mkdir -p "$root/$phase" build/host/generated
cp firmware/shared/*.hpp build/host/generated/
png_cflags=${PNG_CFLAGS:-$(pkg-config --cflags libpng)}
png_libs=${PNG_LIBS:-$(pkg-config --libs libpng)}
bulletin=0
satellite=0
shared_banner=0
if rg -q 'enum class Reception ' "$source/DisasterRender.hpp"; then shared_banner=1; fi
if rg -q 'enum class BulletinCoverage' "$source/DisasterRender.hpp"; then bulletin=1; fi
if rg -q 'japanRegion' "$source/SceneData.hpp"; then satellite=1; fi
# Conventional flags are split intentionally.
"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror \
  -DPIXOVUE_PREVIEW_SHARED_BANNER="$shared_banner" \
  -DPIXOVUE_PREVIEW_BULLETIN_COVERAGE="$bulletin" -DPIXOVUE_PREVIEW_SATELLITE_REGION="$satellite" \
  -I"$source" -Ibuild/host -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src \
  $png_cflags tools/infra-preview.cpp $png_libs -o "$root/$phase-preview"
PIXOVUE_UI_TRACE=1 "$root/$phase-preview" - "$root/$phase" --home-observations
printf '%s\n' "$revision" > "$root/$phase/source-revision.txt"
