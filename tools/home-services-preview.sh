#!/bin/sh
# Compare identical synthetic amounts and distances with the archived firmware.
set -eu
cd "$(dirname "$0")/.."
phase=$1
root=build/services-check
case "$phase" in
  before)
    revision=$2
    tree=build/ui-audit/baseline-source-$revision
    source=$tree/firmware/pixovue
    if [ ! -f "$source/ClassicHome.hpp" ]; then
      mkdir -p "$tree"
      git archive "$revision" firmware/pixovue | tar -x -C "$tree"
    fi ;;
  after) source=firmware/pixovue; revision="$(git rev-parse HEAD)+working-tree" ;;
  *) echo 'Usage: sh tools/home-services-preview.sh before REV | after' >&2; exit 2 ;;
esac
mkdir -p "$root/$phase" "$root/fixtures" build/host/generated
cp firmware/shared/*.hpp build/host/generated/
node --input-type=module <<'JS'
import {writeFileSync} from 'node:fs';
import * as demo from './server/src/v2-fixtures.ts';
const now=new Date('2026-12-26T04:41:00Z');
const journey=demo.journeyV2Fixture(now,true);
journey.payload.extras.days.forEach((day,i)=>day.distanceKm=[65.5,124,43,198.4,54.6,80.7,328.4][i]);
const cost=demo.costV2Fixture(now);
cost.payload.days.forEach((day,i)=>day.usd=[3,4,3.5,3.2,2.5,3,3.4,3,4,3.5,4.5,3,5,5][i]);
const infra=demo.myInfraV2Fixture(now);
const altitude=demo.journeyElevationV2Fixture(now,'2026-12-26');
for(const [name,fixture] of Object.entries({journey,cost,infra,altitude})){
  writeFileSync('build/services-check/fixtures/'+name+'.json',JSON.stringify(fixture));
}
JS
png_cflags=${PNG_CFLAGS:-$(pkg-config --cflags libpng)}
png_libs=${PNG_LIBS:-$(pkg-config --libs libpng)}
"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror -DPIXOVUE_SERVICES_PREVIEW=1 \
  -DPIXOVUE_PREVIEW_BULLETIN_COVERAGE=1 -DPIXOVUE_PREVIEW_SATELLITE_REGION=1 \
  -I"$source" -Ibuild/host -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src \
  $png_cflags tools/infra-preview.cpp $png_libs -o "$root/$phase-preview"
PIXOVUE_UI_TRACE=1 "$root/$phase-preview" "$root/fixtures" "$root/$phase" --services
printf '%s\n' "$revision" > "$root/$phase/source-revision.txt"
