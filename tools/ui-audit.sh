#!/bin/sh
# Generate comparable synthetic screenshots without using an attached device.
set -eu
cd "$(dirname "$0")/.."
phase=${1:-after}
root=build/ui-audit
case "$phase" in
  before)
    revision=${2:-395ab3edadedc7beb90b29ff0424c7c0b182b86b}
    source="$root/baseline-source-$revision/firmware/pixovue"
    mkdir -p "$root/baseline-source-$revision"
    mkdir -p "$root/before/gallery"
    git archive "$revision" docs/screenshots | tar -x --strip-components 2 -C "$root/before/gallery"
    git archive "$revision" firmware/pixovue | tar -x -C "$root/baseline-source-$revision"
    ;;
  after)
    revision=$(git rev-parse HEAD)
    if [ -n "$(git status --porcelain -- firmware/pixovue tools/infra-preview.cpp)" ]; then
      revision="$revision+working-tree"
    fi
    source=firmware/pixovue
    ;;
  *) echo 'Usage: sh tools/ui-audit.sh before [revision] | after' >&2; exit 2 ;;
esac

mkdir -p build/host/generated "$root/fixtures/readme-fixture" "$root/fixtures/new-scene-fixtures" "$root/fixtures/daily-life-fixtures"
cp firmware/shared/*.hpp build/host/generated/
node --input-type=module - <<'JS'
import { infraFixture } from './server/src/infra.ts';
import { fixture } from './server/src/fixture.ts';
import { dailyLifeFixture } from './server/src/providers/daily-life-fixtures.ts';
import { writeFileSync } from 'node:fs';
const root = 'build/ui-audit/fixtures';
const classicTime = new Date('2026-12-20T04:41:00Z');
for (const [name, endpoint] of [['summary', 'summary'], ['regions', 'regions?service=aws'],
  ['world', 'world'], ['detail', 'events/demo-tokyo']]) {
  const url = new URL(`https://example.invalid/v1/pixovue/infra/${endpoint}`);
  const data = infraFixture(url.pathname, url, classicTime);
  if (!data) throw new Error(`Missing fixture: ${name}`);
  writeFileSync(`${root}/readme-fixture/${name}.json`, JSON.stringify(data));
}
const now = new Date('2026-12-23T06:00:00Z');
for (const scene of ['earth', 'air_quality', 'space_weather']) {
  writeFileSync(`${root}/new-scene-fixtures/${scene}.json`, JSON.stringify(fixture(scene, now)));
}
for (const scene of ['transit', 'fuel_prices', 'cost_of_living', 'outdoor_conditions']) {
  const sample = dailyLifeFixture(scene, now);
  if (scene === 'cost_of_living') {
    const { cpi } = sample.payload;
    const overall = { ...cpi.series[0], seriesId: 'estat:cpi:2025:overall', itemLabel: '総合', geographyLabel: '全国' };
    cpi.series = [
      ['overall', '総合'], ['excluding-fresh-food', '生鮮食品を除く総合'],
      ['food', '食料'], ['rice', '米類'], ['utilities-water', '光熱・水道'],
      ['excluding-fresh-food-energy', '生鮮食品及びエネルギーを除く総合'],
    ].map(([id, itemLabel], index) => ({
      ...overall, seriesId: 'estat:cpi:2025:' + id, itemLabel, value: overall.value + index,
    }));
    cpi.selectedSeriesId = overall.seriesId;
    cpi.history.at(-1).yearOverYearPct = overall.yearOverYearPct;
  }
  if (scene === 'transit') {
    const { events } = sample.payload.nationwide;
    for (const [kind, routeName, section] of [
      ['delay', '合成中央線', '東駅〜中央駅'], ['partial_service', '合成海岸線', '港駅〜南駅'],
      ['cancelled', '合成北線', '全線'],
    ]) {
      const id = 'fixture-extra-' + events.length;
      events.push({ ...events[0], routeName, kind, providerState: kind, section,
        canonicalRouteId: id, sourceEventId: id, revision: id, summary: '画面確認用の合成情報' });
    }
  }
  writeFileSync(`${root}/daily-life-fixtures/${scene}.json`, JSON.stringify(sample));
}
JS

for group in classic infra earth daily audit-classic audit-health; do
  mkdir -p "$root/$phase/$group"
done
# The explicit flag overrides can be used when pkg-config is unavailable.
png_cflags=${PNG_CFLAGS:-$(pkg-config --cflags libpng)}
png_libs=${PNG_LIBS:-$(pkg-config --libs libpng)}
compiler=${CXX:-c++}
bulletin_coverage=0
if grep -q 'enum class BulletinCoverage' "$source/DisasterRender.hpp"; then
  bulletin_coverage=1
fi
shared_banner=0
if grep -q 'enum class Reception ' "$source/DisasterRender.hpp"; then
  shared_banner=1
fi
satellite_region=0
if grep -q 'japanRegion' "$source/SceneData.hpp"; then
  satellite_region=1
fi
# Intentional splitting of conventional compiler flag lists.
# shellcheck disable=SC2086
"$compiler" -std=c++17 -O2 -Wall -Wextra -Werror -DPIXOVUE_PREVIEW_BULLETIN_COVERAGE="$bulletin_coverage" \
  -DPIXOVUE_PREVIEW_SHARED_BANNER="$shared_banner" \
  -DPIXOVUE_PREVIEW_SATELLITE_REGION="$satellite_region" -I"$source" -Ibuild/host \
  -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src $png_cflags \
  tools/infra-preview.cpp $png_libs -o "$root/$phase-preview"
preview="$root/$phase-preview"
export PIXOVUE_UI_TRACE=1
"$preview" "$root/fixtures/readme-fixture" "$root/$phase/classic" --readme
"$preview" "$root/fixtures/readme-fixture" "$root/$phase/infra"
"$preview" "$root/fixtures/new-scene-fixtures" "$root/$phase/earth" --earth-air-space
"$preview" "$root/fixtures/daily-life-fixtures" "$root/$phase/daily" --daily-life
"$preview" "$root/fixtures/readme-fixture" "$root/$phase/audit-classic" --audit-classic
"$preview" tests/fixtures/internet-health "$root/$phase/audit-health" --audit-health
printf '%s\n' "$revision" > "$root/$phase/source-revision.txt"

if [ "$phase" = after ]; then
  mkdir -p "$root/settings" "$root/quake" "$root/$phase/artwork"
  if [ -f "$source/SpaceAlertRender.hpp" ]; then
    mkdir -p "$root/$phase/space-alerts"
    space_fixture=tests/fixtures/space-weather
    if [ -f "$source/NictPublicData.hpp" ]; then
      space_fixture="$root/fixtures/space-alerts"
      mkdir -p "$space_fixture"
      node --input-type=module - "$space_fixture" <<'JS'
import { readFileSync, writeFileSync } from 'node:fs';
import { nictPublicSnapshot } from './server/src/nict-public-sources.ts';
const fixture = JSON.parse(readFileSync('tests/fixtures/space-weather/alerts.json', 'utf8'));
if (!fixture.synthetic) throw new Error('Expected a synthetic space weather snapshot');
fixture.nict = nictPublicSnapshot(true, fixture.snapshotAt);
writeFileSync(process.argv[2] + '/alerts.json', JSON.stringify(fixture));
JS
    fi
    "$preview" "$space_fixture" "$root/$phase/space-alerts" --space-alerts
  fi
  "$preview" - "$root/quake" --quake
  python3 tools/ui-audit-trace.py "$root/quake" "$root/quake-candidates.csv"
  "$preview" - "$root/settings" --settings
  "$preview" - "$root/$phase/artwork" --gallery
  python3 tools/ui-audit-trace.py "$root/settings" "$root/settings-candidates.csv"
  sh tools/ui-gallery.sh --audit
fi
python3 tools/ui-audit-trace.py "$root/$phase" "$root/$phase-candidates.csv"
