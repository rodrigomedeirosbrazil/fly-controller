"""Re-emits the EasyEDA files from an earlier routing (routed.json) without routing again,
for silkscreen-only changes. Refuses if the pads no longer match the routing.

Usage: python3 -I tools/regen.py tools/routed.json <out dir>
"""
import sys, os, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from geom import Obj
import build
from route import check, render, VR

ROUTED, OUT = sys.argv[1], sys.argv[2]
os.makedirs(OUT, exist_ok=True)
pads, libs, labels = build.load()
r = json.load(open(ROUTED))
tracks = [(n, l, w, [tuple(p) for p in pts]) for n, l, w, pts in r['tracks']]
vias = [tuple(v) for v in r['vias']]
objs = list(pads)
for net, layer, w, pts in tracks:
    for a, b in zip(pts, pts[1:]):
        objs.append(Obj(net, (layer,), 'cap', (a[0], a[1], b[0], b[1], w / 2), 'trk'))
for net, x, y in vias:
    objs.append(Obj(net, (1, 2), 'cap', (x, y, x, y, VR), 'via', True))
viol, split = check(objs)
assert not viol and not split, 'copper changed: route again with gen.py'
path = build.emit(pads, libs, labels, tracks, vias, OUT)
render(objs, tracks, vias, build.silk_preview(labels), os.path.join(OUT, 'routed.png'))
print('wrote', path)
