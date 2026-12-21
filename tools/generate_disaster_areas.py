#!/usr/bin/env python3
"""Build a code-only index from JMA's area.json and 2026-12-10 code archive.
Inputs are downloaded separately from the documented official URLs.
No device location or GIS geometry is part of the output.
"""
import argparse
import hashlib
import io
import json
import re
import xml.etree.ElementTree as ET
import zipfile
from collections import defaultdict
from pathlib import Path

NS = {'m': 'http://schemas.openxmlformats.org/spreadsheetml/2006/main'}
RID = '{http://schemas.openxmlformats.org/officeDocument/2006/relationships}id'


def rows(workbook, sheet_name):
    with zipfile.ZipFile(io.BytesIO(workbook)) as book:
        root = ET.fromstring(book.read('xl/workbook.xml'))
        relations = {r.get('Id'): r.get('Target') for r in ET.fromstring(book.read('xl/_rels/workbook.xml.rels'))}
        sheet = next(s for s in root.findall('.//m:sheet', NS) if s.get('name') == sheet_name)
        strings = [''.join(x.itertext()) for x in ET.fromstring(book.read('xl/sharedStrings.xml')).findall('m:si', NS)]
        root = ET.fromstring(book.read('xl/' + relations[sheet.get(RID)]))
        for row in root.findall('.//m:row', NS):
            cells = {}
            for cell in row.findall('m:c', NS):
                value = cell.findtext('m:v', namespaces=NS)
                if value is not None:
                    cells[re.match('[A-Z]+', cell.get('r')).group()] = strings[int(value)] if cell.get('t') == 's' else value
            yield cells


def generate(area_path, archive_path):
    hierarchy = json.loads(area_path.read_text())
    with zipfile.ZipFile(archive_path) as archive:
        city = archive.read(next(n for n in archive.namelist() if 'AreaInformationCity-AreaForecastLocalM' in n))
        # The filename of the integrated earthquake/tsunami workbook is encoded in Shift-JIS.
        unified = next(archive.read(n) for n in archive.namelist() if not n[0].isdigit() and n.endswith('.xlsx'))
    cities = {r['A']: r for r in rows(city, 'AreaInformationCity') if re.fullmatch(r'\d{7}', r.get('A', ''))}
    earthquake, tsunami = defaultdict(set), defaultdict(set)
    for sheet, mapping in [('24', earthquake), ('32', tsunami)]:
        for row in rows(unified, sheet):
            if re.fullmatch(r'\d{3}', row.get('A', '')) and re.fullmatch(r'\d{7}', row.get('D', '')):
                mapping[row['D']].add(row['A'])
    area_index = {}
    for code, node in hierarchy['class20s'].items():
        r = cities.get(code)
        if not r or r.get('F') != '1':
            continue
        parent = hierarchy['class15s'].get(node['parent'], {})
        forecast = hierarchy['class10s'].get(parent.get('parent'), {})
        office = forecast.get('parent')
        if office not in hierarchy['offices']:
            continue
        area_index[code] = [office, node['name'], sorted(earthquake[code]), sorted(tsunami[code]),
                           r.get('N') is not None, r.get('X') is not None, r.get('H') == '1', r.get('I') == '1']
    return {'version': '20261210', 'sources': {'areas': hashlib.sha256(area_path.read_bytes()).hexdigest(),
             'codes': hashlib.sha256(archive_path.read_bytes()).hexdigest()}, 'areas': area_index}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('area', type=Path)
    parser.add_argument('archive', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    args.output.write_text(json.dumps(generate(args.area, args.archive), ensure_ascii=False, separators=(',', ':')) + '\n')
