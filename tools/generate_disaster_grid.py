#!/usr/bin/env python3
"""Generate conservative 0.01-degree interior cells from JMA's official
2026-12-02 AreaInformationCity_weather_GIS (JGD2011). Requires pyshp, numpy,
shapely. A cell must be entirely inside a real, valid polygon; boundary cells,
invalid shapes, and ambiguous overlaps are omitted. Never simplify boundaries.
"""
import argparse
import hashlib
import json
import math
import tempfile
import zipfile
from pathlib import Path
import numpy as np
import shapefile
import shapely
from shapely.geometry import shape

SCALE = 100


def build(archive, known):
    grid = {}
    invalid = set()
    with tempfile.TemporaryDirectory() as tmp:
        with zipfile.ZipFile(archive) as src:
            for member in src.infolist():
                # Only the three spatial files are needed. Ignore other entries.
                if Path(member.filename).suffix.lower() in {'.shp', '.shx', '.dbf'}:
                    out = Path(tmp) / ('boundary' + Path(member.filename).suffix.lower())
                    with src.open(member) as source, out.open('wb') as target:
                        while data := source.read(1024 * 1024):
                            target.write(data)
        reader = shapefile.Reader(str(Path(tmp) / 'boundary.shp'), encoding='utf-8')
        for item in reader.iterShapeRecords():
            code = item.record['regioncode']
            if code not in known:
                continue
            geometry = shape(item.shape.__geo_interface__)
            if not geometry.is_valid:
                invalid.add(code)
                continue
            for polygon in geometry.geoms if geometry.geom_type == 'MultiPolygon' else [geometry]:
                if polygon.geom_type != 'Polygon':
                    continue
                west, south, east, north = polygon.bounds
                x0, x1 = math.ceil(west*SCALE), math.floor(east*SCALE)
                y0, y1 = math.ceil(south*SCALE), math.floor(north*SCALE)
                if x1 <= x0 or y1 <= y0:
                    continue
                shapely.prepare(polygon)
                for y in range(y0, y1):
                    xs = np.arange(x0, x1)
                    # No approximation or substituted labels: every cell's full box must lie in the polygon.
                    cells = shapely.box(xs/SCALE, y/SCALE, (xs+1)/SCALE, (y+1)/SCALE)
                    inside = shapely.contains_properly(polygon, cells)
                    for x in xs[inside]:
                        key = (y, int(x))
                        old = grid.get(key)
                        if old is None:
                            grid[key] = code
                        elif old != code:
                            grid[key] = ''
        reader.close()
    rows = {}
    for (y,x),code in sorted(grid.items()):
        if not code or code in invalid:
            continue
        runs = rows.setdefault(str(y), [])
        if runs and runs[-1][1] + 1 == x and runs[-1][2] == code:
            runs[-1][1] = x
        else:
            runs.append([x,x,code])
    return {'version':'20261202','scale':SCALE,'sourceSha256':hashlib.file_digest(archive.open('rb'),'sha256').hexdigest(),
            'omittedInvalidShapes':len(invalid),'rows':rows}

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive',type=Path);parser.add_argument('areas',type=Path);parser.add_argument('output',type=Path)
    args=parser.parse_args()
    index=build(args.archive,json.loads(args.areas.read_text())['areas'])
    args.output.write_text(json.dumps(index,separators=(',',':'))+'\n')
    print('Rows:',len(index['rows']),'runs:',sum(map(len,index['rows'].values())),'invalid shapes omitted:',index['omittedInvalidShapes'])
