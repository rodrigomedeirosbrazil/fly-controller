"""Re-reads the written EasyEDA file from scratch and checks it: copper clearance and connectivity,
track-to-edge distance, the antenna strip and no vias under the ESP32, and silkscreen over exposed pads.
Also renders the top view and the bottom view (as seen from below) of the file.

Usage: python3 -I tools/verify.py <pcb.json> <out dir>
"""
import sys, os, json, math, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from geom import *
import layout
from route import check, render, VR

PCB, OUT = sys.argv[1], sys.argv[2]
pcb = json.load(open(PCB))
objs, tracks, vias, nc = [], [], [], [0]
silk = {3: [], 4: []}
problems = []
widths = collections.Counter()


def pts_of(s):
    v = [float(t) for t in s.split()]
    return [(mm_x(a), mm_y(b)) for a, b in zip(v[0::2], v[1::2])]


def path_lines(path):
    out = []
    for sub in path.replace('L', ' ').split('M'):
        v = [float(t) for t in sub.split()] if sub.strip() and all(c in '0123456789.- ' for c in sub) else []
        if len(v) >= 4:
            out.append([(mm_x(a), mm_y(b)) for a, b in zip(v[0::2], v[1::2])])
    return out


for s in pcb['shape']:
    assert '\n' not in s
    f = s.split('~')
    if f[0] == 'TRACK' and f[2] in ('1', '2'):
        pts = pts_of(f[4])
        w = float(f[1]) * U
        widths[(f[3] in HV, round(w, 3))] += 1
        tracks.append((f[3], int(f[2]), w, pts))
        for a, b in zip(pts, pts[1:]):
            objs.append(Obj(f[3], (int(f[2]),), 'cap', (a[0], a[1], b[0], b[1], w / 2), 'trk'))
            for x, y in (a, b):
                if not (0.3 <= x - w / 2 and x + w / 2 <= W - 0.3 and 0.3 <= y - w / 2 and y + w / 2 <= H - 0.3):
                    problems.append(('track near edge', f[3], round(x, 2), round(y, 2)))
    elif f[0] == 'TRACK' and f[2] in ('3', '4'):
        silk[int(f[2])].append((float(f[1]) * U, pts_of(f[4])))
    elif f[0] == 'VIA':
        x, y, r = mm_x(f[1]), mm_y(f[2]), float(f[3]) * U / 2
        vias.append((f[4], x, y))
        objs.append(Obj(f[4], (1, 2), 'cap', (x, y, x, y, r), 'via', True))
    elif f[0] == 'LIB':
        ps = s.split('#@$')
        des = [p.split('~')[10] for p in ps if p.startswith('TEXT~P')][0]
        for p in ps:
            if p.startswith('PAD~'):
                objs.append(file_pad_obj(p, des, nc))
            elif p.startswith('TRACK~'):
                g = p.split('~')
                silk[int(g[2])].append((float(g[1]) * U, pts_of(g[4])))
            elif p.startswith('TEXT~P') or p.startswith('TEXT~L'):
                g = p.split('~')
                if g[7] == '3' and g[12] != 'none':
                    silk[3] += [(0.15, pl) for pl in path_lines(g[11])]

print('file:', os.path.basename(PCB), 'pads', sum(1 for o in objs if o.tag not in ('trk', 'via')),
      'track pieces', len(tracks), 'vias', len(vias))
print('track widths (is_HV, mm): count', dict(widths))
viol, split = check(objs)
pins = collections.Counter(o.net for o in objs if o.tag not in ('trk', 'via') and not o.net.startswith('NC_'))
single = [n for n, c in pins.items() if c < 2]
print('nets:', len(pins), ' single-pin nets:', single)

# keepouts (exact: segment-to-rectangle distance against the copper half-width)
def seg_rect_gap(p, q, r):
    n = max(2, int(math.hypot(q[0] - p[0], q[1] - p[1]) / 0.05))
    best = 9
    for i in range(n + 1):
        x, y = p[0] + (q[0] - p[0]) * i / n, p[1] + (q[1] - p[1]) * i / n
        best = min(best, math.hypot(max(r[0] - x, x - r[2], 0), max(r[1] - y, y - r[3], 0)))
    return best
def inside(o, r):
    x1, y1, x2, y2, rad = o.g
    return seg_rect_gap((x1, y1), (x2, y2), r) < rad - 1e-6
a, e = layout.ANTENNA_KEEPOUT, layout.ESP_BODY
for o in objs:
    if o.tag not in ('trk', 'via'):
        continue
    if inside(o, a):
        problems.append(('copper in antenna strip', o.net, tuple(round(v, 2) for v in o.center())))
    if o.tag == 'via' and inside(o, e):
        problems.append(('via under ESP32', o.net, tuple(round(v, 2) for v in o.center())))

# silkscreen over exposed copper (pads; JLCPCB clips it, so it would be lost)
pad_objs_ = [o for o in objs if o.tag not in ('trk', 'via')]
silk_hits = collections.Counter()
for layer, side in ((3, 1), (4, 2)):
    for w, pl in silk[layer]:
        for o in pad_objs_:
            if side not in o.layers:
                continue
            b = o.bbox()
            for p, q in zip(pl, pl[1:]):
                if seg_rect_gap(p, q, b) < w / 2 + 0.05:
                    silk_hits[(layer, o.tag)] += 1
                    break
print('silk over pads:', dict(silk_hits) or 'none')

length = collections.defaultdict(float)
for net, l, w, pts in tracks:
    length[net] += sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(pts, pts[1:]))
print('HV track length mm:', {n: round(length[n], 1) for n in HV})
for p in problems:
    print('PROBLEM', p)

top_silk = [('line', pl) for w, pl in silk[3]]
render(objs, tracks, vias, top_silk + [('bline', pl) for w, pl in silk[4]], os.path.join(OUT, 'preview_v5box.png'))

# bottom view: mirror x, bottom copper and bottom silk only
def mx(x): return W - x
bt = [(n, l, w, [(mx(x), y) for x, y in pts]) for n, l, w, pts in tracks if l == 2]
bo = []
for o in objs:
    if o.tag == 'trk' or 2 not in o.layers:
        continue
    if o.kind == 'cap':
        x1, y1, x2, y2, r = o.g
        bo.append(Obj(o.net, o.layers, 'cap', (mx(x1), y1, mx(x2), y2, r), o.tag, o.th))
    else:
        x0, y0, x1, y1 = o.g
        bo.append(Obj(o.net, o.layers, 'rect', (mx(x1), y0, mx(x0), y1), o.tag, o.th))
bv = [(n, mx(x), y) for n, x, y in vias]
render(bo, bt, bv, [('line', [(mx(x), y) for x, y in pl]) for w, pl in silk[4]],
       os.path.join(OUT, 'preview_v5box_bottom.png'), keepouts=False)
ok = not viol and not split and not single and not problems
print('RESULT:', 'PASS' if ok else 'FAIL')
