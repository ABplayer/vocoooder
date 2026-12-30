# SPDX-License-Identifier: GPL-2.0-only
"""Generate the single-board A1-SMD Gerber and JLC assembly files with KiCad 9."""
import argparse
import csv
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory
from zipfile import ZipFile, ZIP_DEFLATED

from openpyxl import Workbook, load_workbook

HERE = Path(__file__).resolve().parent
NAME = 'Vocoooder-A1-SMD'
BOARD = HERE / (NAME + '.kicad_pcb')
SCHEMATIC = HERE / (NAME + '.kicad_sch')


def check(condition, message):
    if not condition:
        raise ValueError(message)


def cli(*args):
    subprocess.run(['kicad-cli', *args], check=True)


def save(out, key, rows):
    wb = Workbook()
    sheet = wb.active
    sheet.title = key
    for row in rows:
        sheet.append(row)
    for col in sheet.columns:
        sheet.column_dimensions[col[0].column_letter].width = max(14, max(len(str(c.value)) for c in col)*1.5+6)
    xlsx = out / f'A1SMD{key}.xlsx'
    wb.save(xlsx)
    check(list(load_workbook(xlsx).active.values) == list(map(tuple, rows)), f'Bad {key} workbook')
    with xlsx.with_suffix('.csv').open('w', encoding='utf-8-sig', newline='') as f:
        csv.writer(f).writerows(rows)


def tables(root, pos):
    with (HERE / 'BOM.csv').open(encoding='utf-8-sig', newline='') as f:
        reader = csv.reader(f)
        bom = [next(reader)[:4]]
        packages = {}
        for model, names, package, code, count, spec, url in reader:
            refs = names.split(',')
            check(len(refs) == int(count) and re.fullmatch('C[0-9]+', code), names)
            for ref in refs:
                check(ref not in packages, 'Duplicate ' + ref)
                packages[ref] = package
            bom.append([model, names, package, code])
    check(len(packages) == 32 and len(bom) == 16, 'Expected 32 placements / 15 part types')

    def layer(suffix):
        raw = (root / (NAME + '-' + suffix + '.gbr')).read_text()
        check('%FSLAX46Y46*%' in raw and '%MOMM*%' in raw, 'Need metric 4.6 Gerber')
        return raw

    # Edge centreline, not the width of the outline stroke in the job metadata.
    edges = re.findall(r'X(-?\d+)Y(-?\d+)D0[12]\*', layer('Edge_Cuts'))
    x0, y0 = [min(map(int, axis)) for axis in zip(*edges)]
    check({(int(x)-x0, int(y)-y0) for x, y in edges} ==
          {(0, 0), (64000000, 0), (0, 42000000), (64000000, 42000000)}, 'Unexpected board outline')
    pads = {}
    for ref, pin, x, y in re.findall(
            r'%TO\.P,(\w+),(\d+)\*%\n(?:%TO\.N,.*?\*%\n)?X(-?\d+)Y(-?\d+)D03\*', layer('F_Cu')):
        pads.setdefault(ref, {})[int(pin)] = (int(x), int(y))
    check(set(pads) == set(packages) | {'J1','J2','J3','J4','J5'}, 'Unexpected copper pad references')
    plated = {(round(float(x)*1e6), round(float(y)*1e6)) for x,y in re.findall(
        r'X(-?[\d.]+)Y(-?[\d.]+)', (root / (NAME+'-PTH.drl')).read_text())}
    wire_pads = {pt for ref in pads if ref.startswith('J') for pt in pads[ref].values()}
    # Excellon rounds the six-place Gerber positions to 0.001 mm.
    def drilled(pt):
        return any(abs(pt[0]-x) <= 500 and abs(pt[1]-y) <= 500 for x,y in plated)
    check(len(wire_pads) == 15 and all(map(drilled, wire_pads)), 'Verify J1-J5 holes')
    smd = [xy for ref in packages for xy in pads[ref].values()]
    paste = [(int(x), int(y)) for x,y in re.findall(r'X(-?\d+)Y(-?\d+)D03\*', layer('F_Paste'))]
    check(len(smd) == len(set(smd)) == 77 and sorted(smd) == sorted(paste), 'Stencil mismatch')
    check(not any(map(drilled, smd)), 'Drilled solder pad')
    cpl = [['Designator', 'Mid X', 'Mid Y', 'Layer', 'Rotation']]
    with pos.open(newline='') as f:
        for row in csv.DictReader(f):
            ref = row['Ref']
            x, y = (round(float(row[k])*1e6) for k in ['PosX', 'PosY'])
            deg = float(row['Rot']) % 360
            check(row['Side'] == 'top' and deg in (0, 90, 180, 270), ref)
            fp = row['Package']
            if ref == 'RV1':
                check('TC33X' in fp and packages[ref].startswith('SMD-3P'), ref)
            else:
                check(packages[ref] in fp, ref + ' package mismatch')
            pins = pads[ref]
            if ref.startswith('U'):
                check(deg == 0 and len(pins) == 8 and pins[1][0] < x and pins[1][1] > y, ref)
            if ref.startswith('D'):
                check(deg == (90 if ref == 'D4' else 270) and
                      (pins[1][1] < y) == (ref == 'D4'), ref)
            if ref == 'RV1':
                # Asymmetric land pattern. Use the rotor origin, not the mean of three pins.
                offsets = {1: (-1800000,1000000), 2: (1450000,0), 3: (-1800000,-1000000)}
                check(deg == 0 and all(abs(pins[i][0]-x-u) <= 2 and abs(pins[i][1]-y-v) <= 2
                                       for i, (u,v) in offsets.items()), ref)
            else:
                for axis, origin in zip(zip(*pins.values()), (x,y)):
                    check(abs((min(axis)+max(axis))/2-origin) <= 2, ref + ' off centre')
            cpl.append([ref, round((x-x0)/1e6, 4), round((y-y0)/1e6, 4), 'T', int(deg)])
    check(len(cpl) == 33 and {r[0] for r in cpl[1:]} == set(packages), 'BOM and CPL mismatch')
    return bom, cpl


def export(out):
    out.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        fab = tmp / 'fab'
        fab.mkdir()
        cli('sch', 'erc', '--exit-code-violations', '-o', tmp/'erc.rpt', SCHEMATIC)
        cli('pcb', 'drc', '--schematic-parity', '--all-track-errors', '--exit-code-violations',
            '-o', tmp/'drc.rpt', BOARD)
        cli('pcb', 'export', 'gerbers', '--layers', 'F.Cu,B.Cu,F.Mask,B.Mask,F.Paste,F.Silkscreen,Edge.Cuts',
            '--no-protel-ext', '-o', str(fab)+'/', BOARD)
        cli('pcb', 'export', 'drill', '--format', 'excellon', '--excellon-separate-th',
            '-o', str(fab)+'/', BOARD)
        cli('pcb', 'export', 'pos', '--format', 'csv', '--units', 'mm', '--smd-only', '--exclude-dnp',
            '-o', tmp/'pos.csv', BOARD)
        bom, cpl = tables(fab, tmp/'pos.csv')
        files = sorted([*fab.glob('*.gbr'), *fab.glob('*.drl')])
        check(len(files) == 9, 'Expected 7 Gerbers and 2 drill files')
        with ZipFile(out/'A1SMDGerber.zip', 'w', ZIP_DEFLATED) as archive:
            for p in files:
                archive.write(p, p.name)
        save(out, 'BOM', bom)
        save(out, 'CPL', cpl)
        print('A1-SMD: 64 x 42 mm, 15 part types, 32 top placements, 77 paste apertures, 15 wire pads')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    export(parser.parse_args().output)
