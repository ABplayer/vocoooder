# SPDX-License-Identifier: GPL-2.0-only
"""KiCad 9 ERC, DRC and ideal small-signal check from the schematic netlist."""
import math
from pathlib import Path
import subprocess
import tempfile
import xml.etree.ElementTree as ET

import numpy as np

src = Path(__file__).resolve().parent
base = src / 'Vocoooder-A1-SMD'
with tempfile.TemporaryDirectory() as tmp:
    tmp = Path(tmp)
    for kind, cmd, extra in [('sch', 'erc', []), ('pcb', 'drc', ['--schematic-parity'])]:
        report = tmp / (kind+'.txt')
        result = subprocess.run(['kicad-cli', kind, cmd, '--exit-code-violations', *extra,
                                 '-o', report, base.with_suffix('.kicad_'+kind)])
        if result.returncode != 0:
            print(report.read_text())
            result.check_returncode()
    xml = tmp / 'net.xml'
    subprocess.run(['kicad-cli', 'sch', 'export', 'netlist', '--format', 'kicadxml',
                    '-o', xml, base.with_suffix('.kicad_sch')], check=True)
    tree = ET.parse(xml)

values = {c.get('ref'): c.findtext('value') for c in tree.findall('./components/comp')}
pins = {(node.get('ref'), int(node.get('pin'))): net.get('name').lstrip('/')
        for net in tree.findall('./nets/net') for node in net.findall('node')}


def terminals(name, n=2):
    return tuple(pins[name, i] for i in range(1, n+1))


assert len(pins) == 92
assert terminals('J1', 5) == ('GND','DAC_P','DAC_N','ADC','VBUS')
assert terminals('J2') == ('TIP','GND') and terminals('J3') == ('OUT','GND')
assert terminals('J4', 3) == ('VM','LEVEL','DIFF')
assert terminals('J5', 3) == ('GND','VM','VA')
assert terminals('RV1', 3) == ('GND','TRIM','ATT')
for i, pinpair in enumerate([('VA','HI'),('HI','GND'),('ADC','GND'),('GND','ADC')],1):
    assert terminals('D'+str(i)) == pinpair
for i, pinpair in [(1,('VA','GND')), (4,('DIV','GND')), (8,('PRE','COUP')), (11,('ISO','OUT'))]:
    assert terminals('C'+str(i)) == pinpair
for u in ('U1','U2'):
    assert pins[u,8] == 'VA' and pins[u,4] == 'GND'


def numeric(v):
    s = v.split()[0].replace('4k7','4700')
    return float(s[:-1])*{'k':1e3,'M':1e6,'u':1e-6,'n':1e-9,'p':1e-12}[s[-1]] if s[-1].isalpha() else float(s)


def solve(freq, tip, plus, minus, trim=.5, level=.9999):
    # AC, ideal op-amps, diode clamps off. 23 kOhm ADC and 100 kOhm external load.
    index = {n:i for i,n in enumerate(sorted(set(pins.values())))}
    a = np.zeros((len(index),len(index)),complex)
    b = np.zeros(len(index),complex)
    jw = 2j*math.pi*freq

    def branch(x, y, impedance):
        i, j = index[x], index[y]
        a[i,i] += 1/impedance
        a[j,j] += 1/impedance
        a[i,j] -= 1/impedance
        a[j,i] -= 1/impedance

    for name, v in values.items():
        if name[0] in 'RC' and name[1:].isdigit():
            branch(*terminals(name), numeric(v) if name[0]=='R' else 1/(jw*numeric(v)))
    for part,ratio in [('RV1',trim),('J4',level)]:
        low,mid,high = terminals(part,3)
        branch(low,mid,10000*ratio)
        branch(mid,high,10000*(1-ratio))
    branch('OUT','GND',100000)
    branch('ADC','GND',23000+1/(jw*2.2e-6))
    for u in ('U1','U2'):
        for out, pos, neg in [(1,3,2),(7,5,6)]:
            row = index[pins[u,out]]
            a[row,:] = 0
            a[row,index[pins[u,pos]]] = 1
            a[row,index[pins[u,neg]]] -= 1
    for net,v in [('TIP',tip), ('DAC_P',plus), ('DAC_N',minus), ('GND',0), ('VBUS',0)]:
        row=index[net]
        a[row,:]=0
        a[row,row]=1
        b[row]=v
    return dict(zip(index, np.linalg.solve(a,b)))


for f in [82.4, 220, 1000, 5000]:
    guitar=solve(f,1,0,0)
    dac=solve(f,0,.5,-.5)
    cm=solve(f,0,1,1)
    zin=abs(numeric(values['R4'])/(1-guitar['AC']))
    vin, vout=abs(guitar['ADC']),abs(dac['OUT'])
    assert .25 < vin < .35 and .48 < vout < .51
    assert abs(cm['OUT']) < 1e-6 and abs(guitar['OUT']) < 1e-6
    if f==220:
        assert 950000 < zin < 1050000
    print(f'{f:6.1f} Hz   Zin {zin/1000:.1f} kOhm   input {vin:.4f} V/V   output {vout:.4f} V/V')
