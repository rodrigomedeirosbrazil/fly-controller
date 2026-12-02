"""Re-reads the written PCB file from scratch and re-runs clearance + connectivity checks on it."""
import sys, os, json, math, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import board, route
from board import Obj, mm, OX, OY, U, ux, uy, ul
from route import check, render, XMIN, XMAX, YMIN, YMAX

PCB, OUT = sys.argv[1], sys.argv[2]
pcb = json.load(open(PCB))
objs, tracks, vias, nc, silk = [], [], [], [0], []
widths = collections.Counter(); minw = 9
for s in pcb['shape']:
    assert '\n' not in s
    f = s.split('~')
    if f[0] == 'TRACK' and f[2] in ('1', '2'):
        p = [float(v) for v in f[4].split()]
        pts = [(mm(a, OX), mm(b, OY)) for a, b in zip(p[0::2], p[1::2])]
        w = float(f[1]) * U; widths[(f[3] in board.HV, round(w, 3))] += 1; minw = min(minw, float(f[1]))
        tracks.append((f[3], int(f[2]), w, pts))
        for a, b in zip(pts, pts[1:]):
            objs.append(Obj(f[3], (int(f[2]),), 'cap', (a[0], a[1], b[0], b[1], w / 2), 'trk'))
            for x, y in (a, b):
                assert XMIN + 0.3 <= x - w / 2 and x + w / 2 <= XMAX - 0.3 and YMIN + 0.3 <= y - w / 2 and y + w / 2 <= YMAX - 0.3, ('track near edge', f[3], x, y)
    elif f[0] == 'VIA':
        x, y, r = mm(f[1], OX), mm(f[2], OY), float(f[3]) * U / 2
        vias.append((f[4], x, y)); objs.append(Obj(f[4], (1, 2), 'cap', (x, y, x, y, r), 'via', True))
    elif f[0] == 'LIB':
        ps = s.split('#@$'); des = [p.split('~')[10] for p in ps if p.startswith('TEXT~P')][0]
        for p in ps:
            if p.startswith('PAD~'): objs.append(board.pad_obj(p, des, nc))
            if p.startswith('TEXT~P') or p.startswith('TEXT~L'):
                g = p.split('~')
                if g[7] == '3' and g[12] != 'none':
                    for sub in g[11].replace('L', ' ').split('M'):
                        v = [float(t) for t in sub.split()] if all(c in '0123456789.- ' for c in sub) else []
                        if len(v) >= 4: silk.append(('line', [(mm(a, OX), mm(b, OY)) for a, b in zip(v[0::2], v[1::2])]))
    elif f[0] == 'RECT':
        x, y = mm(f[1], OX), mm(f[2], OY); silk.append(('rect', (x, y, x + float(f[3]) * U, y + float(f[4]) * U)))
print('file:', os.path.basename(PCB), 'pads', sum(1 for o in objs if o.tag not in ('trk', 'via')), 'track pieces', len(tracks), 'vias', len(vias))
print('track widths (is_HV, mm): count', dict(widths), ' min width in file units:', minw)
viol, split = check(objs)
pins = collections.Counter(o.net for o in objs if o.tag not in ('trk', 'via') and not o.net.startswith('NC_'))
print('nets:', len(pins), ' single-pin nets:', [n for n, c in pins.items() if c < 2])
length = collections.defaultdict(float)
for net, l, w, pts in tracks:
    length[net] += sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(pts, pts[1:]))
print('HV track length mm:', {n: round(length[n], 1) for n in board.HV})
render(objs, tracks, vias, silk, os.path.join(OUT, 'preview_v5smd.png'))
print('RESULT:', 'PASS' if not viol and not split else 'FAIL')
# ground-pour variant: same file plus one GND copper area per layer (antenna notch left empty)
poly = [(0.35, 1.85), (50.55, 1.85), (50.55, 58.8), (0.35, 58.8), (0.35, 26.0), (20.6, 26.0), (20.6, 20.0), (0.35, 20.0)]
path = 'M ' + ' L '.join('%s %s' % (ux(x), uy(y)) for x, y in poly) + ' Z'
areas = ['COPPERAREA~1~%d~GND~%s~%s~solid~gge9%d0001~spoke~none~[]~0' % (layer, path, ul(0.65), layer) for layer in (1, 2)]
pour = dict(pcb); pour['shape'] = areas + pcb['shape']
json.dump(pour, open(os.path.join(OUT, 'pcb_v5smd_gnd_pour.json'), 'w'), ensure_ascii=False, indent=1)
