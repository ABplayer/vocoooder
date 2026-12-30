# SPDX-License-Identifier: GPL-2.0-only
"""A1 only. Generate matching JLC assembly tables from the original KiCad 9 job."""
import argparse
import csv
from decimal import Decimal as D
from pathlib import Path
import re
import subprocess
import tempfile
from zipfile import ZipFile

HERE = Path(__file__).resolve().parent
NAME = 'Vocoooder-A1'
WIRES = {'J1', 'J2', 'J3', 'J4', 'J5'}
SOCKETS = {'XS1': 'U1', 'XS2': 'U2'}
SEPARATE = {'U1', 'U2', 'RV2', 'JIN', 'JOUT'}


def require(condition, why):
    if not condition:
        raise ValueError(why)


def assembly_bom():
    rows = [['Comment', 'Designator', 'Footprint', '嘉立创元件编号']]
    refs = set()
    with (HERE / 'BOM.csv').open(encoding='utf-8-sig', newline='') as f:
        for line in csv.DictReader(f):
            names = line['位号'].split('、')
            require(len(names) == int(line['装机']), line['位号'])
            if set(names) <= SEPARATE:
                continue
            names = [SOCKETS.get(x, x) for x in names]
            for ref in names:
                require(ref not in refs, f'Duplicate BOM entry {ref}')
                refs.add(ref)
            rows.append([line['型号'], ','.join(names), line['封装'], line['立创编号']])
    require(len(rows) == 17 and len(refs) == 32, 'Expected 16 part types / 32 placements')
    return rows, refs


def gerber_pads(archive):
    # KiCad 9 X2 flashes in metric 4.6, original single board, no vias.
    def read(suffix):
        return archive.read(NAME + suffix).decode('ascii')

    edge, copper, drill = map(read, ('-Edge_Cuts.gbr', '-F_Cu.gbr', '-PTH.drl'))
    for data in [edge, copper]:
        require('%FSLAX46Y46*%' in data and '%MOMM*%' in data, 'Need metric KiCad 4.6')
    coords = re.findall(r'X(-?\d+)Y(-?\d+)D0[12]\*', edge)
    x0, y0 = (min(D(v) for v in axis) for axis in zip(*coords))
    corners = {(D(x) - x0, D(y) - y0) for x, y in coords}
    require(corners == {(0, 0), (0, 69000000), (100000000, 0), (100000000, 69000000)},
            'Expected A1 100 x 69 mm')
    pads = {}
    # Refuse any unrecognized pad syntax rather than returning partial data.
    for ref, pin, x, y in re.findall(
            r'%TO\.P,(\w+),(\d+)\*%\n(?:%TO\.N,.*?\*%\n)?X(-?\d+)Y(-?\d+)D03\*', copper):
        pads.setdefault(ref, {})[int(pin)] = (D(x) / 1000000, D(y) / 1000000)
    holes = {(D(x), D(y)) for x, y in re.findall(r'X(-?[\d.]+)Y(-?[\d.]+)', drill)}
    flashes = {p for pins in pads.values() for p in pins.values()}
    require('METRIC' in drill and holes == flashes and len(holes) == copper.count('%TO.P,') == 92,
            'A1 plated holes must match all 92 component pads')
    return pads, (x0 / 1000000, y0 / 1000000)


def placement(archive, refs):
    pads, origin = gerber_pads(archive)
    with tempfile.TemporaryDirectory() as tmp:
        pos = Path(tmp) / 'front.csv'
        subprocess.run(['kicad-cli', 'pcb', 'export', 'pos', '--format', 'csv', '--units', 'mm',
                        '--side', 'both', '-o', pos, HERE / (NAME + '.kicad_pcb')], check=True)
        with pos.open(newline='') as f:
            parts = list(csv.DictReader(f))
    require(set(pads) == refs | WIRES == {p['Ref'] for p in parts} and len(parts) == len(pads),
            'PCB/Gerber/BOM reference mismatch')
    rows = [['Designator', 'Mid X', 'Mid Y', 'Layer', 'Rotation']]
    centers = set()
    for part in parts:
        ref = part['Ref']
        pins = pads[ref]
        require(part['Side'] == 'top' and pins[1] == (D(part['PosX']), D(part['PosY'])),
                f'Unexpected layer, origin or anchor for {ref}')
        if ref in WIRES:
            continue
        # All assembled A1 footprints have a symmetrical pin pattern.
        x, y = [(max(axis) + min(axis)) / 2 for axis in zip(*pins.values())]
        require(all((2*x-a, 2*y-b) in pins.values() for a, b in pins.values()), ref)
        x, y = x - origin[0], y - origin[1]
        require(0 < x < 100 and 0 < y < 69 and (x, y) not in centers, ref)
        centers.add((x, y))
        angle = D(part['Rot'])
        require(angle in {0, 90, 180, -90, -180, 270}, ref)
        rows.append([ref, float(x), float(y), 'T', int(angle) % 360])
    return rows


def save(out, stem, rows):
    from openpyxl import Workbook
    book = Workbook()
    sheet = book.active
    sheet.title = stem
    for row in rows:
        sheet.append(row)
    for col in sheet.columns:
        sheet.column_dimensions[col[0].column_letter].width = max(13, max(len(str(c.value)) for c in col)*1.4+6)
    book.save(out / ('A1' + stem + '.xlsx'))
    with (out / ('A1' + stem + '.csv')).open('w', encoding='utf-8-sig', newline='') as f:
        csv.writer(f).writerows(rows)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('gerber', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    bom, refs = assembly_bom()
    with ZipFile(args.gerber) as archive:
        cpl = placement(archive, refs)
    args.output.mkdir(exist_ok=True, parents=True)
    save(args.output, 'CPL', cpl)
    save(args.output, 'BOM', bom)
    print(f'{len(cpl)-1} front-side THT placements / {len(bom)-1} part types')
