"""Writes the JLCPCB BOM and CPL for the v5 SMD board from parts_smd.py.

CPL coordinates are mm from the board's bottom-left corner, Y up. gen_common.emit() moves the
EasyEDA canvas origin to that same corner, so a Pick & Place export from EasyEDA should give the
same numbers. Rotations follow the EasyEDA/JLCPCB library footprints at 0 degrees; check them in
JLCPCB's placement preview before ordering.
"""
import sys, os, csv, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from parts_smd import SMD_PARTS
import board

OUT = sys.argv[1]
X0_UNITS, Y0_UNITS = 4047.56, 3276.0          # board outline: left edge, bottom edge (EasyEDA units)
def cpl_x(x): return round(x + (board.OX - X0_UNITS) * board.U, 3)
def cpl_y(y): return round((Y0_UNITS - board.OY) * board.U - y, 3)

# rotation in the CPL, per footprint as drawn in parts_smd.py
def rotation(p):
    if p['pkg'] in ('R0805', 'C0805'):
        return 90 if p['rot'] == 90 else 0
    if p['pkg'] == 'SOT-23':
        return 180          # pins 1-2 on the left, pin 3 on the right (270 showed pins at the bottom in the JLCPCB preview)
    return 0

# v4 footprints kept as they are (EasyEDA library parts, pin 1 bottom-left = 0 degrees)
KEPT = [
    dict(des='ADS1', val='ADS1115IDGSR', lcsc='C37593', pkg='VSSOP-10', x=13.06, y=29.97, rot=0),
    dict(des='CAN', val='SN65HVD230DR', lcsc='C12084', pkg='SOIC-8', x=5.18, y=29.97, rot=0),
]

rows = [dict(des=p['des'], val=p['val'], lcsc=p['lcsc'], pkg=p['pkg'], x=p['x'], y=p['y'], rot=rotation(p)) for p in SMD_PARTS]
rows += KEPT

groups = collections.OrderedDict()
for r in rows:
    groups.setdefault((r['val'], r['pkg'], r['lcsc']), []).append(r['des'])
def natkey(d):
    head = d.rstrip('0123456789'); tail = d[len(head):]
    return (head, int(tail) if tail else 0)
with open(os.path.join(OUT, 'BOM_flycontroller-v5-smd.csv'), 'w', newline='') as f:
    w = csv.writer(f)
    w.writerow(['Comment', 'Designator', 'Footprint', 'LCSC Part #'])
    for (val, pkg, lcsc), des in sorted(groups.items(), key=lambda kv: natkey(sorted(kv[1], key=natkey)[0])):
        w.writerow([val, ','.join(sorted(des, key=natkey)), pkg, lcsc])
with open(os.path.join(OUT, 'CPL_flycontroller-v5-smd.csv'), 'w', newline='') as f:
    w = csv.writer(f)
    w.writerow(['Designator', 'Mid X', 'Mid Y', 'Layer', 'Rotation'])
    for r in sorted(rows, key=lambda r: natkey(r['des'])):
        w.writerow([r['des'], '%.3fmm' % cpl_x(r['x']), '%.3fmm' % cpl_y(r['y']), 'Top', r['rot']])
print('BOM lines', len(groups), 'placed parts', len(rows))
