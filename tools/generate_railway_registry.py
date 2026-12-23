#!/usr/bin/env python3
"""Build a minimal nationwide N02 route registry and 47-prefecture coverage table.

Inputs are the official MLIT N02 2025 ZIP and all 47 official N03 2025
prefecture ZIPs. The published registry contains route metadata only: source
geometry stays in the local input archives and is never copied to the outputs.

Install the isolated geometry dependency and run:

    uv run --with shapely==2.2.0 python tools/generate_railway_registry.py \
      --n02 ./source-data/N02-25_GML.zip \
      --n03-dir ./source-data/N03-pref-2025 \
      --json server/src/providers/data/railway-registry.json \
      --csv docs/railway-coverage.csv \
      --stations server/src/providers/data/railway-stations.json
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import json
import zipfile
from collections import defaultdict
from datetime import datetime, timezone
from math import floor
from pathlib import Path

from shapely import STRtree
from shapely.geometry import MultiLineString, shape


N02_ID = "mlit-n02-2025"
N02_BASE_DATE = "2025-12-31"
N03_ID = "mlit-n03-2025"
N03_BASE_DATE = "2025-01-01"
N02_PAGE = "https://nlftp.mlit.go.jp/ksj/gml/datalist/KsjTmplt-N02-2025.html"
N03_PAGE = "https://nlftp.mlit.go.jp/ksj/gml/datalist/KsjTmplt-N03-2025.html"
N02_ATTRIBUTION = "国土数値情報（鉄道データ）（国土交通省）を加工して作成"
N03_ATTRIBUTION = "国土数値情報（行政区域データ）（国土交通省）を加工して作成"
LICENSE = "CC BY 4.0"

# The official N02 codelist includes 17 (trolleybus). It is not a railway
# route and is excluded. All other classes represent rail/track systems,
# including cable railways, monorails and guided systems.
RAIL_CLASSES = {
    "11": "普通鉄道JR",
    "12": "普通鉄道",
    "13": "鋼索鉄道",
    "14": "懸垂式鉄道",
    "15": "跨座式鉄道",
    "16": "案内軌条式鉄道",
    "21": "軌道",
    "22": "懸垂式モノレール",
    "23": "跨座式モノレール",
    "24": "案内軌条式",
    "25": "浮上式",
}

PREFECTURE_CODES = tuple(f"{number:02d}" for number in range(1, 48))


def sha256_bytes(value: bytes) -> str:
    return hashlib.sha256(value).hexdigest()


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def read_geojson(zipped: zipfile.ZipFile, member_name: str) -> dict:
    return json.loads(zipped.read(member_name))


def read_route_groups(n02_path: Path) -> tuple[dict, int, str]:
    groups: dict[tuple[str, str, str], list] = defaultdict(list)
    section_counts: dict[tuple[str, str, str], int] = defaultdict(int)
    with zipfile.ZipFile(n02_path) as source:
        member = "N02-25_GML/UTF-8/N02-25_RailroadSection.geojson"
        document = read_geojson(source, member)
        for feature in document.get("features", []):
            props = feature.get("properties") or {}
            category_code = str(props.get("N02_001", ""))
            if category_code not in RAIL_CLASSES:
                continue
            operator = props.get("N02_004")
            route_name = props.get("N02_003")
            geometry = feature.get("geometry")
            if not isinstance(operator, str) or not operator or not isinstance(route_name, str) or not route_name or not geometry:
                continue
            key = (category_code, operator, route_name)
            groups[key].append(shape(geometry))
            section_counts[key] += 1
        crs = (document.get("crs") or {}).get("properties", {}).get("name")
        if crs != "urn:ogc:def:crs:EPSG::6668":
            raise ValueError(f"Unexpected N02 CRS: {crs!r}; expected JGD2011 EPSG:6668")

    routes = {}
    for key, parts in groups.items():
        category_code, operator, route_name = key
        if not all(part.geom_type == "LineString" and part.is_valid for part in parts):
            raise ValueError(f"Invalid N02 line geometry for {key!r}")
        identity = json.dumps(key, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
        digest = hashlib.sha256(identity).hexdigest()[:24]
        route_id = f"n02:{category_code}:{digest}"
        routes[route_id] = {
            "canonicalRouteId": route_id,
            "routeName": route_name,
            "operatorName": operator,
            "categoryCode": category_code,
            "categoryLabel": RAIL_CLASSES[category_code],
            "sectionCount": section_counts[key],
            "prefectureCodes": [],
            "_geometry": MultiLineString([list(part.coords) for part in parts]),
        }
    return routes, sum(section_counts.values()), crs


def generate_stations(n02_path: Path, registry: dict) -> dict:
    """Index public station features by route and approximate geographic cell."""
    route_ids = {(route["categoryCode"], route["operatorName"], route["routeName"]): route["canonicalRouteId"]
                 for route in registry["routes"]}
    with zipfile.ZipFile(n02_path) as source:
        document = read_geojson(source, "N02-25_GML/UTF-8/N02-25_Station.geojson")
    crs = (document.get("crs") or {}).get("properties", {}).get("name")
    if crs != "urn:ogc:def:crs:EPSG::6668":
        raise ValueError(f"Unexpected station CRS: {crs!r}")
    groups = defaultdict(list)
    for feature in document.get("features", []):
        props = feature.get("properties") or {}
        route_key = (str(props.get("N02_001", "")), props.get("N02_004"), props.get("N02_003"))
        if route_key[0] not in RAIL_CLASSES:
            continue
        route_id = route_ids.get(route_key)
        code, group, name = props.get("N02_005c"), props.get("N02_005g"), props.get("N02_005")
        if not route_id or not all(isinstance(value, str) and value for value in (code, group, name)):
            raise ValueError(f"Station lacks route or source identifiers: {route_key!r}")
        geometry = shape(feature["geometry"])
        if geometry.geom_type != "LineString" or not geometry.is_valid:
            raise ValueError(f"Invalid station geometry: {route_id} / {code}")
        groups[(route_id, code, group, name)].append(geometry)

    stations = []
    cells = defaultdict(list)
    for (route_id, code, group, name), geometries in sorted(groups.items()):
        centroid = MultiLineString([list(geometry.coords) for geometry in geometries]).centroid
        identity = json.dumps([route_id, code, group], ensure_ascii=False, separators=(",", ":")).encode("utf-8")
        station_id = "n02:station:" + hashlib.sha256(identity).hexdigest()[:24]
        station = {"id": station_id, "routeId": route_id, "name": name, "sourceStationCode": code,
                   "sourceGroupCode": group, "lat": round(centroid.y, 4), "lon": round(centroid.x, 4)}
        cells[f"{floor(station['lat'] * 10)}:{floor(station['lon'] * 10)}"].append(station_id)
        stations.append(station)
    if len({station['id'] for station in stations}) != len(stations):
        raise ValueError("Duplicate canonical station IDs")
    return {"version": 1, "sourceId": N02_ID, "baseDate": N02_BASE_DATE, "crs": "JGD2011 / EPSG:6668",
            "license": LICENSE, "attribution": N02_ATTRIBUTION, "sourceUrl": N02_PAGE,
            "sourceSha256": registry["sourceSha256"]["n02Zip"], "stationCount": len(stations),
            "sourceStationFeatureCount": sum(len(features) for features in groups.values()),
            "cellSizeDegrees": 0.1, "stations": stations, "cellIndex": dict(sorted(cells.items()))}


def prefecture_geojson_member(zipped: zipfile.ZipFile, code: str) -> str:
    expected = f"N03-20250101_{code}.geojson"
    matches = [name for name in zipped.namelist() if name.endswith("/" + expected) or name == expected]
    if len(matches) != 1:
        raise ValueError(f"Expected one {expected} in {zipped.filename}, found {matches}")
    return matches[0]


def intersect_prefecture(n03_path: Path, code: str, routes: dict) -> str:
    with zipfile.ZipFile(n03_path) as source:
        document = read_geojson(source, prefecture_geojson_member(source, code))
        crs = (document.get("crs") or {}).get("properties", {}).get("name")
        if crs != "urn:ogc:def:crs:EPSG::6668":
            raise ValueError(f"Unexpected N03 CRS for {code}: {crs!r}; expected JGD2011 EPSG:6668")
        features = document.get("features", [])
        labels = {feature.get("properties", {}).get("N03_001") for feature in features}
        labels.discard(None)
        if len(labels) != 1:
            raise ValueError(f"N03 {code} does not resolve to one prefecture label: {labels}")
        prefecture_label = next(iter(labels))
        polygons = []
        for feature in features:
            if feature.get("properties", {}).get("N03_001") != prefecture_label:
                continue
            geometry = feature.get("geometry")
            if not geometry:
                continue
            polygon = shape(geometry)
            if polygon.geom_type not in ("Polygon", "MultiPolygon") or not polygon.is_valid:
                raise ValueError(f"Invalid N03 polygon in {n03_path.name}: {feature.get('id')}")
            polygons.append(polygon)
    if not polygons:
        raise ValueError(f"No N03 polygons for prefecture {code}")

    tree = STRtree(polygons)
    for route in routes.values():
        line = route["_geometry"]
        candidate_indices = tree.query(line)
        if any(line.intersects(polygons[int(index)]) for index in candidate_indices):
            route["prefectureCodes"].append(code)
    return prefecture_label


def generate(n02_path: Path, n03_dir: Path) -> dict:
    routes, source_sections, crs = read_route_groups(n02_path)
    prefecture_labels = {}
    n03_hashes = {}
    for code in PREFECTURE_CODES:
        n03_path = n03_dir / f"N03-20250101_{code}_GML.zip"
        if not n03_path.is_file():
            raise FileNotFoundError(f"Missing official N03 prefecture input: {n03_path}")
        n03_hashes[n03_path.name] = sha256_file(n03_path)
        prefecture_labels[code] = intersect_prefecture(n03_path, code, routes)

    public_routes = []
    counts = {code: 0 for code in PREFECTURE_CODES}
    cross_prefecture = 0
    for route_id in sorted(routes):
        route = routes[route_id]
        codes = sorted(set(route["prefectureCodes"]))
        if not codes:
            raise ValueError(f"N02 route has no N03 prefecture intersection: {route_id}")
        if len(codes) > 1:
            cross_prefecture += 1
        for code in codes:
            counts[code] += 1
        public_routes.append({
            "canonicalRouteId": route_id,
            "routeName": route["routeName"],
            "operatorName": route["operatorName"],
            "categoryCode": route["categoryCode"],
            "categoryLabel": route["categoryLabel"],
            "sectionCount": route["sectionCount"],
            "prefectureCodes": codes,
        })

    n03_combined = hashlib.sha256()
    for name, digest in sorted(n03_hashes.items()):
        n03_combined.update(name.encode("utf-8"))
        n03_combined.update(b"\0")
        n03_combined.update(digest.encode("ascii"))
        n03_combined.update(b"\n")
    n02_sha256 = sha256_file(n02_path)
    revision = f"n02-2025:{n02_sha256[:12]}:{n03_combined.hexdigest()[:12]}"
    coverage = [{
        "prefectureCode": code,
        "prefectureLabel": prefecture_labels[code],
        "routeCount": counts[code],
        "liveSupported": 0,
        "liveFresh": 0,
        "status": "out_of_coverage",
        "sourceId": N02_ID,
        "revision": revision,
    } for code in PREFECTURE_CODES]
    return {
        "version": 1,
        "coverage": coverage,
        "staticRegistry": {
            "registryId": N02_ID,
            "version": 1,
            "generatedAt": datetime.now(timezone.utc).replace(microsecond=0).isoformat().replace("+00:00", "Z"),
            "baseDate": N02_BASE_DATE,
            "boundaryBaseDate": N03_BASE_DATE,
            "crs": "JGD2011 / EPSG:6668",
            "canonicalIdRule": "sha256(categoryCode, operatorName, routeName)[:24]; geometry excluded",
            "routeCount": len(public_routes),
            "crossPrefectureRouteCount": cross_prefecture,
            "sourceSectionFeatureCount": source_sections,
            "license": LICENSE,
            "attribution": f"{N02_ATTRIBUTION}; {N03_ATTRIBUTION}",
            "sourceUrls": [N02_PAGE, N03_PAGE],
            "sourceSha256": {"n02Zip": n02_sha256, "n03PrefectureZips": n03_hashes},
            "routes": public_routes,
        },
    }


def write_outputs(result: dict, json_path: Path, csv_path: Path) -> None:
    json_path.parent.mkdir(parents=True, exist_ok=True)
    csv_path.parent.mkdir(parents=True, exist_ok=True)
    json_path.write_text(json.dumps(result, ensure_ascii=False, separators=(",", ":")) + "\n", encoding="utf-8")
    with csv_path.open("w", encoding="utf-8", newline="") as output:
        writer = csv.DictWriter(output, lineterminator="\n", fieldnames=[
            "prefectureCode", "prefectureLabel", "staticRouteCount", "liveSupported", "liveFresh",
            "liveUnsupported", "liveUnknown", "liveStatus", "sourceId", "revision",
            "n02BaseDate", "n03BoundaryBaseDate", "license", "attribution", "n02SourceUrl", "n03SourceUrl",
        ])
        writer.writeheader()
        for row in result["coverage"]:
            writer.writerow({
                "prefectureCode": row["prefectureCode"],
                "prefectureLabel": row["prefectureLabel"],
                "staticRouteCount": row["routeCount"],
                "liveSupported": row["liveSupported"],
                "liveFresh": row["liveFresh"],
                "liveUnsupported": row["routeCount"],
                "liveUnknown": 0,
                "liveStatus": row["status"],
                "sourceId": row["sourceId"],
                "revision": row["revision"],
                "n02BaseDate": N02_BASE_DATE,
                "n03BoundaryBaseDate": N03_BASE_DATE,
                "license": LICENSE,
                "attribution": f"{N02_ATTRIBUTION}; {N03_ATTRIBUTION}",
                "n02SourceUrl": N02_PAGE,
                "n03SourceUrl": N03_PAGE,
            })


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--n02", type=Path, required=True, help="Official N02-25_GML.zip")
    parser.add_argument("--n03-dir", type=Path, required=True, help="Directory with all 47 N03-20250101_CC_GML.zip files")
    parser.add_argument("--json", type=Path, required=True, help="Output minimal route registry JSON")
    parser.add_argument("--csv", type=Path, required=True, help="Output 47-prefecture coverage CSV")
    parser.add_argument("--stations", type=Path, help="Optional station master and spatial index JSON")
    args = parser.parse_args()
    generated = generate(args.n02, args.n03_dir)
    write_outputs(generated, args.json, args.csv)
    registry = generated["staticRegistry"]
    if args.stations:
        stations = generate_stations(args.n02, registry)
        args.stations.parent.mkdir(parents=True, exist_ok=True)
        args.stations.write_text(json.dumps(stations, ensure_ascii=False, separators=(",", ":")) + "\n", encoding="utf-8")
        print(f"stations={stations['stationCount']} features={stations['sourceStationFeatureCount']} bytes={args.stations.stat().st_size}")
    print(f"routes={registry['routeCount']} sections={registry['sourceSectionFeatureCount']} "
          f"cross_prefecture={registry['crossPrefectureRouteCount']} coverage={len(generated['coverage'])}")
    print(f"json_bytes={args.json.stat().st_size} csv_bytes={args.csv.stat().st_size}")


if __name__ == "__main__":
    main()
