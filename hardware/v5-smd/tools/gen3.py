import sys, os, json, time, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import route, board
from route import *
from router2 import Router2
from gen_common import ads_stubs, emit

SRC = sys.argv[1]; OUT = sys.argv[2]
pcb, keep, libs, pads = board.load(SRC)
stubs = ads_stubs(pads)
HVN = ['VIN', 'DIV_M']
PWR = ['12V', '3.3V', 'GND']
SIG = [n for n in ORDER if n not in HVN and n not in PWR]
ORDERS = {'sig-first': HVN + SIG + PWR, 'pwr-first': HVN + PWR + SIG, 'pwr-mid': HVN + ['3.3V', '12V'] + SIG + ['GND']}
best = None
for oname, order in ORDERS.items():
    for vc in (55, 90, 140):
        route.VIACOST = float(vc)
        R = Router2(pads, stubs, locked=HVN)
        t0 = time.time()
        nrip = R.run(order, max_rips=300)
        tracks, vias = R.all_tracks(), R.all_vias()
        length = sum(math.hypot(b[0]-a[0], b[1]-a[1]) for _, _, _, pts in tracks for a, b in zip(pts, pts[1:]))
        score = len(R.fail) * 1e6 + len(vias) * 8 + length
        print('%-9s via=%3d  %.0fs rips %3d fails %d vias %2d len %.0f score %.0f' % (oname, vc, time.time()-t0, nrip, len(R.fail), len(vias), length, score), flush=True)
        if best is None or score < best[0]:
            best = (score, R, oname, vc)
score, R, oname, vc = best
print('BEST', oname, vc, score, R.fail)
tracks, vias, objs = R.all_tracks(), R.all_vias(), R.all_objs()
viol, split = check(objs)
emit(pcb, keep, libs, pads, objs, tracks, vias, OUT)
