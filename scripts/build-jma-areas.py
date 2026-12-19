#!/usr/bin/env python3
"""Build clipped, simplified JMA weather-area tiles for Cloudflare KV bulk put."""

from __future__ import annotations

import argparse
import json
import math
import os
import sys
import zipfile
from collections import Counter
from pathlib import Path
from typing import Any

import shapefile
from shapely.geometry import MultiPolygon, Polygon, box, shape
from shapely.strtree import STRtree

SOURCE_URL = "https://www.data.jma.go.jp/developer/gis/20261202_AreaInformationCity_weather_GIS.zip"
SOURCE_PAGE = "https://www.data.jma.go.jp/developer/gis.html"
SOURCE_NAME = "市町村等（気象警報等）"
SOURCE_DATE = "2026-12-02"
VERSION = "v20261202"
TILE_DEGREES = 2
PADDING_DEGREES = 0.01
# In geographic longitude/latitude coordinates, 0.00015 degrees is at most
# approximately 16.7 m in either axis at the equator (and less east-west
# elsewhere); the planar simplification displacement is therefore < 20 m.
SIMPLIFY_DEGREES = 0.00015
COORDINATE_DECIMALS = 6
POSITION_UNCERTAINTY_DEGREES = 0.002
MAX_VALUE_BYTES = 25_000_000
MAX_ENTRIES = 100


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--zip", required=True, type=Path, help="Official JMA ZIP archive")
    parser.add_argument(
        "--output",
        default=Path("/tmp/pixovue-jma-areas-bulk.json"),
        type=Path,
        help="Wrangler KV bulk put JSON output path",
    )
    parser.add_argument("--max-value-bytes", type=int, default=MAX_VALUE_BYTES)
    parser.add_argument("--max-entries", type=int, default=MAX_ENTRIES)
    return parser.parse_args()


def find_shapefile(source_zip: Path, work_dir: Path) -> Path:
    work_dir.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(source_zip) as archive:
        shp_files = [entry for entry in archive.infolist() if entry.filename.lower().endswith(".shp")]
        if len(shp_files) != 1:
            raise ValueError(f"Expected exactly one SHP file, found {len(shp_files)}")
        root = work_dir.resolve()
        for entry in archive.infolist():
            target = (work_dir / entry.filename).resolve()
            if not target.is_relative_to(root):
                raise ValueError(f"Archive path escapes extraction directory: {entry.filename!r}")
        archive.extractall(work_dir)
    return work_dir / shp_files[0].filename


def tile_start(value: float) -> int:
    return math.floor(value / TILE_DEGREES) * TILE_DEGREES


def tile_key(lat_start: int, lon_start: int) -> str:
    lat = f"N{lat_start:02d}" if lat_start >= 0 else f"S{abs(lat_start):02d}"
    lon = f"E{lon_start:03d}" if lon_start >= 0 else f"W{abs(lon_start):03d}"
    return f"{lat}{lon}"


def geometry_polygons(geometry: Polygon | MultiPolygon) -> list[list[list[list[float]]]]:
    parts = list(geometry.geoms) if isinstance(geometry, MultiPolygon) else [geometry]
    polygons: list[list[list[list[float]]]] = []
    for polygon in parts:
        rings: list[list[list[float]]] = []
        for ring in [polygon.exterior, *polygon.interiors]:
            rings.append([[round(float(x), COORDINATE_DECIMALS), round(float(y), COORDINATE_DECIMALS)] for x, y in ring.coords])
        if rings and len(rings[0]) >= 4:
            polygons.append(rings)
    return polygons


def feature_data(properties: dict[str, Any], geometry: Polygon | MultiPolygon) -> dict[str, Any]:
    min_x, min_y, max_x, max_y = geometry.bounds
    code = properties["regioncode"].strip()
    if code and (len(code) != 7 or not code.isdigit()):
        raise ValueError(f"Unexpected JMA region code: {code!r}")
    return {
        "code": code or None,
        "regionName": properties["regionname"].strip() or None,
        "name": properties["name"].strip() or None,
        "kana": properties["namekana"].strip() or None,
        "bbox": [round(float(v), COORDINATE_DECIMALS) for v in (min_x, min_y, max_x, max_y)],
        "polygons": geometry_polygons(geometry),
    }


def manifest() -> dict[str, Any]:
    return {
        "source": SOURCE_NAME,
        "sourceUrl": SOURCE_URL,
        "catalogUrl": SOURCE_PAGE,
        "sourceUpdatedAt": SOURCE_DATE,
        "attribution": f"気象庁「{SOURCE_NAME}」GISデータ（2026年12月2日更新）を加工して作成",
        "license": "気象庁ホームページ利用規約（公共データ利用規約 第1.0版）に従い、出典と加工を明記。",
        "coordinateSystem": "JGD2011 geographic coordinates; longitude, latitude (EPSG:6668)",
        "sourceDataFields": ["regioncode", "regionname", "name", "namekana"],
        "generation": {
            "schemaVersion": 1,
            "tileDegrees": TILE_DEGREES,
            "paddingDegrees": PADDING_DEGREES,
            "simplificationToleranceDegrees": SIMPLIFY_DEGREES,
            "simplificationToleranceMetersUpperBound": 20,
            "coordinateDecimals": COORDINATE_DECIMALS,
            "coordinateRoundoffDegreesUpperBound": 0.0000005,
            "positionUncertaintyDegrees": POSITION_UNCERTAINTY_DEGREES,
            "boundaryPolicy": "unknown within the position uncertainty buffer; unknown on no or multiple matching areas",
        },
        "baseMapAcknowledgement": "JMA states it used GSI digital maps under approval numbers Heisei 30 Jo-shi 401; Reiwa 2 Jo-shi 125; Reiwa 3 Jo-shi 90, 123, 648; Reiwa 4 Jo-shi 437; Reiwa 5 Jo-shi 71; Reiwa 6 Jo-shi 382; Reiwa 7 Jo-shi 395.",
    }


def read_source(shp_path: Path) -> tuple[list[Any], list[dict[str, Any]]]:
    reader = shapefile.Reader(str(shp_path), encoding="utf-8")
    fields = [field[0] for field in reader.fields[1:]]
    expected = ["regioncode", "regionname", "name", "namekana"]
    if fields != expected:
        raise ValueError(f"Unexpected DBF fields: {fields!r}")
    geoms: list[Any] = []
    records: list[dict[str, Any]] = []
    for record, source_shape in zip(reader.iterRecords(), reader.iterShapes(), strict=True):
        geometry = shape(source_shape.__geo_interface__)
        if geometry.is_empty or geometry.geom_type not in {"Polygon", "MultiPolygon"}:
            raise ValueError(f"Unexpected geometry at row {len(geoms)}: {geometry.geom_type}")
        if not geometry.is_valid:
            raise ValueError(f"Invalid source geometry at row {len(geoms)}")
        geoms.append(geometry)
        records.append(dict(zip(expected, record, strict=True)))
    if len(geoms) != 1821:
        raise ValueError(f"Unexpected feature count: {len(geoms)}")
    codes = [record["regioncode"].strip() for record in records if record["regioncode"].strip()]
    if len(set(codes)) != len(codes):
        raise ValueError("Source regioncode values are not unique")
    return geoms, records


def build_entries(shp_path: Path, max_value_bytes: int, max_entries: int) -> tuple[list[dict[str, str]], dict[str, Any]]:
    geoms, records = read_source(shp_path)
    tree = STRtree(geoms)
    candidates: set[tuple[int, int]] = set()
    for geometry in geoms:
        min_x, min_y, max_x, max_y = geometry.bounds
        for lat in range(tile_start(min_y), tile_start(max_y) + 1, TILE_DEGREES):
            for lon in range(tile_start(min_x), tile_start(max_x) + 1, TILE_DEGREES):
                candidates.add((lat, lon))

    entries: list[dict[str, str]] = []
    value_sizes: list[int] = []
    feature_counts = Counter()
    for lat_start, lon_start in sorted(candidates):
        tile_bounds = [lon_start, lat_start, lon_start + TILE_DEGREES, lat_start + TILE_DEGREES]
        padded_bounds = [
            tile_bounds[0] - PADDING_DEGREES,
            tile_bounds[1] - PADDING_DEGREES,
            tile_bounds[2] + PADDING_DEGREES,
            tile_bounds[3] + PADDING_DEGREES,
        ]
        clipping_box = box(*padded_bounds)
        indexes = sorted(int(i) for i in tree.query(clipping_box, predicate="intersects"))
        areas = []
        for index in indexes:
            clipped = geoms[index].intersection(clipping_box)
            if clipped.is_empty:
                continue
            if clipped.geom_type not in {"Polygon", "MultiPolygon"}:
                continue
            simplified = clipped.simplify(SIMPLIFY_DEGREES, preserve_topology=True)
            if simplified.is_empty or simplified.geom_type not in {"Polygon", "MultiPolygon"}:
                continue
            if not simplified.is_valid:
                raise ValueError(f"Invalid simplified geometry in tile {tile_key(lat_start, lon_start)}")
            areas.append(feature_data(records[index], simplified))
        if not areas:
            continue
        doc = {
            "manifest": manifest(),
            "tile": {"key": tile_key(lat_start, lon_start), "bounds": tile_bounds, "clippedBounds": padded_bounds},
            "areas": areas,
        }
        value = json.dumps(doc, ensure_ascii=False, separators=(",", ":"), allow_nan=False)
        size = len(value.encode("utf-8"))
        if size > max_value_bytes:
            raise ValueError(f"KV value exceeds the configured limit: {tile_key(lat_start, lon_start)} ({size} bytes)")
        entries.append({"key": f"jma-area:{VERSION}:{tile_key(lat_start, lon_start)}", "value": value})
        value_sizes.append(size)
        feature_counts[tile_key(lat_start, lon_start)] = len(areas)
    if len(entries) > max_entries:
        raise ValueError(f"KV entry count exceeds limit: {len(entries)} > {max_entries}")
    stats = {
        "sourceFeatures": len(geoms),
        "sourceFeaturesWithCode": sum(bool(record["regioncode"].strip()) for record in records),
        "sourceFeaturesWithoutCode": sum(not record["regioncode"].strip() for record in records),
        "candidateTiles": len(candidates),
        "outputTiles": len(entries),
        "largestValueBytes": max(value_sizes, default=0),
        "totalValueBytes": sum(value_sizes),
        "areasPerTile": dict(feature_counts),
    }
    return entries, stats


def main() -> int:
    args = parse_args()
    if not args.zip.is_file():
        print(f"JMA ZIP not found: {args.zip}", file=sys.stderr)
        return 2
    with zipfile.ZipFile(args.zip) as archive:
        expanded_bytes = sum(info.file_size for info in archive.infolist())
    if expanded_bytes > 1_000_000_000:
        raise ValueError(f"Unexpected expanded archive size: {expanded_bytes}")
    work_dir = Path("/tmp/pixovue-jma-areas-extracted")
    shp_path = find_shapefile(args.zip, work_dir)
    entries, stats = build_entries(shp_path, args.max_value_bytes, args.max_entries)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    temporary = args.output.with_suffix(args.output.suffix + ".tmp")
    temporary.write_text(json.dumps(entries, ensure_ascii=False, separators=(",", ":")), encoding="utf-8")
    os.replace(temporary, args.output)
    print(json.dumps({**stats, "bulkFile": str(args.output), "kvWriteCount": len(entries)}, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
