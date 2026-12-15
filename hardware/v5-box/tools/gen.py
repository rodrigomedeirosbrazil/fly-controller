"""Routes the v5-box board and writes the EasyEDA files.

Usage: python3 -I tools/gen.py <out dir> [config ...]
A config is <order>:<via cost>, e.g. pwr-first:90. Without configs it tries all of them and keeps the
best (fewest failures, then fewest vias, then shortest length). Routing is not deterministic across
configs: a second run gives a different but equally checked board.
"""
import sys, os, json, time, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import route, build
from route import ORDER, check, render
from router2 import Router2

OUT = sys.argv[1]
os.makedirs(OUT, exist_ok=True)
pads, libs, labels = build.load()
stubs = build.ads_stubs(pads)
HVN = ['VIN', 'DIV_M']
PWR = ['12V', '3.3V', 'GND']
SIG = [n for n in ORDER if n not in HVN and n not in PWR]
ORDERS = {'sig-first': HVN + SIG + PWR, 'pwr-first': HVN + PWR + SIG, 'pwr-mid': HVN + ['3.3V', '12V'] + SIG + ['GND']}
configs = sys.argv[2:] or ['%s:%d' % (o, v) for o in ORDERS for v in (55, 90, 140)]
best = None
for cfg in configs:
    oname, vc = cfg.split(':')
    route.VIACOST = float(vc)
    R = Router2(pads, stubs, locked=HVN)
    t0 = time.time()
    nrip = R.run(ORDERS[oname], max_rips=300, log=lambda *a: None)
    tracks, vias = R.all_tracks(), R.all_vias()
    length = sum(math.hypot(b[0] - a[0], b[1] - a[1]) for _, _, _, pts in tracks for a, b in zip(pts, pts[1:]))
    score = len(R.fail) * 1e6 + len(vias) * 8 + length
    print('%-9s via=%3s  %4.0fs rips %3d fails %d vias %2d len %.0f score %.0f' % (oname, vc, time.time() - t0, nrip,
          len(R.fail), len(vias), length, score), flush=True)
    if best is None or score < best[0]:
        best = (score, R, cfg)
score, R, cfg = best
print('BEST', cfg, round(score), R.fail)
tracks, vias, objs = R.all_tracks(), R.all_vias(), R.all_objs()
viol, split = check(objs)
json.dump(dict(config=cfg, tracks=tracks, vias=vias), open(os.path.join(OUT, 'routed.json'), 'w'))
path = build.emit(pads, libs, labels, tracks, vias, OUT)
render(objs, tracks, vias, build.silk_preview(labels), os.path.join(OUT, 'routed.png'))
print('wrote', path)
