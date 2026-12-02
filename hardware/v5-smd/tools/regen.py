"""Re-emits the PCB from an earlier routing (routed.json) without routing again: for silkscreen-only changes."""
import sys, os, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import board
from board import Obj
from route import check
from gen_common import emit

SRC, ROUTED, OUT = sys.argv[1], sys.argv[2], sys.argv[3]
pcb, keep, libs, pads = board.load(SRC)
r = json.load(open(ROUTED))
tracks = [(n, l, w, [tuple(p) for p in pts]) for n, l, w, pts in r['tracks']]
vias = [tuple(v) for v in r['vias']]
from route import VR
objs = list(pads)
for net, layer, w, pts in tracks:
    for a, b in zip(pts, pts[1:]):
        objs.append(Obj(net, (layer,), 'cap', (a[0], a[1], b[0], b[1], w / 2), 'trk'))
for net, x, y in vias:
    objs.append(Obj(net, (1, 2), 'cap', (x, y, x, y, VR), 'via', True))
viol, split = check(objs)
assert not viol and not split, 'copper changed: re-route instead'
emit(pcb, keep, libs, pads, objs, tracks, vias, OUT)
