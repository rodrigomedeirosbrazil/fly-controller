"""Rip-up-and-reroute router built on the helpers in route.py (copied from hardware/v5-smd, plus layout keepouts)."""
import sys, os, math, heapq
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
import route
from route import *

def dijkstra2(src, tgt, blk, viaok, freesw, cmul, pen=None, vpen=None):
    """Like route.dijkstra, with optional per-cell penalties (rip-up mode)."""
    dist, prev, pdir, heap = {}, {}, {}, []
    for s in src:
        dist[s] = 0.0; pdir[s] = -1
        heap.append((0.0, s))
    heapq.heapify(heap)
    push, pop = heapq.heappush, heapq.heappop
    TURN, VIACOST, SWCOST = route.TURN, route.VIACOST, route.SWCOST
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
            if pen is not None:
                nc += pen[v]
            if nc < dist.get(v, 1e18):
                dist[v] = nc; prev[v] = u; pdir[v] = k
                push(heap, (nc, v))
        v = u + NXY if u < NXY else u - NXY
        if not blk[v]:
            if r in freesw:
                nc = c + SWCOST
            elif viaok[r]:
                nc = c + VIACOST + (vpen[r] if vpen is not None else 0.0)
            else:
                continue
            if nc < dist.get(v, 1e18):
                dist[v] = nc; prev[v] = u; pdir[v] = -2
                push(heap, (nc, v))
    return None

class Router2:
    def __init__(self, pads, stubs, locked=()):
        self.fixed = Field()            # pads, fan-out stubs, locked nets' tracks
        self.trk = Field()              # rippable tracks / vias, per net
        self.pads = list(pads)
        self.stub_objs = []
        self.net_objs = {}              # net -> [Obj] (tracks + vias)
        self.net_tracks = {}            # net -> [(layer, w, pts)]
        self.net_vias = {}              # net -> [(x, y)]
        self.stub_tracks = []
        self.locked = set(locked)
        self.rips = {}
        self.fail = []
        for o in pads:
            self.fixed.add(o)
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
                self.stub_objs.append(so); self.fixed.add(so)
            self.stub_tracks.append((s['net'], 1, WMIN, pts))
            ex, ey = pts[-1]
            c = int(round(ey / G)) * NX + int(round(ex / G))
            self.terms.setdefault(s['net'], []).append(dict(tag=s['tag'], cells={c}, layers=(1,), th=False, c=(ex, ey),
                                                            narrow=True, anchor=(ex, ey)))
        cm = np.ones((NY, NX), np.float32)
        cm[rect_mask(ANT)] = 5.0
        self.cmul = cm.ravel().tolist()
        self.edge = {}
        self.kmask = {}

    # ---- masks
    def _edge(self, hw):
        if hw not in self.edge:
            self.edge[hw] = edge_mask(hw)
        return self.edge[hw]

    def hard(self, net, hw, with_tracks=True):
        b = np.zeros((2, NY, NX), bool)
        for fld in ((self.fixed, self.trk) if with_tracks else (self.fixed,)):
            for M, a in fld.d.items():
                if M != net:
                    b |= a < (hw + clearance(net, M) + MARGIN)
        b |= self._edge(hw)[None]
        key = (net, hw)
        if key not in self.kmask:
            self.kmask[key] = keepout_masks(net, hw, self.pads)
        b |= self.kmask[key]
        return b

    def viamask(self, net, with_tracks=True):
        bad = np.zeros((NY, NX), bool)
        for fld in ((self.fixed, self.trk) if with_tracks else (self.fixed,)):
            for M, a in fld.d.items():
                if M != net:
                    lim = VR + clearance(net, M) + MARGIN
                    bad |= (a[0] < lim) | (a[1] < lim)
        bad |= self._edge(VR)
        for r in VIA_KEEPOUT:
            bad |= rect_mask(r)
        return ~bad

    def penalties(self, net, hw):
        pen = np.zeros((2, NY, NX), np.float32)
        vpen = np.zeros((NY, NX), np.float32)
        for M, a in self.trk.d.items():
            if M == net:
                continue
            cost = 40.0 + 35.0 * self.rips.get(M, 0)
            pen += (a < (hw + clearance(net, M) + MARGIN)) * cost
            lim = VR + clearance(net, M) + MARGIN
            vpen += ((a[0] < lim) | (a[1] < lim)) * cost
        return pen.ravel().tolist(), vpen.ravel().tolist()

    def victims(self, net, hw, path, via_cells):
        out = set()
        cells = np.array(path)
        l, r = cells // NXY, cells % NXY
        for M, a in self.trk.d.items():
            if M == net:
                continue
            flat = a.reshape(2, NXY)
            if (flat[l, r] < (hw + clearance(net, M) + MARGIN)).any():
                out.add(M); continue
            if via_cells:
                vc = np.array(list(via_cells))
                lim = VR + clearance(net, M) + MARGIN
                if ((flat[0, vc] < lim) | (flat[1, vc] < lim)).any():
                    out.add(M)
        return out

    def rip(self, net):
        self.rips[net] = self.rips.get(net, 0) + 1
        self.net_objs.pop(net, None); self.net_tracks.pop(net, None); self.net_vias.pop(net, None)
        self.trk.d.pop(net, None)

    # ---- routing
    def route_net(self, net):
        """Routes every terminal of the net. Returns the set of nets ripped to make room."""
        terms = self.terms.get(net, [])
        ripped = set()
        if len(terms) < 2:
            return ripped
        w = WIDTH.get(net, WMIN)
        fld = self.fixed if net in self.locked else self.trk
        cache = {}
        def mask(hw):
            if ('m', hw) not in cache:
                cache[('m', hw)] = self.hard(net, hw).ravel().tobytes()
            return cache[('m', hw)]
        def vok():
            if 'v' not in cache:
                cache['v'] = self.viamask(net).ravel().tolist()
            return cache['v']
        freesw = set()
        for t in terms:
            if t['th']:
                freesw |= t['cells']
        def tcells(t):
            out = set()
            for l in t['layers']:
                out |= {c + (l - 1) * NXY for c in t['cells']}
            return out
        terms = sorted(terms, key=lambda t: (t['narrow'], not t['th']))
        tree = set(tcells(terms[0]))
        done, todo = [terms[0]], terms[1:]
        while todo:
            todo.sort(key=lambda t: min(math.hypot(t['c'][0] - d['c'][0], t['c'][1] - d['c'][1]) for d in done))
            t = todo.pop(0)
            path, ww = None, WMIN
            widths = [WMIN] if (t['narrow'] or w == WMIN) else [w, WMIN]
            for ww in widths:
                blk = mask(ww / 2)
                tgt = {c for c in tree if not blk[c]}
                if tgt:
                    path = dijkstra2(list(tcells(t)), tgt, blk, vok(), freesw, self.cmul)
                    if path:
                        break
            if not path and net not in self.locked or (not path and net in self.locked):
                # rip-up mode: only fixed copper blocks; other nets' tracks cost extra
                ww = WMIN if (t['narrow'] or w == WMIN) else w
                for ww in ([ww, WMIN] if ww != WMIN else [WMIN]):
                    blk = self.hard(net, ww / 2, with_tracks=False).ravel().tobytes()
                    tgt = {c for c in tree if not blk[c]}
                    if not tgt:
                        continue
                    pen, vpen = self.penalties(net, ww / 2)
                    vk = self.viamask(net, with_tracks=False).ravel().tolist()
                    path = dijkstra2(list(tcells(t)), tgt, blk, vk, freesw, self.cmul, pen, vpen)
                    if path:
                        vias = {a % NXY for a, b in zip(path, path[1:]) if (a < NXY) != (b < NXY) and (a % NXY) not in freesw}
                        for M in self.victims(net, ww / 2, path, vias):
                            self.rip(M); ripped.add(M)
                        cache.clear()
                        break
            if not path:
                self.fail.append((net, t['tag']))
                done.append(t); tree |= tcells(t)
                continue
            path.reverse()
            self.commit(net, ww, path, t, freesw, fld)
            cache.clear()
            tree |= set(path) | tcells(t)
            for c in path:
                if (c % NXY) in freesw:
                    tree.add(c % NXY); tree.add(c % NXY + NXY)
            done.append(t)
        return ripped

    def commit(self, net, w, path, term, freesw, fld):
        objs = self.net_objs.setdefault(net, [])
        runs, cur = [], [path[0]]
        for a, b in zip(path, path[1:]):
            if (a < NXY) != (b < NXY):
                runs.append(cur); cur = [b]
                r = a % NXY
                if r not in freesw:
                    x, y = (r % NX) * G, (r // NX) * G
                    self.net_vias.setdefault(net, []).append((x, y))
                    vo = Obj(net, (1, 2), 'cap', (x, y, x, y, VR), 'via', True)
                    objs.append(vo); fld.add(vo)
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
            self.net_tracks.setdefault(net, []).append((layer, w, simp))
            for a, b in zip(simp, simp[1:]):
                so = Obj(net, (layer,), 'cap', (a[0], a[1], b[0], b[1], w / 2), 'trk')
                objs.append(so); fld.add(so)

    def run(self, order, max_rips=250, log=print):
        queue = list(order)
        nrip = 0
        while queue:
            net = queue.pop(0)
            if net in self.net_tracks and net not in self.locked:
                continue
            before = len(self.fail)
            self.fail = [f for f in self.fail if f[0] != net]
            ripped = self.route_net(net) if nrip < max_rips else self._route_norip(net)
            for M in ripped:
                nrip += 1
                self.fail = [f for f in self.fail if f[0] != M]
                if M not in queue:
                    queue.append(M)
        return nrip

    def _route_norip(self, net):
        saved = self.penalties
        try:
            self.rip_disabled = True
            return set() if self._plain(net) else set()
        finally:
            self.penalties = saved

    def _plain(self, net):
        # after the rip budget is spent: route with every track as a hard obstacle
        hard_all = self.hard
        self.hard = lambda n, hw, with_tracks=True: hard_all(n, hw, True)
        vm_all = self.viamask
        self.viamask = lambda n, with_tracks=True: vm_all(n, True)
        pen_all = self.penalties
        self.penalties = lambda n, hw: (None, None)
        try:
            self.route_net(net)
        finally:
            self.hard, self.viamask, self.penalties = hard_all, vm_all, pen_all
        return True

    # ---- results
    def all_objs(self):
        out = list(self.pads) + list(self.stub_objs)
        for v in self.net_objs.values():
            out += v
        return out

    def all_tracks(self):
        out = list(self.stub_tracks)
        for net, lst in self.net_tracks.items():
            out += [(net, l, w, pts) for (l, w, pts) in lst]
        return out

    def all_vias(self):
        return [(net, x, y) for net, lst in self.net_vias.items() for (x, y) in lst]
