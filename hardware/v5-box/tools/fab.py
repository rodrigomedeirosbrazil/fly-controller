"""Fabrication files for the v5-box board, all from layout.py:

- BOM_flycontroller-v5-box.csv / CPL_flycontroller-v5-box.csv: JLCPCB assembly (top-side SMD only).
  CPL coordinates are mm from the board's bottom-left corner, Y up (build.emit() puts the EasyEDA
  canvas origin there too). Rotations follow the orientations checked in the JLCPCB preview for
  v5-smd (same footprints, same orientations); check them again in the preview before ordering.
- BOM_assembly_flycontroller-v5-box.csv: manufacturer part numbers, substitutes, hand-soldered parts.
- assembly_flycontroller-v5-box.pdf / .png: top-view assembly drawing with pin-1 and cathode marks.

Usage: python3 -I tools/fab.py <out dir>
"""
import sys, os, csv, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image, ImageDraw, ImageFont
from geom import W, H
import layout

OUT = sys.argv[1]
SMD = [p for p in layout.PARTS if p['assemble']]


def natkey(d):
    head = d.rstrip('0123456789')
    tail = d[len(head):]
    return (head, int(tail) if tail else 0)


# ------------------------------------------------------------------ JLCPCB BOM + CPL
groups = collections.OrderedDict()
for p in SMD:
    groups.setdefault((p['val'], p['pkg'], p['lcsc']), []).append(p['des'])
with open(os.path.join(OUT, 'BOM_flycontroller-v5-box.csv'), 'w', newline='') as f:
    w = csv.writer(f)
    w.writerow(['Comment', 'Designator', 'Footprint', 'LCSC Part #'])
    for (val, pkg, lcsc), des in sorted(groups.items(), key=lambda kv: natkey(sorted(kv[1], key=natkey)[0])):
        w.writerow([val, ','.join(sorted(des, key=natkey)), pkg, lcsc])
with open(os.path.join(OUT, 'CPL_flycontroller-v5-box.csv'), 'w', newline='') as f:
    w = csv.writer(f)
    w.writerow(['Designator', 'Mid X', 'Mid Y', 'Layer', 'Rotation'])
    for p in sorted(SMD, key=lambda p: natkey(p['des'])):
        w.writerow([p['des'], '%.3fmm' % p['x'], '%.3fmm' % (H - p['y']), 'Top', p['cpl_rot']])

# ------------------------------------------------------------------ assembler BOM
MFR = {'C17414': 'UNI-ROYAL', 'C149504': 'UNI-ROYAL', 'C17513': 'UNI-ROYAL', 'C17673': 'UNI-ROYAL',
       'C17437': 'UNI-ROYAL', 'C17630': 'UNI-ROYAL', 'C17501': 'UNI-ROYAL', 'C49678': 'YAGEO',
       'C45783': 'Samsung Electro-Mechanics', 'C2146': 'JSCJ', 'C81598': '', 'C37593': 'Texas Instruments',
       'C12084': 'Texas Instruments'}
SUB = {'R0805': 'Yes: same value, 0805, 1 %, >= 150 V', 'C0805': 'Yes: same value, 0805, X7R/X5R, same or higher voltage',
       'SOT-23': 'Yes: NPN SOT-23, pinout 1 = B, 2 = E, 3 = C, Ic >= 200 mA (e.g. MMBT3904)',
       'SOD-123': 'Yes: 1N4148W equivalent, SOD-123', 'VSSOP-10': 'No', 'SOIC-8': 'No'}
NOTE = {'Q1': 'Polarized: pin 1 (base) top-left, see drawing',
        'D3': 'Polarized: cathode (band) on the LEFT pad, see drawing',
        'ADS1': 'Polarized: pin 1 bottom-left, see drawing', 'CAN': 'Polarized: pin 1 bottom-left, see drawing',
        'R10': 'Battery divider: must be rated >= 150 V', 'R17': 'Battery divider: must be rated >= 150 V'}
groups = collections.OrderedDict()
for p in SMD:
    groups.setdefault((p['val'], p['pkg'], p['lcsc'], p['mpn'], p['desc']), []).append(p['des'])
rows = []
for (val, pkg, lcsc, mpn, desc), des in sorted(groups.items(), key=lambda kv: natkey(sorted(kv[1], key=natkey)[0])):
    des = sorted(des, key=natkey)
    note = '; '.join(sorted({NOTE[d] for d in des if d in NOTE}))
    rows.append([len(des), ' '.join(des), val, desc, pkg, MFR.get(lcsc, ''), mpn, lcsc, SUB[pkg], 'YES (SMD, top)', note])
DNP = [('ESP1', 'ESP32-C3 Super Mini module (SMD pads, hand-soldered flat, USB-C at the board edge)', 'Module'),
       ('U12V', '12 V step-down module, 7-120 V in, adjustable, 44 x 21 mm: set to 12 V BEFORE soldering', 'Module'),
       ('U3V3', '3.3 V step-down module (v4 footprint)', 'Module'),
       ('BZ1', 'Buzzer 12 mm, 12 V', 'Through-hole'),
       ('C5', 'Electrolytic 10 uF 160 V, radial, 8 mm max, 3.5 mm pitch', 'Through-hole'),
       ('VBAT PWM ESC MOT', '2-pin 2.54 mm locking headers', 'Through-hole'),
       ('THROTTLE', '4-pin 2.54 mm locking header', 'Through-hole'),
       ('CANBUS', '3-pin 2.54 mm locking header', 'Through-hole'),
       ('TP1 TP2 TP3', 'Test points (12V, 3V3, GND): bare pads, nothing to fit', 'Pad')]
for des, what, pkg in DNP:
    rows.append(['', des, '', what, pkg, '', '', '', '', 'NO - DNP (customer hand-solders)', ''])
with open(os.path.join(OUT, 'BOM_assembly_flycontroller-v5-box.csv'), 'w', newline='') as f:
    w = csv.writer(f)
    w.writerow(['Qty per board', 'Designators', 'Value', 'Description', 'Package', 'Manufacturer', 'Manufacturer part #',
                'LCSC # (reference)', 'Substitute allowed', 'Assemble', 'Notes'])
    w.writerows(rows)

# ------------------------------------------------------------------ assembly drawing
FONT = '/System/Library/Fonts/Helvetica.ttc'
def font(px): return ImageFont.truetype(FONT, int(px))
GOLD, GREY, INK, RED, DNPC = (205, 160, 40), (185, 185, 185), (20, 20, 20), (215, 30, 30), (120, 120, 120)
PADS = {p['des']: {pd[0]: pd for pd in p['pads']} for p in layout.PARTS}


def render(region, s):
    x0, y0, x1, y1 = region
    im = Image.new('RGB', (int((x1 - x0) * s), int((y1 - y0) * s)), 'white')
    d = ImageDraw.Draw(im)
    P = lambda x, y: ((x - x0) * s, (y - y0) * s)
    d.rectangle([P(0, 0), P(W, H)], outline=INK, width=max(2, int(s * 0.08)))
    for p in layout.PARTS:                       # hand-soldered parts: grey outline
        if p['assemble'] or p['des'].startswith('TP'):
            continue
        kind, g = p['body']
        if kind == 'rect':
            d.rectangle([P(g[0], g[1]), P(g[2], g[3])], outline=DNPC, width=max(1, int(s * 0.05)))
        else:
            cx, cy, r = g
            d.ellipse([P(cx - r, cy - r), P(cx + r, cy + r)], outline=DNPC, width=max(1, int(s * 0.05)))
    for p in layout.PARTS:                       # copper pads (grey = hand-soldered part)
        for (num, x, y, net, pw, ph, kind, hole) in p['pads']:
            col = GOLD if p['assemble'] else GREY
            if kind == 'thr':
                d.ellipse([P(x - pw / 2, y - ph / 2), P(x + pw / 2, y + ph / 2)], fill=col)
            else:
                d.rectangle([P(x - pw / 2, y - ph / 2), P(x + pw / 2, y + ph / 2)], fill=col)
    for p in layout.PARTS:                       # hand-soldered part names, centred in the body
        if p['assemble'] or p['des'].startswith('TP') or p in layout.CONNECTORS:
            continue
        kind, g = p['body']
        cx, cy = ((g[0] + g[2]) / 2, (g[1] + g[3]) / 2) if kind == 'rect' else (g[0], g[1] + g[2] * 0.5)
        lab = p['des'] + ' - DNP'
        f = font(s * 1.0)
        tw = d.textlength(lab, font=f)
        d.text((P(cx, cy)[0] - tw / 2, P(cx, cy)[1] - s * 0.5), lab, fill=DNPC, font=f)
    for c in layout.CONNECTORS:                  # connector names under the body
        g = c['body'][1]
        f = font(s * 0.6)
        tw = d.textlength(c['des'], font=f)
        d.text((P((g[0] + g[2]) / 2, 0)[0] - tw / 2, P(0, g[3] + 0.3)[1]), c['des'], fill=DNPC, font=f)
    for p in SMD:                                # parts to assemble: black outline + designator
        b = p['body'][1]
        d.rectangle([P(b[0], b[1]), P(b[2], b[3])], outline=INK, width=max(2, int(s * 0.07)))
        if p['pkg'] in ('R0805', 'C0805') and p['cpl_rot'] == 90:
            tx, ty = b[2] + 0.25, (b[1] + b[3]) / 2 - 0.4
        elif p['pkg'] in ('VSSOP-10', 'SOIC-8'):
            tx, ty = b[0] + 0.2, b[1] + 0.6
        else:
            tx, ty = b[0], b[1] - 1.15
        d.text(P(tx, ty), p['des'], fill=INK, font=font(s * 0.7))
    for des in ('ADS1', 'CAN'):                  # pin 1, inside the body at the pin-1 corner
        b = [p for p in SMD if p['des'] == des][0]['body'][1]
        ex, ey = b[0] + 0.55, b[3] - 0.55
        d.ellipse([P(ex - 0.35, ey - 0.35), P(ex + 0.35, ey + 0.35)], fill=RED)
    q = PADS['Q1']['1']
    d.ellipse([P(q[1] - 0.45, q[2] - 1.0), P(q[1] + 0.25, q[2] - 0.6)], fill=RED)
    for num, name in (('1', 'B'), ('2', 'E'), ('3', 'C')):
        pd = PADS['Q1'][num]
        d.text(P(pd[1] + (0.8 if num == '3' else -1.3), pd[2] - 0.45), name, fill=INK, font=font(s * 0.55))
    b = [p for p in SMD if p['des'] == 'D3'][0]['body'][1]
    d.rectangle([P(b[0] + 0.25, b[1]), P(b[0] + 0.65, b[3])], fill=INK)
    k = PADS['D3']['1']
    d.text(P(k[1] - 0.3, k[2] + 0.9), 'K', fill=RED, font=font(s * 0.9))
    for des in ('C5', 'BZ1'):
        pd = PADS[des]['1']
        d.text(P(pd[1] - 0.4, pd[2] - 2.6), '+', fill=RED, font=font(s * 1.4))
    for c in layout.CONNECTORS:                  # pin names
        for (num, net, lab), pd in zip(c['pins'], [c['pads'][i] for i in range(len(c['pins']))]):
            d.text(P(pd[1] - 0.6, pd[2] + 1.2), lab, fill=RED, font=font(s * 0.45))
    a = layout.ANTENNA_KEEPOUT
    d.text(P(a[0] + 0.6, a[3] - 3.0), 'antenna: no copper', fill=DNPC, font=font(s * 0.6))
    return im


def page(title, lines, im, Wp=2480, Hp=3508, margin=110):
    pg = Image.new('RGB', (Wp, Hp), 'white')
    d = ImageDraw.Draw(pg)
    d.text((margin, margin), title, fill=INK, font=font(64))
    y = margin + 100
    for ln in lines:
        d.text((margin, y), ln, fill=INK, font=font(38))
        y += 54
    y += 30
    k = min((Wp - 2 * margin) / im.width, (Hp - y - margin) / im.height)
    im = im.resize((int(im.width * k), int(im.height * k)), Image.LANCZOS)
    pg.paste(im, ((Wp - im.width) // 2, y))
    return pg


legend = ['View from the TOP side. Board %.0f x %.0f mm. All parts to assemble are SMD on the top side.' % (W, H),
          'Gold pads + black outline = assemble (%d parts, see BOM_assembly). Grey "DNP" = do NOT populate:' % len(SMD),
          'the customer hand-solders the ESP32 module, connectors, buzzer, C5 and both step-down modules.',
          'Red dot = pin 1 (Q1 base, ADS1, CAN). D3: black band = cathode "K", on the LEFT pad.',
          'Orientation follows THIS drawing and the silkscreen; CPL rotations are informative only.']
full = render((-1.0, -1.0, W + 1.0, H + 1.0), 40)
p1 = page('Fly Controller v5-box - assembly drawing (top)', legend, full)
zoom = render((51.0, 13.0, W, 32.0), 90)
zoom2 = render((42.5, 35.5, 50.5, 50.0), 140)
p2 = page('Detail: CAN, ADS1115 and passives (top); buzzer driver Q1 / D3 (bottom)', [], zoom)
p3 = page('Detail: buzzer driver (Q1, D3, R3, R14)', ['Q1 pins: B (pin 1, top-left), E (pin 2, bottom-left), C (pin 3, right).'], zoom2)
p1.save(os.path.join(OUT, 'assembly_flycontroller-v5-box.pdf'), save_all=True, append_images=[p2, p3], resolution=300)
full.save(os.path.join(OUT, 'assembly_flycontroller-v5-box.png'))
print('SMD parts', len(SMD), 'BOM lines', len(groups), 'assembler BOM rows', len(rows))
