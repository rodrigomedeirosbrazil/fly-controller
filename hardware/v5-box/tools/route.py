"""Grid maze router + independent DRC/connectivity check + PNG render for the v5-box board
(adapted from hardware/v5-smd/tools/route.py: board size, keepouts and nets come from layout.py)."""
import sys, os, math, heapq, json, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from geom import *
import layout

G = 0.127
MARGIN = 0.09
XMIN, XMAX, YMIN, YMAX = 0.0, W, 0.0, H
EDGE = 0.35
NX = int(round((W + 0.4) / G)) + 1
NY = int(round((H + 0.4) / G)) + 1
NXY = NX * NY
XS = np.arange(NX) * G
YS = np.arange(NY) * G
REACH = 1.9
VR, VHOLE = 0.4, 0.4
WIDTH = {'VIN': 0.6, '12V': 0.5, '3.3V': 0.5, 'GND': 0.5, 'BUZ_N': 0.4}
WMIN = 0.254
ORDER = ['VIN', 'DIV_M', 'GPIO20', 'GPIO21', 'ADC3', 'ADC2', 'GPIO0', 'GPIO1', 'CANH', 'CANL',
         'GPIO2', 'GPIO3', 'GPIO5', 'PWM_OUT', 'GPIO7', 'GPIO6', 'Q1_B', 'BUZ_N',
         '12V', '3.3V', 'GND']
_a = layout.ANTENNA_KEEPOUT
ANT = (_a[0] - 2.0, _a[1] - 2.0, _a[2] + 0.5, _a[3])   # around the antenna strip: expensive for tracks
VIA_KEEPOUT = layout.VIA_KEEPOUT

def keepout_masks(net, hw, pads):
    """(2, NY, NX) bool: cells a track centre of half-width hw may not use: the antenna strip, both layers."""
    b = np.zeros((2, NY, NX), bool)
    a = layout.ANTENNA_KEEPOUT
    m = rect_mask((a[0] - hw, a[1] - hw, a[2] + hw, a[3] + hw))
    b[0] |= m; b[1] |= m
    return b

def obj_dist(o, X, Y):
    if o.kind == 'cap':
        x1, y1, x2, y2, r = o.g
        dx, dy = x2 - x1, y2 - y1
        L = dx * dx + dy * dy
        if L == 0:
            return np.hypot(X - x1, Y - y1) - r
        t = np.clip(((X - x1) * dx + (Y - y1) * dy) / L, 0, 1)
        return np.hypot(X - x1 - t * dx, Y - y1 - t * dy) - r
    x0, y0, x1, y1 = o.g
    ddx = np.maximum(np.maximum(x0 - X, X - x1), 0)
    ddy = np.maximum(np.maximum(y0 - Y, Y - y1), 0)
    inside = -np.minimum(np.minimum(X - x0, x1 - X), np.minimum(Y - y0, y1 - Y))
    out = np.hypot(ddx, ddy)
    return np.where(out > 0, out, inside)

class Field:
    def __init__(self):
        self.d = {}
    def window(self, o, reach=REACH):
        b = o.bbox()
        i0 = max(0, int((b[0] - reach) / G)); i1 = min(NX, int((b[2] + reach) / G) + 2)
        j0 = max(0, int((b[1] - reach) / G)); j1 = min(NY, int((b[3] + reach) / G) + 2)
        return i0, i1, j0, j1
    def add(self, o):
        a = self.d.get(o.net)
        if a is None:
            a = self.d[o.net] = np.full((2, NY, NX), 9.0, np.float32)
        i0, i1, j0, j1 = self.window(o)
        X, Y = np.meshgrid(XS[i0:i1], YS[j0:j1])
        d = obj_dist(o, X, Y).astype(np.float32)
        for l in o.layers:
            a[l - 1, j0:j1, i0:i1] = np.minimum(a[l - 1, j0:j1, i0:i1], d)

def edge_mask(hw):
    m = np.ones((NY, NX), bool)
    X, Y = np.meshgrid(XS, YS)
    ok = (X >= XMIN + EDGE + hw) & (X <= XMAX - EDGE - hw) & (Y >= YMIN + EDGE + hw) & (Y <= YMAX - EDGE - hw)
    return ~ok

def rect_mask(r):
    X, Y = np.meshgrid(XS, YS)
    return (X >= r[0]) & (X <= r[2]) & (Y >= r[1]) & (Y <= r[3])

def blocked_mask(field, net, hw):
    b = np.zeros((2, NY, NX), bool)
    for M, a in field.d.items():
        if M != net:
            b |= a < (hw + clearance(net, M) + MARGIN)
    b |= edge_mask(hw)[None]
    return b

def via_mask(field, net):
    bad = np.zeros((NY, NX), bool)
    for M, a in field.d.items():
        if M != net:
            lim = VR + clearance(net, M) + MARGIN
            bad |= (a[0] < lim) | (a[1] < lim)
    bad |= edge_mask(VR)
    for r in VIA_KEEPOUT:
        bad |= rect_mask(r)
    return ~bad

MOVES = [(1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (1, -1), (-1, 1), (-1, -1)]
MOFF = [dj * NX + di for di, dj in MOVES]
MCOST = [1.0, 1.0, 1.0, 1.0, 1.4142, 1.4142, 1.4142, 1.4142]
TURN, VIACOST, SWCOST = 1.2, 28.0, 0.5

def dijkstra(src, tgt, blk, viaok, freesw, cmul):
    dist, prev, pdir, heap = {}, {}, {}, []
    for s in src:
        dist[s] = 0.0; pdir[s] = -1
        heap.append((0.0, s))
    heapq.heapify(heap)
    push, pop = heapq.heappush, heapq.heappop
    while heap:
        c, u = pop(heap)
        if c > dist[u]:
            continue
        if u in tgt:
            path = [u]
            while u in prev:
                u = prev[u]; path.append(u)
            return path
        pd = pdir[u]
        r = u % NXY
        for k in range(8):
            v = u + MOFF[k]
            if blk[v]:
                continue
            nc = c + MCOST[k] * cmul[r + MOFF[k]] + (TURN if (pd != k and pd >= 0) else 0.0)
            if nc < dist.get(v, 1e18):
                dist[v] = nc; prev[v] = u; pdir[v] = k
                push(heap, (nc, v))
        v = u + NXY if u < NXY else u - NXY
        if not blk[v]:
            if r in freesw:
                nc = c + SWCOST
            elif viaok[r]:
                nc = c + VIACOST
            else:
                continue
            if nc < dist.get(v, 1e18):
                dist[v] = nc; prev[v] = u; pdir[v] = -2
                push(heap, (nc, v))
    return None

def cells_of(o, shrink):
    i0 = max(0, int(o.bbox()[0] / G)); i1 = min(NX, int(o.bbox()[2] / G) + 2)
    j0 = max(0, int(o.bbox()[1] / G)); j1 = min(NY, int(o.bbox()[3] / G) + 2)
    X, Y = np.meshgrid(XS[i0:i1], YS[j0:j1])
    d = obj_dist(o, X, Y)
    jj, ii = np.nonzero(d <= -shrink)
    if len(jj) == 0:
        j, i = np.unravel_index(np.argmin(d), d.shape)
        jj, ii = np.array([j]), np.array([i])
    return {int((j + j0) * NX + (i + i0)) for j, i in zip(jj, ii)}

class Router:
    def __init__(self, pads, stubs):
        self.field = Field()
        self.objs = list(pads)
        self.tracks = []      # (net, layer, width, [(x,y),...])
        self.vias = []        # (net, x, y)
        self.fail = []
        for o in pads:
            self.field.add(o)
        self.terms = {}
        stubbed = {s['tag'] for s in stubs}
        for o in pads:
            if o.net.startswith('NC_') or o.tag in stubbed:
                continue
            shrink = 0.3 if o.th else 0.12
            self.terms.setdefault(o.net, []).append(dict(tag=o.tag, cells=cells_of(o, shrink), layers=o.layers, th=o.th,
                                                         c=o.center(), narrow=False, anchor=None))
        for s in stubs:
            pts = s['pts']
            for a, b in zip(pts, pts[1:]):
                so = Obj(s['net'], (1,), 'cap', (a[0], a[1], b[0], b[1], WMIN / 2), s['tag'] + '.stub')
                self.objs.append(so); self.field.add(so)
            self.tracks.append((s['net'], 1, WMIN, pts))
            ex, ey = pts[-1]
            c = int(round(ey / G)) * NX + int(round(ex / G))
            self.terms.setdefault(s['net'], []).append(dict(tag=s['tag'], cells={c}, layers=(1,), th=False, c=(ex, ey),
                                                            narrow=True, anchor=(ex, ey)))
        self.cmul = np.ones((NY, NX), np.float32)
        self.cmul[rect_mask(ANT)] = 5.0
        self.cmul = self.cmul.ravel().tolist()

    def route_net(self, net, log=print):
        terms = self.terms.get(net, [])
        if len(terms) < 2:
            return
        w = WIDTH.get(net, WMIN)
        masks = {}
        def get_mask(hw):
            if hw not in masks:
                masks[hw] = blocked_mask(self.field, net, hw).ravel().tobytes()
            return masks[hw]
        viaok = via_mask(self.field, net).ravel().tolist()
        freesw = set()
        for t in terms:
            if t['th']:
                freesw |= t['cells']
        def tcells(t):
            out = set()
            for l in t['layers']:
                out |= {c + (l - 1) * NXY for c in t['cells']}
            return out
        # start from a through-hole, non-narrow terminal when possible
        terms = sorted(terms, key=lambda t: (t['narrow'], not t['th']))
        tree = set(tcells(terms[0]))
        done = [terms[0]]
        todo = terms[1:]
        while todo:
            todo.sort(key=lambda t: min(math.hypot(t['c'][0] - d['c'][0], t['c'][1] - d['c'][1]) for d in done))
            t = todo.pop(0)
            path = None
            for ww in ([WMIN] if (t['narrow'] or w == WMIN) else [w, WMIN]):
                blk = get_mask(ww / 2)
                src = [c for c in tcells(t)]
                tgt = {c for c in tree if not blk[c]}
                if not tgt:
                    continue
                path = dijkstra(src, tgt, blk, viaok, freesw, self.cmul)
                if path:
                    break
            if not path:
                self.fail.append((net, t['tag'])); log('   FAIL', net, t['tag'])
                done.append(t); tree |= tcells(t)      # keep going; reported at the end
                continue
            path.reverse()                             # terminal -> tree
            self.commit(net, ww, path, t, freesw)
            tree |= set(path) | tcells(t)
            for c in path:
                if (c % NXY) in freesw:
                    tree.add(c % NXY); tree.add(c % NXY + NXY)
            done.append(t)

    def commit(self, net, w, path, term, freesw):
        runs, cur = [], [path[0]]
        for a, b in zip(path, path[1:]):
            if (a < NXY) != (b < NXY):
                runs.append(cur); cur = [b]
                r = a % NXY
                if r not in freesw:
                    x, y = (r % NX) * G, (r // NX) * G
                    self.vias.append((net, x, y))
                    vo = Obj(net, (1, 2), 'cap', (x, y, x, y, VR), 'via', True)
                    self.objs.append(vo); self.field.add(vo)
                    freesw.add(r)
            else:
                cur.append(b)
        runs.append(cur)
        first = True
        for run in runs:
            layer = 1 if run[0] < NXY else 2
            pts = [((c % NXY % NX) * G, (c % NXY // NX) * G) for c in run]
            if first and term['anchor'] and math.hypot(pts[0][0] - term['anchor'][0], pts[0][1] - term['anchor'][1]) > 1e-6:
                pts.insert(0, term['anchor'])
            first = False
            if len(pts) < 2:
                continue
            simp = [pts[0]]
            for p, q in zip(pts[1:], pts[2:] + [None]):
                if q is None:
                    simp.append(p); break
                ax, ay = p[0] - simp[-1][0], p[1] - simp[-1][1]
                bx, by = q[0] - p[0], q[1] - p[1]
                if abs(ax * by - ay * bx) > 1e-9 or (ax * bx + ay * by) < 0:
                    simp.append(p)
            self.tracks.append((net, layer, w, simp))
            for a, b in zip(simp, simp[1:]):
                so = Obj(net, (layer,), 'cap', (a[0], a[1], b[0], b[1], w / 2), 'trk')
                self.objs.append(so); self.field.add(so)

# ---------------------------------------------------------------- exact checks
def seg_pt(px, py, x1, y1, x2, y2):
    dx, dy = x2 - x1, y2 - y1
    L = dx * dx + dy * dy
    t = 0 if L == 0 else max(0, min(1, ((px - x1) * dx + (py - y1) * dy) / L))
    return math.hypot(px - x1 - t * dx, py - y1 - t * dy)

def rect_pt(px, py, r):
    return math.hypot(max(r[0] - px, px - r[2], 0), max(r[1] - py, py - r[3], 0))

def samples(o, step=0.02):
    x1, y1, x2, y2, r = o.g
    n = max(1, int(math.hypot(x2 - x1, y2 - y1) / step))
    return [(x1 + (x2 - x1) * i / n, y1 + (y2 - y1) * i / n) for i in range(n + 1)]

def gap(a, b):
    """Copper-to-copper distance (negative = overlap)."""
    if a.kind == 'rect' and b.kind == 'rect':
        return math.hypot(max(a.g[0] - b.g[2], b.g[0] - a.g[2], 0), max(a.g[1] - b.g[3], b.g[1] - a.g[3], 0))
    if a.kind == 'rect':
        a, b = b, a
    if b.kind == 'rect':
        return min(rect_pt(x, y, b.g) for x, y in samples(a)) - a.g[4]
    return min(seg_pt(x, y, *b.g[:4]) for x, y in samples(a)) - a.g[4] - b.g[4]

def near(a, b, lim):
    A, B = a.bbox(), b.bbox()
    return not (A[0] - lim > B[2] or B[0] - lim > A[2] or A[1] - lim > B[3] or B[1] - lim > A[3])

def check(objs, log=print):
    viol, worst = [], {}
    n = len(objs)
    parent = list(range(n))
    def find(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]; i = parent[i]
        return i
    for i in range(n):
        a = objs[i]
        for j in range(i + 1, n):
            b = objs[j]
            if not (set(a.layers) & set(b.layers)) or not near(a, b, 0.9):
                continue
            g = gap(a, b)
            if a.net == b.net:
                if g < -0.01:
                    parent[find(i)] = find(j)
                continue
            c = clearance(a.net, b.net)
            key = 'HV' if c == C_HV else 'STD'
            if g < worst.get(key, (9,))[0]:
                worst[key] = (round(g, 3), a.net, a.tag, b.net, b.tag)
            if g < c - 0.005 and not (a.tag != 'trk' and b.tag != 'trk' and a.tag != 'via' and b.tag != 'via'
                                      and not a.tag.endswith('.stub') and not b.tag.endswith('.stub')):
                viol.append((round(g, 3), a.net, a.tag, b.net, b.tag, tuple(round(v, 2) for v in a.center())))
    comps = {}
    for i, o in enumerate(objs):
        if not o.net.startswith('NC_'):
            comps.setdefault(o.net, set()).add(find(i))
    split = {net: len(c) for net, c in comps.items() if len(c) > 1}
    log('worst gaps:', worst)
    log('clearance violations:', len(viol))
    for v in sorted(viol)[:30]:
        log('   ', v)
    log('nets split in several pieces:', split)
    return viol, split

# ---------------------------------------------------------------- render
def render(objs, tracks, vias, silk, path, scale=16, keepouts=True):
    """silk: [(kind, data)] with kind rect / line / label (top silk, yellow) or bline (bottom silk, cyan)."""
    from PIL import Image, ImageDraw
    PW, PH = int((W + 1.0) * scale), int((H + 1.0) * scale)
    base = Image.new('RGBA', (PW, PH), (16, 24, 16, 255))
    def P(x, y): return ((x + 0.5) * scale, (y + 0.5) * scale)
    if keepouts:
        d0 = ImageDraw.Draw(base)
        a = layout.ANTENNA_KEEPOUT
        d0.rectangle([P(a[0], a[1]), P(a[2], a[3])], fill=(60, 40, 70, 255))
    for layer, col in ((2, (60, 110, 255, 170)), (1, (230, 60, 60, 190))):
        im = Image.new('RGBA', (PW, PH), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
        for net, l, w, pts in tracks:
            if l != layer: continue
            c = (255, 160, 0, 220) if net in HV else col
            d.line([P(*p) for p in pts], fill=c, width=max(1, int(w * scale)), joint='curve')
            for p in pts:
                r = w * scale / 2; q = P(*p); d.ellipse([q[0] - r, q[1] - r, q[0] + r, q[1] + r], fill=c)
        base = Image.alpha_composite(base, im)
    d = ImageDraw.Draw(base)
    d.rectangle([P(XMIN, YMIN), P(XMAX, YMAX)], outline=(255, 0, 255, 255))
    for o in objs:
        if o.tag in ('trk', 'via') or o.tag.endswith('.stub'): continue
        col = (210, 210, 210, 255) if o.th else (200, 170, 60, 255)
        if o.net in HV: col = (255, 200, 60, 255)
        if o.kind == 'rect':
            d.rectangle([P(o.g[0], o.g[1]), P(o.g[2], o.g[3])], fill=col)
        else:
            x1, y1, x2, y2, r = o.g
            d.line([P(x1, y1), P(x2, y2)], fill=col, width=int(2 * r * scale))
            for x, y in ((x1, y1), (x2, y2)):
                d.ellipse([P(x - r, y - r), P(x + r, y + r)], fill=col)
    for net, x, y in vias:
        d.ellipse([P(x - VR, y - VR), P(x + VR, y + VR)], fill=(80, 230, 80, 255))
        d.ellipse([P(x - 0.2, y - 0.2), P(x + 0.2, y + 0.2)], fill=(0, 0, 0, 255))
    for kind, data in silk:
        if kind == 'rect':
            d.rectangle([P(data[0], data[1]), P(data[2], data[3])], outline=(255, 255, 120, 255))
        elif kind == 'line':
            d.line([P(*p) for p in data], fill=(255, 255, 120, 255), width=1)
        elif kind == 'bline':
            d.line([P(*p) for p in data], fill=(90, 220, 255, 255), width=1)
        elif kind == 'label':
            d.text(P(data[0], data[1]), data[2], fill=(255, 255, 255, 255))
    base.convert('RGB').save(path)
