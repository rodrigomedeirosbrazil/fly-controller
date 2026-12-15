"""Builds the v5-box board model from layout.py: copper pads for the router, EasyEDA LIB strings,
silkscreen labels, ADS1115 fan-out stubs, and writes the EasyEDA file."""
import os, sys, json, hashlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from geom import *
import layout


def lib_string(p):
    cx, cy = p['x'], p['y']
    attrs = 'package`%s`nameAlias`Value`Value`%s`spicePre`%s`Contributor`flycontroller-v5-box`' % (p['pkg'], p['val'], p['pre'])
    if p['lcsc']:
        attrs += 'Supplier`LCSC`Supplier Part`%s`Manufacturer Part`%s`' % (p['lcsc'], p['mpn'])
    uuid = hashlib.md5(p['pkg'].encode()).hexdigest()
    out = ['LIB~%s~%s~%s~0~~%s~1~%s~1764700000~0~~yes~~' % (ux(cx), uy(cy), attrs, libid(p['des']), uuid)]
    for pl in p['silk']:
        out.append(silk_track(pl))
    tx, ty, th, trot = p['des_text']
    out.append(text_shape('N', p['val'], cx, cy, 0.9, 0, show=False))
    out.append(text_shape('P', p['des'], tx, ty, th, trot, show=p['show_des']))
    for (num, x, y, net, w, h, kind, hole) in p['pads']:
        out.append(pad_str(num, x, y, net, w, h, kind, hole))
    return '#@$'.join(out)


def ads_stubs(pads):
    """Fan-out stubs for the 0.5 mm pitch ADS1115 pins, so the router reaches them on a wider pitch."""
    stubs = []
    ads = [o for o in pads if o.tag.startswith('ADS1.')]
    ymid = sum(o.center()[1] for o in ads) / len(ads)
    for top in (True, False):
        row = sorted([o for o in ads if (o.center()[1] < ymid) == top], key=lambda o: o.center()[0])
        xm = row[2].center()[0]
        sgn = -1 if top else 1
        for i, o in enumerate(row):
            if o.net.startswith('NC_'):
                continue
            x, yc = o.center()
            yend = o.g[1] if top else o.g[3]
            X = xm + (i - 2) * 0.9
            dx = abs(X - x)
            ybend = yend + sgn * (0.3 + (0.5 if abs(i - 2) == 1 else 0.0))
            pts = [(x, yc), (x, ybend)]
            if dx > 1e-6:
                pts.append((X, ybend + sgn * dx))
            pts.append((X, yend + sgn * 1.25))
            stubs.append(dict(tag=o.tag, net=o.net, pts=pts))
    return stubs


def load():
    """Returns (pads, libs, labels): copper pad objects, LIB strings, [(layer, polyline)] label strokes."""
    pads, libs = [], []
    for p in layout.PARTS:
        pads.extend(pad_objs(p))
        libs.append(lib_string(p))
    return pads, libs, layout.all_labels()


def silk_preview(labels):
    """Silk shapes for route.render(): part outlines/designators (top) and labels (top/bottom)."""
    silk = []
    for p in layout.PARTS:
        for pl in p['silk']:
            silk.append(('line', pl))
        if p['show_des']:
            tx, ty, th, trot = p['des_text']
            silk += [('line', pl) for pl in text_strokes(p['des'], tx, ty, th, trot)]
    for layer, pl in labels:
        silk.append(('line' if layer == 3 else 'bline', pl))
    return silk


def emit(pads, libs, labels, tracks, vias, out_dir, name='pcb_v5box.json'):
    from route import VR, VHOLE
    hdr = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'easyeda_header.json')))
    shapes = []
    outline = [(0, 0), (W, 0), (W, H), (0, H), (0, 0)]
    shapes.append('TRACK~%s~10~~%s~%s~0' % (ul(0.254), ' '.join('%s %s' % (ux(x), uy(y)) for x, y in outline), gid()))
    for net, layer, w, pts in tracks:
        shapes.append('TRACK~%s~%d~%s~%s~%s~0' % (ul(w), layer, net, ' '.join('%s %s' % (ux(x), uy(y)) for x, y in pts), gid()))
    for net, x, y in vias:
        shapes.append('VIA~%s~%s~%s~%s~%s~%s~0' % (ux(x), uy(y), ul(2 * VR), net, ul(VHOLE / 2), gid()))
    for layer, pl in labels:
        shapes.append(silk_track(pl, layout.LABEL_W, layer))
    shapes += libs
    nets = sorted({o.net for o in pads if not o.net.startswith('NC_')})
    pcb = dict(hdr)
    pcb['shape'] = shapes
    rr = dict(pcb['routerRule'])
    tpl = dict(rr['specialNets'][0])
    rr['nets'] = nets
    rr['padsCount'] = len(pads)
    rr['specialNets'] = [dict(tpl, net=n) for n in nets]
    pcb['routerRule'] = rr
    pcb['BBox'] = dict(x=OX, y=OY, width=ul(W), height=ul(H))
    # canvas origin at the board's bottom-left corner, so Gerber / Pick & Place coordinates start there
    X0, Y0 = str(ux(0)), str(uy(H))
    pcb['head'] = dict(pcb['head'], x=X0, y=Y0)
    ca = pcb['canvas'].split('~')
    ca[16], ca[17] = X0, Y0
    pcb['canvas'] = '~'.join(ca)
    path = os.path.join(out_dir, name)
    json.dump(pcb, open(path, 'w'), ensure_ascii=False, indent=1)
    # ground-pour variant: one GND copper area per layer, leaving the antenna strip (both layers)
    # and the area under the ESP32 module (top) empty
    a, e = layout.ANTENNA_KEEPOUT, layout.ESP_BODY
    m = 0.35
    bottom = [(m, m), (W - m, m), (W - m, H - m), (a[2] + 0.3, H - m), (a[2] + 0.3, a[1] - 0.3),
              (a[0] - 0.3, a[1] - 0.3), (a[0] - 0.3, H - m), (m, H - m)]
    top = [(m, m), (W - m, m), (W - m, e[1] - 0.4), (a[2] + 0.3, e[1] - 0.4), (a[2] + 0.3, a[1] - 0.3),
           (a[0] - 0.3, a[1] - 0.3), (a[0] - 0.3, H - m), (m, H - m)]
    areas = []
    for layer, poly in ((1, top), (2, bottom)):
        path_s = 'M ' + ' L '.join('%s %s' % (ux(x), uy(y)) for x, y in poly) + ' Z'
        areas.append('COPPERAREA~1~%d~GND~%s~%s~solid~gge9%d0001~spoke~none~[]~0' % (layer, path_s, ul(0.65), layer))
    pour = dict(pcb)
    pour['shape'] = areas + pcb['shape']
    json.dump(pour, open(os.path.join(out_dir, name.replace('.json', '_gnd-pour.json')), 'w'), ensure_ascii=False, indent=1)
    return path


if __name__ == '__main__':
    import sys
    from route import render, check
    pads, libs, labels = load()
    objs = list(pads)
    check(objs)
    render(objs, [], [], silk_preview(labels), sys.argv[1] if len(sys.argv) > 1 else 'placement.png', scale=14)
