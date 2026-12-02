"""Fly Controller v5 SMD board model: parses the v4 EasyEDA PCB, applies the v5 SMD
part list / netlist and exposes copper objects for the router."""
import json, hashlib, math

U = 0.254                      # mm per EasyEDA unit (10 mil)
OX, OY = 4047.6, 3043.0        # mm origin = v4 BBox corner
HV = {'VIN', 'DIV_M'}
C_STD, C_HV = 0.20, 0.65       # clearances (mm)

def mm(v, o): return (float(v) - o) * U
def ux(x): return round(x / U + OX, 4)
def uy(y): return round(y / U + OY, 4)
def ul(v): return round(v / U, 4)

def clearance(a, b):
    return C_STD if ((a in HV) == (b in HV)) else C_HV

_idc = [60000]
def gid():
    _idc[0] += 3
    return 'gge%d' % _idc[0]

def libid(des):
    return 'gge' + hashlib.md5(('flyv5' + des).encode()).hexdigest()[:16]

# ---------------------------------------------------------------- font
GLYPH = {
 'A': [[(0,0),(2,6),(4,0)],[(0.8,2.4),(3.2,2.4)]],
 'B': [[(0,0),(0,6),(3,6),(4,5),(4,4),(3,3),(0,3)],[(3,3),(4,2),(4,1),(3,0),(0,0)]],
 'C': [[(4,5),(3,6),(1,6),(0,5),(0,1),(1,0),(3,0),(4,1)]],
 'D': [[(0,0),(0,6),(2.5,6),(4,4.5),(4,1.5),(2.5,0),(0,0)]],
 'E': [[(4,6),(0,6),(0,0),(4,0)],[(0,3),(3,3)]],
 'F': [[(4,6),(0,6),(0,0)],[(0,3),(3,3)]],
 'G': [[(4,5),(3,6),(1,6),(0,5),(0,1),(1,0),(3,0),(4,1),(4,3),(2.2,3)]],
 'H': [[(0,0),(0,6)],[(4,0),(4,6)],[(0,3),(4,3)]],
 'I': [[(2,0),(2,6)],[(1,0),(3,0)],[(1,6),(3,6)]],
 'J': [[(4,6),(4,1),(3,0),(1,0),(0,1)]],
 'K': [[(0,0),(0,6)],[(4,6),(0,2.5)],[(1.4,3.7),(4,0)]],
 'L': [[(0,6),(0,0),(4,0)]],
 'M': [[(0,0),(0,6),(2,3),(4,6),(4,0)]],
 'N': [[(0,0),(0,6),(4,0),(4,6)]],
 'O': [[(1,0),(0,1),(0,5),(1,6),(3,6),(4,5),(4,1),(3,0),(1,0)]],
 'P': [[(0,0),(0,6),(3,6),(4,5),(4,4),(3,3),(0,3)]],
 'Q': [[(1,0),(0,1),(0,5),(1,6),(3,6),(4,5),(4,1),(3,0),(1,0)],[(2.5,1.5),(4,0)]],
 'R': [[(0,0),(0,6),(3,6),(4,5),(4,4),(3,3),(0,3)],[(2,3),(4,0)]],
 'S': [[(4,5),(3,6),(1,6),(0,5),(0,4),(1,3),(3,3),(4,2),(4,1),(3,0),(1,0),(0,1)]],
 'T': [[(0,6),(4,6)],[(2,6),(2,0)]],
 'U': [[(0,6),(0,1),(1,0),(3,0),(4,1),(4,6)]],
 'V': [[(0,6),(2,0),(4,6)]],
 'W': [[(0,6),(1,0),(2,4),(3,0),(4,6)]],
 'X': [[(0,0),(4,6)],[(0,6),(4,0)]],
 'Y': [[(0,6),(2,3),(4,6)],[(2,3),(2,0)]],
 'Z': [[(0,6),(4,6),(0,0),(4,0)]],
 '0': [[(1,0),(0,1),(0,5),(1,6),(3,6),(4,5),(4,1),(3,0),(1,0)]],
 '1': [[(1,4.8),(2,6),(2,0)],[(1,0),(3,0)]],
 '2': [[(0,5),(1,6),(3,6),(4,5),(4,4),(0,0),(4,0)]],
 '3': [[(0,5),(1,6),(3,6),(4,5),(4,4),(3,3),(1.5,3)],[(3,3),(4,2),(4,1),(3,0),(1,0),(0,1)]],
 '4': [[(3,0),(3,6),(0,2),(4,2)]],
 '5': [[(4,6),(0,6),(0,3.4),(3,3.4),(4,2.5),(4,1),(3,0),(1,0),(0,1)]],
 '6': [[(4,5),(3,6),(1,6),(0,5),(0,1),(1,0),(3,0),(4,1),(4,2.4),(3,3.4),(0,3.4)]],
 '7': [[(0,6),(4,6),(1.5,0)]],
 '8': [[(1,3),(0,4),(0,5),(1,6),(3,6),(4,5),(4,4),(3,3),(1,3),(0,2),(0,1),(1,0),(3,0),(4,1),(4,2),(3,3)]],
 '9': [[(0,1),(1,0),(3,0),(4,1),(4,5),(3,6),(1,6),(0,5),(0,3.6),(1,2.6),(4,2.6)]],
 '+': [[(0.5,3),(3.5,3)],[(2,1.5),(2,4.5)]],
 '-': [[(0.5,3),(3.5,3)]],
 '.': [[(1.8,0),(2.2,0),(2.2,0.4),(1.8,0.4),(1.8,0)]],
 '/': [[(0,0),(4,6)]],
 ' ': [],
}
ADV = 5.4

def text_width(s, h): return (len(s) * ADV - 1.4) * h / 6.0

def text_strokes(s, x, y, h, rot=0):
    """Polylines (mm) for text with baseline-left anchor (x,y), height h."""
    k = h / 6.0
    out = []
    for n, ch in enumerate(s.upper()):
        for pl in GLYPH.get(ch, []):
            pts = []
            for (a, b) in pl:
                u, v = (n * ADV + a) * k, b * k
                pts.append((x + u, y - v) if rot == 0 else (x - v, y - u))
            out.append(pts)
    return out

SILK_LINES = []
def text_shape(kind, s, x, y, h, rot=0, layer=3, show=True, stroke=0.15):
    if show and layer == 3:
        SILK_LINES.extend(text_strokes(s, x, y, h, rot))
    path = ' '.join('M ' + ' L '.join('%s %s' % (ux(px), uy(py)) for px, py in pl)
                    for pl in text_strokes(s, x, y, h, rot))
    disp = '' if show else 'none'
    tail = '~pinpart' if kind == 'L' else '~'
    return 'TEXT~%s~%s~%s~%s~%d~0~%d~~%s~%s~%s~%s~%s~~0%s' % (
        kind, ux(x), uy(y), ul(stroke), rot, layer, ul(h / 0.953), s, path, disp, gid(), tail)

# ---------------------------------------------------------------- v5 SMD parts
from parts_smd import NEW_PARTS, REMOVED, RENET
DROP_TEXTS = {'100K', '10K', '1K', '120R', '2M2'}

def _pad_str(num, x, y, net, w, h, kind, hole=0.0):
    if kind == 'thr':
        return 'PAD~ELLIPSE~%s~%s~%s~%s~11~%s~%s~%s~~0~%s~0~~Y~0~0~0.2~%s,%s' % (
            ux(x), uy(y), ul(w), ul(h), net, num, ul(hole / 2), gid(), ux(x), uy(y))
    layer = '1' if kind == 'smd' else '11'
    hr = '0' if kind == 'smd' else ul(hole / 2)
    pts = '%s %s %s %s %s %s %s %s' % (ux(x - w / 2), uy(y - h / 2), ux(x + w / 2), uy(y - h / 2),
                                       ux(x + w / 2), uy(y + h / 2), ux(x - w / 2), uy(y + h / 2))
    return 'PAD~RECT~%s~%s~%s~%s~%s~%s~%s~%s~%s~0~%s~0~~Y~0~0~0.2~%s,%s' % (
        ux(x), uy(y), ul(w), ul(h), layer, net, num, hr, pts, gid(), ux(x), uy(y))

def _silk(pts, w=0.15):
    SILK_LINES.append(pts)
    return 'TRACK~%s~3~~%s~%s~0' % (ul(w), ' '.join('%s %s' % (ux(px), uy(py)) for px, py in pts), gid())

def new_lib(p):
    cx, cy = p['x'], p['y']
    attrs = 'package`%s`nameAlias`Value`Value`%s`spicePre`%s`Contributor`flycontroller-v5-smd`' % (p['pkg'], p['val'], p['pre'])
    if p.get('lcsc'):
        attrs += 'Supplier`LCSC`Supplier Part`%s`Manufacturer Part`%s`' % (p['lcsc'], p['mpn'])
    uuid = hashlib.md5(p['pkg'].encode()).hexdigest()
    parts = ['LIB~%s~%s~%s~0~~%s~1~%s~1764700000~0~~yes~~' % (ux(cx), uy(cy), attrs, libid(p['des']), uuid)]
    des, h = p['des'], 0.75
    w = text_width(des, h)
    pk = p['pkg']
    if pk in ('R0805', 'C0805') and p['rot'] == 90:
        side = p.get('label', 'right')
        if side == 'left':
            tx, ty, rot = cx - 0.75, cy + w / 2, 90
        elif side == 'below':
            tx, ty, rot = cx - w / 2, cy + 2.25, 0
        else:
            tx, ty, rot = cx + 1.55, cy + w / 2, 90      # vertical text right of the part
    elif pk in ('R0805', 'C0805'):
        tx, ty, rot = cx - w / 2, cy - 0.95, 0
    elif pk == 'SOT-23':
        tx, ty, rot = cx + 0.9 - w / 2, cy - 1.0, 0      # above pin 3
        parts.append(_silk([(cx - 0.5, cy - 1.45), (cx + 0.5, cy - 1.45)]))
        parts.append(_silk([(cx - 0.5, cy + 1.45), (cx + 0.5, cy + 1.45)]))
    elif pk == 'SOD-123':
        tx, ty, rot = cx - w / 2, cy - 0.9, 0
        bx = cx - 0.9                                    # cathode bar
        parts.append(_silk([(bx, cy - 0.7), (bx, cy + 0.7)], 0.25))
    else:                                                # radial electrolytic
        tx, ty, rot = cx - w / 2, cy - p['dia'] / 2 - 0.3, 0
        r = p['dia'] / 2
        parts.append('CIRCLE~%s~%s~%s~0.5906~3~%s~0~~' % (ux(cx), uy(cy), ul(r), gid()))
        import math as _m
        SILK_LINES.append([(cx + r * _m.cos(t / 24 * 2 * _m.pi), cy + r * _m.sin(t / 24 * 2 * _m.pi)) for t in range(25)])
        px = p['pads'][0][1]
        parts.append(text_shape('L', '+', px - 0.6, cy - 1.3, 0.9, 0))
    parts.append(text_shape('N', p['val'], cx, cy, 0.9, 0, show=False))
    parts.append(text_shape('P', des, tx, ty, h, rot))
    for (num, x, y, net, pw, ph, kind) in p['pads']:
        parts.append(_pad_str(num, x, y, net, pw, ph, kind, p.get('hole', 0.0)))
    return '#@$'.join(parts)

def part_pad_objs(p):
    out = []
    for (num, x, y, net, pw, ph, kind) in p['pads']:
        if not net: net = 'NC_%s_%s' % (p['des'], num)
        tag = '%s.%s' % (p['des'], num)
        if kind == 'smd':
            out.append(Obj(net, (1,), 'rect', (x - pw / 2, y - ph / 2, x + pw / 2, y + ph / 2), tag, False))
        elif kind == 'ths':
            out.append(Obj(net, (1, 2), 'rect', (x - pw / 2, y - ph / 2, x + pw / 2, y + ph / 2), tag, True))
        else:
            out.append(Obj(net, (1, 2), 'cap', (x, y, x, y, pw / 2), tag, True))
    return out

# ---------------------------------------------------------------- copper objects
class Obj:
    """Copper primitive: capsule (segment + radius) or axis-aligned rect."""
    __slots__ = ('net', 'layers', 'kind', 'g', 'tag', 'th')
    def __init__(self, net, layers, kind, g, tag='', th=False):
        self.net, self.layers, self.kind, self.g, self.tag, self.th = net, layers, kind, g, tag, th
    def bbox(self):
        if self.kind == 'cap':
            x1, y1, x2, y2, r = self.g
            return min(x1, x2) - r, min(y1, y2) - r, max(x1, x2) + r, max(y1, y2) + r
        return self.g
    def center(self):
        b = self.bbox(); return (b[0] + b[2]) / 2, (b[1] + b[3]) / 2

def pad_obj(seg, des, nc):
    f = seg.split('~')
    shape, x, y, w, h, layer, net, num = f[1], mm(f[2], OX), mm(f[3], OY), float(f[4]) * U, float(f[5]) * U, f[6], f[7], f[8]
    layers = (1, 2) if layer == '11' else (int(layer),)
    th = layer == '11'
    if not net:
        nc[0] += 1; net = 'NC_%s_%s' % (des, num)
    tag = '%s.%s' % (des, num)
    if shape == 'ELLIPSE':
        return Obj(net, layers, 'cap', (x, y, x, y, min(w, h) / 2), tag, th)
    pts = [float(v) for v in f[10].split()]
    xs = [mm(v, OX) for v in pts[0::2]]; ys = [mm(v, OY) for v in pts[1::2]]
    if shape == 'RECT':
        return Obj(net, layers, 'rect', (min(xs), min(ys), max(xs), max(ys)), tag, th)
    if shape == 'OVAL':
        return Obj(net, layers, 'cap', (xs[0], ys[0], xs[1], ys[1], min(w, h) / 2), tag, th)
    raise ValueError(shape)

def load(path):
    pcb = json.load(open(path))
    keep, pads, nc = [], [], [0]
    for s in pcb['shape']:
        t = s.split('~', 1)[0]
        if t in ('TRACK', 'VIA'):
            if t == 'TRACK' and s.split('~')[2] == '10':
                keep.append(s)            # board outline
            continue
        if t == 'TEXT':
            f = s.split('~')
            if f[10] in DROP_TEXTS:
                continue
            if f[10].startswith('FLY CONTROLLER'):
                s = text_shape('L', 'FLY CONTROLLER V5', mm(f[2], OX), mm(f[3], OY), float(f[9]) * U * 0.953, 90, stroke=0.2)
            keep.append(s); continue
        if t != 'LIB':
            keep.append(s); continue
        parts = s.split('#@$')
        des = [p.split('~')[10] for p in parts if p.startswith('TEXT~P')][0]
        if des in REMOVED:
            continue
        if des == 'ADS1':                 # R1/R2 now sit where the v4 designator was
            parts = [text_shape('P', 'ADS1', 11.3, 26.1, 0.75, 0) if q.startswith('TEXT~P') else q for q in parts]
        for i, p in enumerate(parts):
            if p.startswith('PAD~'):
                f = p.split('~')
                if des in RENET and f[8] in RENET[des]:
                    f[7] = RENET[des][f[8]]; parts[i] = p = '~'.join(f)
                pads.append(pad_obj(p, des, nc))
        keep.append('#@$'.join(parts))
    libs = []
    for p in NEW_PARTS:
        libs.append(new_lib(p))
        pads.extend(part_pad_objs(p))
    return pcb, keep, libs, pads
