#!/usr/bin/env python3
"""Generate a simplified, offline ISO country map from Natural Earth 1:50m v5.1.1."""
import argparse
import hashlib
import tempfile
import zipfile
from pathlib import Path

import shapefile
from shapely.geometry import shape


def project(lon, lat):
    return round((lon + 180) * 1000 / 360), round((90 - lat) * 600 / 180)


def ring_points(ring):
    result = []
    for lon, lat in ring.coords:
        point = project(lon, lat)
        if not result or result[-1] != point:
            result.append(point)
    if len(result) > 1 and result[0] != result[-1]:
        result.append(result[0])
    return result


def generate(archive, output):
    vertices, paths, countries = [], [], {}
    with tempfile.TemporaryDirectory() as tmp:
        with zipfile.ZipFile(archive) as src:
            for suffix in (".shp", ".shx", ".dbf"):
                member = next(n for n in src.namelist() if n.endswith(suffix))
                Path(tmp, "country" + suffix).write_bytes(src.read(member))
        reader = shapefile.Reader(str(Path(tmp, "country.shp")), encoding="utf-8")
        for record in reader.iterShapeRecords():
            attrs = record.record.as_dict()
            code = attrs.get("ISO_A2_EH") or attrs.get("ISO_A2")
            if not isinstance(code, str) or len(code) != 2 or not code.isalpha():
                code = "??"
            geom = shape(record.shape.__geo_interface__)
            if geom.is_empty:
                continue
            if not geom.is_valid:
                geom = geom.buffer(0)
            if geom.is_empty:
                continue
            representative = geom.representative_point()
            before = len(paths)
            polygons = geom.simplify(.13, preserve_topology=True)
            for polygon in getattr(polygons, "geoms", [polygons]):
                if polygon.geom_type != "Polygon":
                    continue
                for ring, hole in [(polygon.exterior, False), *((r, True) for r in polygon.interiors)]:
                    points = ring_points(ring)
                    if len(set(points)) < 3:
                        continue
                    paths.append((len(vertices), len(points), code, hole))
                    vertices.extend(points)
            if code != "??":
                x, y = project(representative.x, representative.y)
                countries[code] = (x, y, len(paths) == before)
        reader.close()
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    with output.open("w") as out:
        out.write("#pragma once\n#include <cstdint>\nnamespace pixovue::infra_world {\n")
        out.write("// Natural Earth 1:50m Admin 0 Countries v5.1.1, public domain.\n")
        out.write(f"// Source SHA256: {digest}\n")
        out.write("struct Vertex {int16_t x,y;};\nstruct Path {uint32_t offset;uint16_t count;char country[3];bool hole;};\n")
        out.write("struct CountryPoint {char country[3];int16_t x,y;bool tiny;};\n")
        out.write("inline constexpr Vertex vertices[]={\n")
        for i in range(0, len(vertices), 10):
            out.write("  " + ",".join("{%d,%d}" % xy for xy in vertices[i:i+10]) + ",\n")
        out.write("};\ninline constexpr Path paths[]={\n")
        for offset, count, code, hole in paths:
            out.write(f'  {{{offset},{count},"{code}",{str(hole).lower()}}},\n')
        out.write("};\ninline constexpr CountryPoint countries[]={\n")
        for code, (x, y, tiny) in sorted(countries.items()):
            out.write(f'  {{"{code}",{x},{y},{str(tiny).lower()}}},\n')
        out.write("};\n}\n")
    print(f"{len(vertices)} vertices, {len(paths)} paths, {len(countries)} country codes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    generate(args.archive, args.output)
