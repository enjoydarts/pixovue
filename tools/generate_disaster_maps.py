#!/usr/bin/env python3
"""Create offline display geometry from official JMA JGD2011 GIS archives.
Use shapely and pyshp. Display-only simplification; never use it for area lookup.
"""
import argparse, hashlib, json, tempfile, zipfile
from pathlib import Path
import shapefile
from shapely.geometry import shape


def records(archive):
    with tempfile.TemporaryDirectory() as directory:
        base=Path(directory)/'geometry'
        with zipfile.ZipFile(archive) as source:
            for entry in source.infolist():
                suffix=Path(entry.filename).suffix.lower()
                if suffix not in {'.shp','.shx','.dbf'}: continue
                with source.open(entry) as src, base.with_suffix(suffix).open('wb') as dst:
                    while block:=src.read(1024*1024): dst.write(block)
        reader=shapefile.Reader(str(base),encoding='utf-8')
        for record in reader.iterShapeRecords():
            attrs=record.record.as_dict()
            code=attrs.get('regioncode') or attrs.get('code')
            if not code or not str(code).isdigit(): continue
            geometry=shape(record.shape.__geo_interface__)
            if not geometry.is_empty and geometry.is_valid: yield int(code),geometry
        reader.close()


def polygons(geometry):
    return list(geometry.geoms) if geometry.geom_type=='MultiPolygon' else [geometry]


def coordinates(points):
    converted=[]
    for longitude, latitude in points:
        value=(round(latitude*10000),round(longitude*10000))
        if not converted or converted[-1]!=value: converted.append(value)
    return converted


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for option in ['weather','quake_city','quake_region','tsunami','output']:
        parser.add_argument(option,type=Path)
    args=parser.parse_args()
    vertices=[];paths=[];representatives={}
    def add_path(code,kind,points):
        pts=coordinates(points)
        if len(pts)<(4 if kind in [0,1] else 2):return
        south=min(x[0] for x in pts);north=max(x[0] for x in pts);west=min(x[1] for x in pts);east=max(x[1] for x in pts)
        paths.append((len(vertices),len(pts),code,kind,south,west,north,east));vertices.extend(pts)
    for code,g in records(args.weather):
        biggest=max(polygons(g),key=lambda p:p.area);point=biggest.representative_point();representatives[(0,code)]=(round(point.y*10000),round(point.x*10000))
        # Municipality polygons derive from the official data; small offshore
        # islands are skipped in the small overview map for flash/CPU budgets.
        for polygon in polygons(g.simplify(.009,preserve_topology=True)):
            if polygon.geom_type!='Polygon' or polygon.area<.00012:continue
            add_path(code,0,polygon.exterior.coords)
            for hole in polygon.interiors:add_path(code,1,hole.coords)
    for kind,archive in [(1,args.quake_city),(2,args.quake_region)]:
        for code,g in records(archive):
            polygon=max(polygons(g),key=lambda p:p.area);point=polygon.representative_point();representatives[(kind,code)]=(round(point.y*10000),round(point.x*10000))
    for code,g in records(args.tsunami):
        shape_simplified=g.simplify(.003,preserve_topology=False)
        for line in shape_simplified.geoms if shape_simplified.geom_type=='MultiLineString' else [shape_simplified]:
            if line.geom_type=='LineString':add_path(code,2,line.coords)
    with args.output.open('w') as out:
        out.write('#pragma once\n#include <cstdint>\n#include <cstddef>\nnamespace pixovue::disaster_map::assets {\n')
        out.write('// Generated from JMA public GIS (display-only simplification).\n')
        for archive in [args.weather,args.quake_city,args.quake_region,args.tsunami]:
            with archive.open('rb') as f: out.write(f'// {archive.name}: SHA256 {hashlib.file_digest(f,"sha256").hexdigest()}\n')
        out.write('struct Vertex { int32_t lat, lon; };\nstruct Path { uint32_t offset,count,code; uint8_t kind; int32_t south,west,north,east; };\nstruct Representative { uint32_t code; uint8_t kind; int32_t lat,lon; };\n')
        out.write('inline constexpr Vertex vertices[]={\n')
        for i in range(0,len(vertices),8):out.write('  '+','.join('{%d,%d}'%v for v in vertices[i:i+8])+',\n')
        out.write('};\ninline constexpr Path paths[]={\n')
        for p in paths:out.write('  {'+','.join(map(str,p))+'},\n')
        out.write('};\ninline constexpr Representative representatives[]={\n')
        for (kind,code),(lat,lon) in sorted(representatives.items()):out.write(f'  {{{code},{kind},{lat},{lon}}},\n')
        out.write('};\n}\n')
    print(f'vertices={len(vertices)} paths={len(paths)} representatives={len(representatives)}')

if __name__=='__main__':main()
