import os, json
from route import *
import board

def ads_stubs(pads):
    stubs = []
    ads = [o for o in pads if o.tag.startswith('ADS1.')]
    ymid = sum(o.center()[1] for o in ads) / len(ads)
    for top in (True, False):
        row = sorted([o for o in ads if (o.center()[1] < ymid) == top], key=lambda o: o.center()[0])
        xm = row[2].center()[0]
        sgn = -1 if top else 1
        for i, o in enumerate(row):
            if o.net.startswith('NC_'): continue
            x, yc = o.center()
            yend = o.g[1] if top else o.g[3]
            X = xm + (i - 2) * 0.9
            dx = abs(X - x)
            ybend = yend + sgn * (0.3 + (0.5 if abs(i - 2) == 1 else 0.0))
            pts = [(x, yc), (x, ybend)]
            if dx > 1e-6: pts.append((X, ybend + sgn * dx))
            pts.append((X, yend + sgn * 1.25))
            stubs.append(dict(tag=o.tag, net=o.net, pts=pts))
    return stubs

def emit(pcb, keep, libs, pads, objs, tracks, vias, OUT, name='pcb_v5smd.json', extra=()):
    json.dump(dict(tracks=tracks, vias=vias), open(os.path.join(OUT, 'routed.json'), 'w'))
    silk = [('rect', (25.15, 2.09, 42.15, 32.09)), ('rect', (22.88, 32.97, 44.88, 57.97))]
    for o in pads:
        if o.th and o.tag.split('.')[1] == '1': silk.append(('label', (o.center()[0] + 0.9, o.center()[1] - 0.6, o.tag.split('.')[0])))
    silk += [('line', pl) for pl in board.SILK_LINES if len(pl) > 1]
    render(objs, tracks, vias, silk, os.path.join(OUT, 'v5smd.png'))
    tr = []
    for net, layer, w, pts in tracks:
        tr.append('TRACK~%s~%d~%s~%s~%s~0' % (ul(w), layer, net, ' '.join('%s %s' % (ux(x), uy(y)) for x, y in pts), gid()))
    for net, x, y in vias:
        tr.append('VIA~%s~%s~%s~%s~%s~%s~0' % (ux(x), uy(y), ul(2 * VR), net, ul(VHOLE / 2), gid()))
    nets = sorted({o.net for o in pads if not o.net.startswith('NC_')})
    pcb = dict(pcb)
    pcb['shape'] = tr + list(extra) + keep + libs
    rr = dict(pcb['routerRule']); tpl = dict(rr['specialNets'][0])
    rr['nets'] = nets; rr['padsCount'] = len(pads)
    rr['specialNets'] = [dict(tpl, net=n) for n in nets]
    pcb['routerRule'] = rr
    # canvas origin at the board's bottom-left corner, so Gerber / Pick & Place coordinates start there
    X0, Y0 = '4047.56', '3276'
    pcb['head'] = dict(pcb['head'], x=X0, y=Y0)
    ca = pcb['canvas'].split('~'); ca[16], ca[17] = X0, Y0; pcb['canvas'] = '~'.join(ca)
    json.dump(pcb, open(os.path.join(OUT, name), 'w'), ensure_ascii=False, indent=1)
    print('nets', len(nets), 'tracks', len(tracks), 'vias', len(vias))
