#!/bin/sh
# Publish only the explicitly listed synthetic renders into the local gallery.
set -eu
cd "$(dirname "$0")/.."
src=build/ui-audit/after
dest=docs/screenshots
if [ "${1:-}" = --home ]; then
  preview=build/home-check/after
  mkdir -p "$dest"
  cp "$preview/Clock-light-rgb888.png" "$dest/clock.png"
  cp "$preview/Weather-light-rgb888.png" "$dest/weather.png"
  cp "$preview/Forecast-light-rgb888.png" "$dest/forecast.png"
  cp "$preview/Indoor-light-rgb888.png" "$dest/indoor.png"
  cp "$preview/AirQuality-light-rgb888.png" "$dest/air-quality.png"
  cp "$preview/OutdoorConditions-light-rgb888.png" "$dest/outdoor-conditions.png"
  exit 0
fi
if [ "${1:-}" = --audit ]; then dest="$src/gallery"; fi
mkdir -p "$dest"
for scene in clock weather forecast indoor markets services service-incident world weather-alert earthquake-warning tsunami-warning typhoon-map; do
  cp "$src/classic/$scene.png" "$dest/$scene.png"
done
for scene in earth-events earth-day-night air-quality space-weather space-aurora; do
  cp "$src/earth/$scene-light-rgb888.png" "$dest/$scene.png"
done
for scene in transit transit-favorites transit-coverage fuel-prices fuel-comparison cost-of-living cost-history outdoor-conditions; do
  cp "$src/daily/$scene-light-rgb888.png" "$dest/$scene.png"
done
cp "$src/daily/transit-local-light-rgb888.png" "$dest/transit-regional.png"
cp "$src/earth/earth-satellite-fixture-light-rgb888.png" "$dest/earth-satellite.png"
cp "$src/earth/space-weather-detail-light-rgb888.png" "$dest/space-weather-detail.png"
cp "$src/daily/cost-cpi-light-rgb888.png" "$dest/cpi.png"
cp "$src/audit-health/internet-health-ipv4-rgb888.png" "$dest/internet-health.png"
cp "$src/artwork/gallery.png" "$dest/gallery.png"
cp "$src/artwork/gallery-detail.png" "$dest/gallery-detail.png"
if [ -d "$src/space-alerts" ]; then
  cp "$src/space-alerts/space-weather-overview-light-rgb888.png" "$dest/space-weather-overview.png"
  cp "$src/space-alerts/space-weather-alerts-light-rgb888.png" "$dest/space-weather-alerts.png"
  cp "$src/space-alerts/space-weather-history-light-rgb888.png" "$dest/space-weather-history.png"
  cp "$src/space-alerts/space-weather-interrupt-light-rgb888.png" "$dest/space-weather-interrupt.png"
  cp "$src/space-alerts/space-weather-nict-light-rgb888.png" "$dest/space-weather-nict.png"
fi
cp build/ui-audit/settings/12.png "$dest/settings.png"
cp build/ui-audit/settings/14.png "$dest/space-weather-settings.png"
