"""Shared geometry for the v5-box board: board size, EasyEDA unit conversion, stroke font,
EasyEDA shape strings and the copper primitive used by the router and the checks.

Frame: mm, origin at the board's top-left corner, x to the right, y down.
"""
import hashlib

W, H = 81.0, 55.0             # board outline (mm)
U = 0.254                     # mm per EasyEDA unit (10 mil)
OX, OY = 4047.56, 3048.79     # EasyEDA units of the board's top-left corner
HV = {'VIN', 'DIV_M'}         # battery-voltage nets
C_STD, C_HV = 0.20, 0.65      # copper clearances (mm): normal, battery net to anything else


def ux(x): return round(x / U + OX, 4)
def uy(y): return round(y / U + OY, 4)
def ul(v): return round(v / U, 4)
def mm_x(v): return (float(v) - OX) * U
def mm_y(v): return (float(v) - OY) * U


def clearance(a, b):
    return C_STD if ((a in HV) == (b in HV)) else C_HV


_idc = [70000]
def gid():
    _idc[0] += 3
    return 'gge%d' % _idc[0]


def libid(des):
    return 'gge' + hashlib.md5(('flyv5box' + des).encode()).hexdigest()[:16]


# ---------------------------------------------------------------- stroke font (cap height 6)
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
 ':': [[(1.8,0.6),(2.2,0.6)],[(1.8,3.6),(2.2,3.6)]],
 '=': [[(0.5,2),(3.5,2)],[(0.5,4),(3.5,4)]],
 '>': [[(0.5,5),(3.5,3),(0.5,1)]],
 '(': [[(2.6,6.4),(1.4,5),(1.4,1),(2.6,-0.4)]],
 ')': [[(1.4,6.4),(2.6,5),(2.6,1),(1.4,-0.4)]],
 ' ': [],
}
ADV = 5.4


def text_width(s, h):
    return (len(s) * ADV - 1.4) * h / 6.0


def text_strokes(s, x, y, h, rot=0, mirror=False):
    """Polylines (mm) for text whose baseline starts at (x, y), cap height h.
    rot=0 reads left to right; rot=90 reads bottom to top (glyph tops point to -x).
    mirror=True draws it for the bottom side: mirrored about x so it reads right from below."""
    k = h / 6.0
    out = []
    for n, ch in enumerate(s.upper()):
        for pl in GLYPH[ch]:
            pts = []
            for (a, b) in pl:
                u, v = (n * ADV + a) * k, b * k
                px, py = (x + u, y - v) if rot == 0 else (x - v, y - u)
                if mirror:
                    px = 2 * x - px
                pts.append((px, py))
            out.append(pts)
    return out


def text_shape(kind, s, x, y, h, rot=0, show=True, stroke=0.15):
    """EasyEDA TEXT object (kind P = designator, N = value, L = free label) on the top silk."""
    path = ' '.join('M ' + ' L '.join('%s %s' % (ux(px), uy(py)) for px, py in pl)
                    for pl in text_strokes(s, x, y, h, rot))
    disp = '' if show else 'none'
    tail = '~pinpart' if kind == 'L' else '~'
    return 'TEXT~%s~%s~%s~%s~%d~0~3~~%s~%s~%s~%s~%s~~0%s' % (
        kind, ux(x), uy(y), ul(stroke), rot, ul(h / 0.953), s, path, disp, gid(), tail)


def silk_track(pts, w=0.15, layer=3):
    return 'TRACK~%s~%d~~%s~%s~0' % (ul(w), layer, ' '.join('%s %s' % (ux(px), uy(py)) for px, py in pts), gid())


def pad_str(num, x, y, net, w, h, kind, hole=0.0):
    """kind: smd (top copper rect), ths (through-hole square), thr (through-hole round)."""
    if kind == 'thr':
        return 'PAD~ELLIPSE~%s~%s~%s~%s~11~%s~%s~%s~~0~%s~0~~Y~0~0~0.2~%s,%s' % (
            ux(x), uy(y), ul(w), ul(h), net, num, ul(hole / 2), gid(), ux(x), uy(y))
    layer = '1' if kind == 'smd' else '11'
    hr = '0' if kind == 'smd' else ul(hole / 2)
    pts = '%s %s %s %s %s %s %s %s' % (ux(x - w / 2), uy(y - h / 2), ux(x + w / 2), uy(y - h / 2),
                                       ux(x + w / 2), uy(y + h / 2), ux(x - w / 2), uy(y + h / 2))
    return 'PAD~RECT~%s~%s~%s~%s~%s~%s~%s~%s~%s~0~%s~0~~Y~0~0~0.2~%s,%s' % (
        ux(x), uy(y), ul(w), ul(h), layer, net, num, hr, pts, gid(), ux(x), uy(y))


# ---------------------------------------------------------------- copper primitive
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
        b = self.bbox()
        return (b[0] + b[2]) / 2, (b[1] + b[3]) / 2


def pad_objs(p):
    """Copper objects for a part's pads (from the layout's own numbers, not a file)."""
    out = []
    for (num, x, y, net, pw, ph, kind, hole) in p['pads']:
        if not net:
            net = 'NC_%s_%s' % (p['des'], num)
        tag = '%s.%s' % (p['des'], num)
        if kind == 'smd':
            out.append(Obj(net, (1,), 'rect', (x - pw / 2, y - ph / 2, x + pw / 2, y + ph / 2), tag, False))
        elif kind == 'ths':
            out.append(Obj(net, (1, 2), 'rect', (x - pw / 2, y - ph / 2, x + pw / 2, y + ph / 2), tag, True))
        else:
            out.append(Obj(net, (1, 2), 'cap', (x, y, x, y, pw / 2), tag, True))
    return out


def file_pad_obj(seg, des, nc):
    """Copper object for a PAD string read back from an EasyEDA file."""
    f = seg.split('~')
    shape, x, y, w, h, layer, net, num = f[1], mm_x(f[2]), mm_y(f[3]), float(f[4]) * U, float(f[5]) * U, f[6], f[7], f[8]
    layers = (1, 2) if layer == '11' else (int(layer),)
    th = layer == '11'
    if not net:
        nc[0] += 1
        net = 'NC_%s_%s' % (des, num)
    tag = '%s.%s' % (des, num)
    if shape == 'ELLIPSE':
        return Obj(net, layers, 'cap', (x, y, x, y, min(w, h) / 2), tag, th)
    pts = [float(v) for v in f[10].split()]
    xs = [mm_x(v) for v in pts[0::2]]
    ys = [mm_y(v) for v in pts[1::2]]
    return Obj(net, layers, 'rect', (min(xs), min(ys), max(xs), max(ys)), tag, th)
