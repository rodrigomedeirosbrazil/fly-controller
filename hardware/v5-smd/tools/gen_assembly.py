"""Assembly package for a contract manufacturer without JLCPCB's tooling.

Writes, into the given folder:
- BOM_assembly_flycontroller-v5-smd.csv: manufacturer part numbers, quantities per board,
  substitutes allowed, and the parts the customer hand-solders (DNP).
- assembly_flycontroller-v5-smd.pdf / .png: top-view assembly drawing with pin 1 / cathode marks,
  so the orientation never depends on a CPL rotation convention.

Usage: python3 -I tools/gen_assembly.py source/PCB_flycontroller-v4_2026-11-23.json fab
"""
import sys, os, csv, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image, ImageDraw, ImageFont
import board
from parts_smd import SMD_PARTS, TH_PARTS

SRC, OUT = sys.argv[1], sys.argv[2]
_, _, _, pads = board.load(SRC)
PADS = collections.defaultdict(list)
for o in pads:
    PADS[o.tag.split('.')[0]].append(o)

# ------------------------------------------------------------------ BOM
SUB_PASSIVE = 'Yes: same value, 0805, 1 %, >= 150 V'
SUB_CAP = 'Yes: same value, 0805, X7R/X5R, same or higher voltage'
MFR = {
    'C17414': 'UNI-ROYAL', 'C149504': 'UNI-ROYAL', 'C17513': 'UNI-ROYAL', 'C17673': 'UNI-ROYAL',
    'C17437': 'UNI-ROYAL', 'C17630': 'UNI-ROYAL', 'C17501': 'UNI-ROYAL',
    'C49678': 'YAGEO', 'C45783': 'Samsung Electro-Mechanics', 'C2146': 'JSCJ', 'C81598': '',
}
DESC = {'R0805': 'Thick film resistor, 0805, 1 %', 'C0805': 'MLCC capacitor, 0805',
        'SOT-23': 'NPN transistor, SOT-23', 'SOD-123': 'Switching diode, SOD-123'}
SUB = {'R0805': SUB_PASSIVE, 'C0805': SUB_CAP,
       'SOT-23': 'Yes: NPN SOT-23, pinout 1 = B, 2 = E, 3 = C, Ic >= 200 mA (e.g. MMBT3904)',
       'SOD-123': 'Yes: 1N4148W equivalent, SOD-123'}
NOTE = {'Q1': 'Polarized: pin 1 (base) top-left, see drawing',
        'D3': 'Polarized: cathode (band) on the LEFT pad, see drawing',
        'R10': 'Battery divider: must be rated >= 150 V', 'R17': 'Battery divider: must be rated >= 150 V'}

groups = collections.OrderedDict()
for p in SMD_PARTS:
    groups.setdefault((p['val'], p['pkg'], p['lcsc'], p['mpn']), []).append(p['des'])
def natkey(d):
    head = d.rstrip('0123456789'); tail = d[len(head):]
    return (head, int(tail) if tail else 0)

rows = []
for (val, pkg, lcsc, mpn), des in sorted(groups.items(), key=lambda kv: natkey(sorted(kv[1], key=natkey)[0])):
    des = sorted(des, key=natkey)
    note = '; '.join(sorted({NOTE[d] for d in des if d in NOTE}))
    rows.append([len(des), ' '.join(des), val, DESC[pkg], pkg, MFR.get(lcsc, ''), mpn, lcsc, SUB[pkg], 'YES (SMD, top)', note])
rows.append([1, 'ADS1', 'ADS1115IDGSR', '16-bit ADC, I2C, 4 channels', 'VSSOP-10 (0.5 mm pitch)', 'Texas Instruments',
             'ADS1115IDGSR', 'C37593', 'No', 'YES (SMD, top)', 'Polarized: pin 1 bottom-left, see drawing'])
rows.append([1, 'CAN', 'SN65HVD230DR', 'CAN transceiver, 3.3 V', 'SOIC-8', 'Texas Instruments',
             'SN65HVD230DR', 'C12084', 'No', 'YES (SMD, top)', 'Polarized: pin 1 bottom-left, see drawing'])
DNP = [
    ('ESP1-C3', 'ESP32-C3 Super Mini module (SMD pads)'), ('BZ1', 'Buzzer 12 mm'),
    ('C5', 'Electrolytic 10 uF 160 V, radial'), ('VBAT PWM ESC MOT', '2-pin 2.54 mm locking headers'),
    ('THROTTLE', '4-pin 2.54 mm header'), ('CANBUS', '3-pin 2.54 mm header'),
    ('VIN GNDIN 12VOUT 12GNDOUT 12VIN 12GNDIN 3VOUT 3VGNDOUT', 'Pads for the two step-down modules'),
]
for des, what in DNP:
    rows.append(['', des, '', what, 'Module' if des == 'ESP1-C3' else 'Through-hole', '', '', '', '',
                 'NO - DNP (customer hand-solders)', ''])
with open(os.path.join(OUT, 'BOM_assembly_flycontroller-v5-smd.csv'), 'w', newline='') as f:
    w = csv.writer(f)
    w.writerow(['Qty per board', 'Designators', 'Value', 'Description', 'Package', 'Manufacturer', 'Manufacturer part #',
                'LCSC # (reference)', 'Substitute allowed', 'Assemble', 'Notes'])
    w.writerows(rows)

# ------------------------------------------------------------------ drawing
FONT = '/System/Library/Fonts/Helvetica.ttc'
def font(px): return ImageFont.truetype(FONT, int(px))
BOARD = (0.0, 1.47, 50.9, 59.18)
GOLD, GREY, INK, RED, DNPC = (205, 160, 40), (185, 185, 185), (20, 20, 20), (215, 30, 30), (120, 120, 120)

BODY = {}   # des -> (x0, y0, x1, y1) of the component body, mm
for p in SMD_PARTS:
    x, y = p['x'], p['y']
    if p['pkg'] in ('R0805', 'C0805'):
        BODY[p['des']] = (x - 0.62, y - 1.0, x + 0.62, y + 1.0) if p['rot'] == 90 else (x - 1.0, y - 0.62, x + 1.0, y + 0.62)
    elif p['pkg'] == 'SOT-23':
        BODY[p['des']] = (x - 0.65, y - 1.45, x + 0.65, y + 1.45)
    elif p['pkg'] == 'SOD-123':
        BODY[p['des']] = (x - 1.35, y - 0.8, x + 1.35, y + 0.8)
for des, (w, h) in (('ADS1', (3.0, 3.0)), ('CAN', (4.9, 3.9))):
    xs = [o.center()[0] for o in PADS[des]]; ys = [o.center()[1] for o in PADS[des]]
    cx, cy = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2
    BODY[des] = (cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2)

DNP_SHAPES = [('rect', (0.6, 1.6, 22.0, 26.0), 'ESP32-C3 Super Mini'),
              ('rect', (25.15, 2.09, 42.15, 32.09), '3.3 V step-down module'),
              ('rect', (22.88, 32.97, 44.88, 57.97), '12 V step-down module'),
              ('circle', (16.09, 51.82, 6.1), 'BZ1'), ('circle', (5.2, 53.5, 4.0), 'C5')]
for des in ('VBAT', 'PWM', 'THROTTLE', 'CANBUS', 'ESC', 'MOT'):
    ys = [o.center()[1] for o in PADS[des]]
    DNP_SHAPES.append(('rect', (47.4, min(ys) - 1.4, 50.1, max(ys) + 1.4), des))

DRAW_LABEL = {'R14': 'below'}   # drawing-only label placement (the Q1 pin-1 mark sits right of R14)

def pin(des, num):
    return [o for o in PADS[des] if o.tag == '%s.%s' % (des, num)][0]

def render(region, s):
    x0, y0, x1, y1 = region
    W, H = int((x1 - x0) * s), int((y1 - y0) * s)
    im = Image.new('RGB', (W, H), 'white'); d = ImageDraw.Draw(im)
    P = lambda x, y: ((x - x0) * s, (y - y0) * s)
    d.rectangle([P(BOARD[0], BOARD[1]), P(BOARD[2], BOARD[3])], outline=INK, width=max(2, int(s * 0.08)))
    f_dnp, f_lab = font(s * 0.9), font(s * 0.7)
    for kind, g, label in DNP_SHAPES:            # hand-soldered parts: grey dashed-looking outline
        if kind == 'rect':
            d.rectangle([P(g[0], g[1]), P(g[2], g[3])], outline=DNPC, width=max(1, int(s * 0.05)))
            tx, ty = P(g[0] + (3.0 if g[2] - g[0] > 10 else 0.2), g[1] + (0.3 if g[2] - g[0] > 10 else -1.3))
        else:
            cx, cy, r = g
            d.ellipse([P(cx - r, cy - r), P(cx + r, cy + r)], outline=DNPC, width=max(1, int(s * 0.05)))
            tx, ty = P(cx - r * 0.6, cy - r + 0.4)
        d.text((tx, ty), label + (' - DNP' if kind == 'circle' or len(label) > 8 else ''), fill=DNPC, font=f_dnp)
    for o in pads:                                # copper pads
        col = GREY if o.th else GOLD
        if o.kind == 'rect':
            d.rectangle([P(o.g[0], o.g[1]), P(o.g[2], o.g[3])], fill=col)
        else:
            ax, ay, bx, by, r = o.g
            d.line([P(ax, ay), P(bx, by)], fill=col, width=int(2 * r * s))
            for ex, ey in ((ax, ay), (bx, by)):
                d.ellipse([P(ex - r, ey - r), P(ex + r, ey + r)], fill=col)
    for des, b in BODY.items():                   # parts to assemble
        d.rectangle([P(b[0], b[1]), P(b[2], b[3])], outline=INK, width=max(2, int(s * 0.07)))
    # polarity marks
    for des, num in (('Q1', '1'), ('ADS1', '1'), ('CAN', '1')):
        o = pin(des, num); cx, cy = o.center()
        r = 0.4
        if des == 'Q1':
            ex, ey = cx - 0.1, cy - 0.85
            tx, ty = ex + 0.45, ey - 0.75
        else:                                     # inside the body, at the pin-1 corner
            b = BODY[des]
            ex, ey = b[0] + 0.7, b[3] - 0.7
            tx, ty = ex + 0.5, ey - 0.75
        d.ellipse([P(ex - r, ey - r), P(ex + r, ey + r)], fill=RED)
        d.text(P(tx, ty), '1', fill=RED, font=font(s * 0.9))
    b = BODY['D3']                                # cathode band
    d.rectangle([P(b[0] + 0.25, b[1]), P(b[0] + 0.65, b[3])], fill=INK)
    k = pin('D3', '1').center()
    d.text(P(k[0] - 0.3, k[1] + 0.9), 'K', fill=RED, font=font(s * 0.9))
    for num, name in (('1', 'B'), ('2', 'E'), ('3', 'C')):
        cx, cy = pin('Q1', num).center()
        d.text(P(cx + (0.8 if num == '3' else -0.35), cy - 0.45), name, fill=INK, font=font(s * 0.55))
    cp = pin('C5', '1').center()
    d.text(P(cp[0] - 0.4, cp[1] - 2.6), '+', fill=RED, font=font(s * 1.6))
    for p in SMD_PARTS:                           # designators
        b = BODY[p['des']]
        if p['pkg'] in ('R0805', 'C0805') and p['rot'] == 90:
            side = DRAW_LABEL.get(p['des'], p.get('label', 'right'))
            if side == 'left':
                tx, ty = b[0] - 0.25 - 0.45 * len(p['des']), (b[1] + b[3]) / 2 - 0.4
            elif side == 'below':
                tx, ty = b[0] - 0.3, b[3] + 0.55
            else:
                tx, ty = b[2] + 0.25, (b[1] + b[3]) / 2 - 0.4
        elif p['pkg'] == 'SOT-23':
            tx, ty = b[2] + 1.4, b[1] - 0.3
        else:
            tx, ty = b[0], b[1] - 1.15
        d.text(P(tx, ty), p['des'], fill=INK, font=f_lab)
    for des in ('ADS1', 'CAN'):
        b = BODY[des]
        d.text(P(b[0] + 0.2, b[1] + 0.9), des, fill=INK, font=font(s * 0.8))
    return im

def page(title, lines, im, W=2480, H=3508, margin=110):
    pg = Image.new('RGB', (W, H), 'white'); d = ImageDraw.Draw(pg)
    d.text((margin, margin), title, fill=INK, font=font(64))
    y = margin + 100
    for ln in lines:
        d.text((margin, y), ln, fill=INK, font=font(38)); y += 54
    y += 30
    k = min((W - 2 * margin) / im.width, (H - y - margin) / im.height)
    im = im.resize((int(im.width * k), int(im.height * k)), Image.LANCZOS)
    pg.paste(im, ((W - im.width) // 2, y))
    return pg

legend = ['View from the TOP side. Board 50.9 x 57.7 mm. All parts to assemble are SMD on the top side.',
          'Gold pads + black outline = assemble (23 parts, see BOM_assembly). Grey "DNP" = do NOT populate:',
          'the customer hand-solders the ESP32 module, connectors, buzzer, C5 and both step-down modules.',
          'Connectors on the right edge (VBAT, PWM, THROTTLE, CANBUS, ESC, MOT) are DNP too.',
          'Red dot "1" = pin 1 (Q1 base, ADS1, CAN). D3: black band = cathode "K", on the LEFT pad.',
          'Orientation follows THIS drawing and the silkscreen; CPL rotations are informative only.']
full = render((-1.0, -1.5, 52.4, 60.2), 60)
p1 = page('Fly Controller v5 SMD - assembly drawing (top)', legend, full)
zoom_l = render((-0.5, 25.0, 23.5, 47.5), 140)
zoom_r = render((40.5, 5.5, 47.5, 22.0), 140)
p2 = page('Detail: polarized parts (Q1, D3, ADS1, CAN) and the divider strip',
          ['Left: ESP32 area, bottom. Right: strip beside the 3.3 V module (R10, R17, R4, R5).',
           'Q1 pins: B (pin 1, top-left), E (pin 2, bottom-left), C (pin 3, right).'],
          Image.new('RGB', (1, 1), 'white'))
# compose the two zooms side by side on page 2
W, H, margin = 2480, 3508, 110
k = (W - 2 * margin - 60) / (zoom_l.width + zoom_r.width * (zoom_l.height / zoom_r.height))
zl = zoom_l.resize((int(zoom_l.width * k), int(zoom_l.height * k)), Image.LANCZOS)
zr = zoom_r.resize((int(zoom_r.width * k * zoom_l.height / zoom_r.height), zl.height), Image.LANCZOS)
p2.paste(zl, (margin, 420)); p2.paste(zr, (margin + zl.width + 60, 420))
if len(sys.argv) > 3:
    p1.save(os.path.join(sys.argv[3], 'p1.png')); p2.save(os.path.join(sys.argv[3], 'p2.png'))
p1.save(os.path.join(OUT, 'assembly_flycontroller-v5-smd.pdf'), save_all=True, append_images=[p2], resolution=300)
full.save(os.path.join(OUT, 'assembly_flycontroller-v5-smd.png'))
print('BOM rows', len(rows), 'drawing', full.size)
