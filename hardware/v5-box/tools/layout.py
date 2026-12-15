"""v5-box board: every footprint, its placement and the netlist, plus the pin labels.

Board 81 x 55 mm for a Patola PB-108 box (116 x 75 x 32 mm outside), no mounting holes (the box
has no bosses for them). Frame: mm, origin top-left, y down. Connectors along the top edge (the
drilled box wall). Left: the 12 V step-down (input on the right, under the battery connector and
C5) above the 3.3 V step-down and the buzzer. Right: CAN, ADS1115 and passives above the ESP32.
The ESP32's USB-C sits on the right edge (a hole in the box wall) and its antenna points into a
copper-free strip that runs to the bottom edge.

Pads are (num, x, y, net, w, h, kind, hole) with kind 'smd' (top copper rect), 'ths'
(through-hole square) or 'thr' (through-hole round).
"""
import math
from geom import W, H, text_strokes, text_width

# ---------------------------------------------------------------- generic footprints
P0805, W0805, L0805 = 0.95, 1.0, 1.3        # 0805: 1.0 x 1.3 mm pads, centres 1.9 mm apart


def part(des, val, pkg, x, y, pads, lcsc='', mpn='', pre='U', assemble=False, cpl_rot=0, silk=(),
         des_text=None, body=None, desc='', show_des=True):
    return dict(des=des, val=val, pkg=pkg, x=x, y=y, pads=pads, lcsc=lcsc, mpn=mpn, pre=pre,
                assemble=assemble, cpl_rot=cpl_rot, silk=list(silk), des_text=des_text, body=body,
                desc=desc, show_des=show_des)


def rect_pl(x0, y0, x1, y1):
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1), (x0, y0)]


def circle_pl(cx, cy, r, n=36):
    return [(cx + r * math.cos(2 * math.pi * i / n), cy + r * math.sin(2 * math.pi * i / n)) for i in range(n + 1)]


def chip(des, spec, x, y, net1, net2, vertical=True, pre='R', label='right'):
    """0805 resistor/capacitor. vertical: pad 1 on top. label: designator side."""
    val, lcsc, mpn = spec
    if vertical:
        pads = [('1', x, y - P0805, net1, L0805, W0805, 'smd', 0), ('2', x, y + P0805, net2, L0805, W0805, 'smd', 0)]
        body = (x - 0.62, y - 1.0, x + 0.62, y + 1.0)
    else:
        pads = [('1', x - P0805, y, net1, W0805, L0805, 'smd', 0), ('2', x + P0805, y, net2, W0805, L0805, 'smd', 0)]
        body = (x - 1.0, y - 0.62, x + 1.0, y + 0.62)
    h = 0.75
    w = text_width(des, h)
    if vertical:
        if label == 'left':
            dt = (x - 0.85, y + w / 2, h, 90)
        elif label == 'below':
            dt = (x - w / 2, y + 2.35, h, 0)
        elif label == 'above':
            dt = (x - w / 2, y - 1.75, h, 0)
        else:
            dt = (x + 1.6, y + w / 2, h, 90)
    else:
        dt = (x - w / 2, y - 0.95, h, 0) if label != 'below' else (x - w / 2, y + 1.75, h, 0)
    return part(des, val, 'R0805' if pre == 'R' else 'C0805', x, y, pads, lcsc, mpn, pre, True,
                90 if vertical else 0, des_text=dt, body=('rect', body),
                desc='Thick film resistor, 0805, 1 %' if pre == 'R' else 'MLCC capacitor, 0805')


def sot23(des, val, lcsc, mpn, x, y, nb, ne, nc):
    """SOT-23 BJT: pins 1 (B) and 2 (E) on the left, pin 3 (C) on the right."""
    pads = [('1', x - 1.1, y - 0.95, nb, 1.3, 0.6, 'smd', 0), ('2', x - 1.1, y + 0.95, ne, 1.3, 0.6, 'smd', 0),
            ('3', x + 1.1, y, nc, 1.3, 0.6, 'smd', 0)]
    silk = [[(x - 0.5, y - 1.45), (x + 0.5, y - 1.45)], [(x - 0.5, y + 1.45), (x + 0.5, y + 1.45)]]
    w = text_width(des, 0.75)
    return part(des, val, 'SOT-23', x, y, pads, lcsc, mpn, 'Q', True, 180, silk,
                (x + 0.9 - w / 2, y - 1.0, 0.75, 0), ('rect', (x - 0.65, y - 1.45, x + 0.65, y + 1.45)),
                'NPN transistor, SOT-23')


def sod123(des, val, lcsc, mpn, x, y, nk, na):
    """SOD-123 diode, horizontal, cathode (pin 1) on the left."""
    pads = [('1', x - 1.65, y, nk, 0.9, 1.2, 'smd', 0), ('2', x + 1.65, y, na, 0.9, 1.2, 'smd', 0)]
    w = text_width(des, 0.75)
    return part(des, val, 'SOD-123', x, y, pads, lcsc, mpn, 'D', True, 0,
                [[(x - 0.9, y - 0.7), (x - 0.9, y + 0.7)]], (x - w / 2, y - 0.9, 0.75, 0),
                ('rect', (x - 1.35, y - 0.8, x + 1.35, y + 0.8)), 'Switching diode, SOD-123')


def vssop10(des, val, lcsc, mpn, x, y, nets):
    """VSSOP-10 (0.5 mm pitch), unrotated: pins 1-5 bottom row left to right, 6-10 top row right to left."""
    pads = []
    for i in range(5):
        pads.append((str(i + 1), x - 1.0 + 0.5 * i, y + 2.35, nets[i], 0.3, 1.3, 'smd', 0))
        pads.append((str(10 - i), x - 1.0 + 0.5 * i, y - 2.35, nets[9 - i], 0.3, 1.3, 'smd', 0))
    silk = [[(x - 1.6, y - 1.5), (x - 1.6, y + 1.5)], [(x + 1.6, y - 1.5), (x + 1.6, y + 1.5)],
            circle_pl(x - 1.95, y + 2.75, 0.15, 8)]
    w = text_width(des, 0.75)
    return part(des, val, 'VSSOP-10', x, y, pads, lcsc, mpn, 'U', True, 0, silk,
                (x - 2.0, y + w / 2, 0.75, 90), ('rect', (x - 1.5, y - 1.5, x + 1.5, y + 1.5)),
                '16-bit ADC, I2C, 4 channels')


def soic8(des, val, lcsc, mpn, x, y, nets):
    """SOIC-8, unrotated: pins 1-4 bottom row left to right, 5-8 top row right to left."""
    pads = []
    for i in range(4):
        pads.append((str(i + 1), x - 1.905 + 1.27 * i, y + 2.57, nets[i], 0.6, 2.0, 'smd', 0))
        pads.append((str(8 - i), x - 1.905 + 1.27 * i, y - 2.57, nets[7 - i], 0.6, 2.0, 'smd', 0))
    silk = [rect_pl(x - 2.6, y - 1.35, x + 2.6, y + 1.35), circle_pl(x - 2.95, y + 2.9, 0.2, 8)]
    w = text_width(des, 0.75)
    return part(des, val, 'SOIC-8', x, y, pads, lcsc, mpn, 'U', True, 0, silk,
                (x - 3.1, y + w / 2, 0.75, 90), ('rect', (x - 2.45, y - 1.95, x + 2.45, y + 1.95)),
                'CAN transceiver, 3.3 V')


def header(des, x0, y, pins, title):
    """Locking 2.54 mm header on the top edge. pins: [(pad number, net, label)] left to right.
    Pad 1 is square. Returns the part; labels are drawn by connector_labels()."""
    pads = []
    for i, (num, net, _) in enumerate(pins):
        x = x0 + 2.54 * i
        pads.append((num, x, y, net, 1.8, 1.8, 'ths' if num == '1' else 'thr', 1.1))
    x1 = x0 + 2.54 * (len(pins) - 1)
    box = (x0 - 2.0, y - 2.4, x1 + 2.0, y + 3.4)
    p = part(des, '%dP 2.54' % len(pins), 'HDR-%dP-2.54' % len(pins), (x0 + x1) / 2, y, pads, pre='J',
             silk=[rect_pl(*box)], body=('rect', box), desc='%d-pin 2.54 mm locking header' % len(pins),
             show_des=False, des_text=((x0 + x1) / 2, y, 0.75, 0))
    p['pins'], p['title'] = pins, title
    return p


def module(des, val, box, pins, pad, hole, desc):
    """Step-down module on pin headers. pins: [(num, x, y, net, label)]; pad 1 / 3 (the + pins) square.
    The pin labels (IN+, IN-, OUT+, OUT-) go inside the outline, next to each pad, on the side
    facing the module centre."""
    pads, silk = [], [rect_pl(*box)]
    cx = (box[0] + box[2]) / 2
    for num, x, y, net, lab in pins:
        pads.append((num, x, y, net, pad, pad, 'ths' if num in ('1', '3') else 'thr', hole))
        tw = text_width(lab, 0.9)
        tx = x + pad / 2 + 0.5 if x < cx else x - pad / 2 - 0.5 - tw
        silk += text_strokes(lab, tx, y + 0.45, 0.9)
    return part(des, val, 'MODULE', cx, (box[1] + box[3]) / 2, pads, pre='U', silk=silk, body=('rect', box),
                desc=desc, des_text=(cx - text_width(des, 1.0) / 2, (box[1] + box[3]) / 2 + 0.5, 1.0, 0))


def esp32_supermini(des, x_usb, yc):
    """ESP32-C3 Super Mini (castellated SMD pads), lying horizontally with USB-C to the right (+x).
    Local frame of the v4 footprint: columns u = 1.88 / 20.68, rows v = 3.56 + 2.54 k, USB at v = 0.
    Board: X = x_usb - v, Y = yc + (u - 11.28)."""
    left = ['GPIO5', 'GPIO6', 'GPIO7', '', '', '', 'GPIO20', 'GPIO21']      # pins 1-8
    right = ['GPIO0', 'GPIO1', 'GPIO2', 'GPIO3', '', '3.3V', 'GND', '']    # pins 9-16 (9 at the antenna end)
    pads = []
    for k in range(8):
        v = 3.56 + 2.54 * k
        pads.append((str(k + 1), x_usb - v, yc + (1.88 - 11.28), left[k], 1.52, 2.54, 'smd', 0))
        v9 = 21.34 - 2.54 * k
        pads.append((str(k + 9), x_usb - v9, yc + (20.68 - 11.28), right[k], 1.52, 2.54, 'smd', 0))
    box = (x_usb - 24.5, yc - 11.2, x_usb + 0.05, yc + 11.2)
    silk = [rect_pl(*box)]
    return part(des, 'ESP32-C3 Super Mini', 'ESP32-C3-SUPER-MINI', (box[0] + box[2]) / 2, yc, pads, pre='U',
                silk=silk, body=('rect', box), desc='ESP32-C3 Super Mini module (SMD pads)',
                des_text=(box[0] + 6.0, yc + 1.5, 1.2, 0))


def buzzer(des, x, y, n1, n2):
    pads = [('1', x - 3.8, y, n1, 2.0, 2.0, 'ths', 1.0), ('2', x + 3.8, y, n2, 2.0, 2.0, 'thr', 1.0)]
    silk = [circle_pl(x, y, 6.1)] + text_strokes('+', x - 4.6, y - 1.6, 1.2)
    return part(des, 'Buzzer 12 mm', 'BUZZER-12MM', x, y, pads, pre='BZ', silk=silk, body=('circle', (x, y, 6.1)),
                desc='Buzzer 12 mm, 12 V', des_text=(x - 1.2, y - 3.0, 1.0, 0))


def radial_cap(des, val, x, y, nplus, nminus, pitch=3.5, dia=8.0):
    """Radial electrolytic, + (square pad) on the right."""
    pads = [('1', x + pitch / 2, y, nplus, 1.7, 1.7, 'ths', 0.9), ('2', x - pitch / 2, y, nminus, 1.7, 1.7, 'thr', 0.9)]
    silk = [circle_pl(x, y, dia / 2)] + text_strokes('+', x + pitch / 2 - 0.6, y - 1.3, 0.9)
    return part(des, val, 'CP_RADIAL_D%.1f_P%.2f' % (dia, pitch), x, y, pads, pre='C', silk=silk,
                body=('circle', (x, y, dia / 2)), desc='Electrolytic, radial',
                des_text=(x - 1.0, y + 3.0, 1.0, 0))


def testpoint(des, x, y, net):
    return part(des, net, 'TP-1.8', x, y, [('1', x, y, net, 1.8, 1.8, 'thr', 0.9)], pre='TP',
                body=('circle', (x, y, 0.9)), desc='Test point', show_des=False, des_text=(x, y, 0.75, 0))


# ---------------------------------------------------------------- LCSC parts (checked 2026-12-02 for v5-smd)
R10K = ('10K', 'C17414', '0805W8F1002T5E')
R100K = ('100K', 'C149504', '0805W8F1003T5E')
R1K = ('1K', 'C17513', '0805W8F1001T5E')
R4K7 = ('4K7', 'C17673', '0805W8F4701T5E')
R120 = ('120R', 'C17437', '0805W8F1200T5E')
R330 = ('330R', 'C17630', '0805W8F3300T5E')
R180K = ('180K', 'C17501', '0805W8F1803T5E')
C100N = ('100nF 50V', 'C49678', 'CC0805KRX7R9BB104')
C22U = ('22uF 25V', 'C45783', 'CL21A226MAQNNNE')

# ---------------------------------------------------------------- placement
PIN_Y = 4.6                     # connector pin row
ESP_USB_X, ESP_YC = W - 0.4, 43.2  # ESP32: USB-C end, centre line

# Connectors, left to right. Each keeps the v4 pin sequence (v4 top-to-bottom = here left-to-right),
# so the v4 cables plug in unchanged. Pad numbers are the v4 ones (pad 1 square). The battery
# connector sits above the 12 V module's input end and C5.
CONNECTORS = [
    header('PWM', 3.5, PIN_Y, [('2', 'GND', 'GND'), ('1', 'PWM_OUT', 'PWM')], 'ESC PWM'),
    header('THROTTLE', 13.0, PIN_Y, [('4', 'GPIO0', 'THR'), ('3', 'GPIO5', 'BTN'), ('2', 'GND', 'GND'),
                                     ('1', '3.3V', '3V3')], 'THROTTLE'),
    header('VBAT', 41.5, PIN_Y, [('2', 'GND', 'BAT-'), ('1', 'VIN', 'BAT+')], 'BATTERY'),
    header('CANBUS', 53.5, PIN_Y, [('3', 'CANL', 'CANL'), ('2', 'GND', 'GND'), ('1', 'CANH', 'CANH')], 'CAN'),
    header('ESC', 63.6, PIN_Y, [('2', 'GND', 'GND'), ('1', 'ADC2', 'NTC')], 'ESC TEMP'),
    header('MOT', 74.6, PIN_Y, [('2', 'GND', 'GND'), ('1', 'GPIO1', 'NTC')], 'MOTOR TEMP'),
]

HAND = [
    esp32_supermini('ESP1', ESP_USB_X, ESP_YC),
    # 12 V step-down (7-120 V in, adjustable, 44 x 21 mm), turned 180 degrees from its silkscreen:
    # input on the right (under the battery connector), output on the left (next to the 3.3 V
    # module's input), + pins on the bottom row. Hole pitch ~40 x 17 mm measured from a photo:
    # big pads/holes leave room for the real pitch; confirm with calipers before ordering.
    module('U12V', '12V step-down', (0.8, 14.2, 44.8, 35.2),
           [('1', 42.8, 33.2, 'VIN', 'IN+'), ('2', 42.8, 16.2, 'GND', 'IN-'),
            ('3', 2.8, 33.2, '12V', 'OUT+'), ('4', 2.8, 16.2, 'GND', 'OUT-')], 2.4, 1.3,
           '12 V step-down module, 120 V in, 44 x 21 mm'),
    # 3.3 V step-down: v4 footprint (pads 27.6 x 14.7 mm), input on the left, + pins on the top row
    module('U3V3', '3.3V step-down', (0.8, 36.2, 30.8, 53.5),
           [('1', 1.95, 37.35, '12V', 'IN+'), ('2', 1.95, 52.05, 'GND', 'IN-'),
            ('3', 29.55, 37.35, '3.3V', 'OUT+'), ('4', 29.55, 52.05, 'GND', 'OUT-')], 1.6, 1.0,
           '3.3 V step-down module (v4 footprint)'),
    buzzer('BZ1', 37.4, 43.0, '12V', 'BUZ_N'),
    radial_cap('C5', '10uF 160V', 49.4, 18.6, 'VIN', 'GND'),
]

ROW_T, ROW_B = 18.6, 28.6       # passive rows above / below the CAN transceiver and the ADS1115
SMD = [
    # battery divider (2 x 180k + 10k = ratio 37): the 180k pair under the battery connector,
    # the 10k and its filter cap at the ADS1115
    chip('R10', R180K, 49.0, 9.9, 'VIN', 'DIV_M', label='left'),
    chip('R17', R180K, 49.0, 12.9, 'DIV_M', 'ADC3', label='left'),
    # CAN
    soic8('CAN', 'SN65HVD230DR', 'C12084', 'SN65HVD230DR', 56.8, 22.5,
          ['GPIO2', 'GND', '3.3V', 'GPIO3', '', 'CANL', 'CANH', 'GND']),
    chip('R8', R120, 56.8, 16.0, 'CANH', 'CANL', vertical=False, label='below'),
    chip('C1', C100N, 60.6, ROW_T, '3.3V', 'GND', pre='C', label='above'),
    # ADS1115 and its parts
    vssop10('ADS1', 'ADS1115IDGSR', 'C37593', 'ADS1115IDGSR', 68.4, 22.0,
            ['GND', '', 'GND', 'GPIO0', 'GPIO1', 'ADC2', 'ADC3', '3.3V', 'GPIO20', 'GPIO21']),
    chip('R2', R4K7, 62.8, ROW_T, '3.3V', 'GPIO21', label='above'),
    chip('R1', R4K7, 64.8, ROW_T, '3.3V', 'GPIO20', label='above'),
    chip('C2', C100N, 72.0, ROW_T, '3.3V', 'GND', pre='C', label='above'),
    chip('R11', R10K, 74.0, ROW_T, 'ADC3', 'GND', label='above'),
    chip('C9', C100N, 76.0, ROW_T, 'ADC3', 'GND', pre='C', label='above'),
    # 3.3 V bulk (the ESP32 supply pin is on the module's far row, reached under the module)
    chip('C4', C22U, 78.2, ROW_T, 'GND', '3.3V', pre='C', label='above'),
    # ESC PWM: series resistor + pull-down
    chip('R4', R330, 53.9, ROW_B, 'PWM_OUT', 'GPIO7', label='below'),
    chip('R5', R100K, 56.1, ROW_B, 'PWM_OUT', 'GND', label='below'),
    chip('R9', R100K, 60.6, ROW_B, 'GPIO0', 'GND', label='below'),
    chip('R7', R10K, 62.8, ROW_B, '3.3V', 'GPIO1', label='below'),
    chip('C7', C100N, 65.0, ROW_B, 'GPIO1', 'GND', pre='C', label='below'),
    chip('R6', R10K, 72.0, ROW_B, '3.3V', 'ADC2', label='below'),
    chip('C8', C100N, 74.2, ROW_B, 'ADC2', 'GND', pre='C', label='below'),
    # buzzer driver, between the buzzer and the antenna strip
    chip('R3', R1K, 45.4, 38.4, 'GPIO6', 'Q1_B', label='left'),
    chip('R14', R10K, 47.6, 38.4, 'Q1_B', 'GND', label='right'),
    sot23('Q1', 'S8050', 'C2146', 'S8050 J3Y', 46.4, 43.2, 'Q1_B', 'GND', 'BUZ_N'),
    sod123('D3', '1N4148W', 'C81598', '1N4148W', 46.4, 47.6, '12V', 'BUZ_N'),
]

TESTPOINTS = [testpoint('TP1', 34.0, 52.6, '12V'), testpoint('TP2', 39.0, 52.6, '3.3V'),
              testpoint('TP3', 44.0, 52.6, 'GND')]

PARTS = CONNECTORS + HAND + SMD + TESTPOINTS

# ---------------------------------------------------------------- routing rules
ANTENNA_KEEPOUT = (50.0, 31.5, ESP_USB_X - 21.34 - 0.86, H)            # no copper on either layer, to the bottom edge
_esp = [p for p in HAND if p['des'] == 'ESP1'][0]['body'][1]
ESP_BODY = _esp                                     # no vias under the module or in its pads (top tracks allowed: its underside is solder mask)


# ---------------------------------------------------------------- silkscreen labels (pin names)
LABEL_H, LABEL_W = 1.0, 0.18


def connector_labels():
    """Top: pin names under each connector body, connector name under those.
    Bottom: mirrored pin names right under each pad, connector name under those.
    Returns [(layer, polyline)]."""
    out = []
    for c in CONNECTORS:
        xs = [pd[1] for pd in c['pads']]
        y = c['pads'][0][2]
        names = [lab for (_, _, lab) in c['pins']]
        longest = max(text_width(n, LABEL_H) for n in names)
        cx = (min(xs) + max(xs)) / 2
        for layer, ytop, mirror in ((3, y + 3.9, False), (4, y + 1.6, True)):
            for x, name in zip(xs, names):
                wdt = text_width(name, LABEL_H)
                xa = x + LABEL_H / 2 if not mirror else x - LABEL_H / 2
                for pl in text_strokes(name, xa, ytop + wdt, LABEL_H, 90, mirror):
                    out.append((layer, pl))
            tw = text_width(c['title'], LABEL_H)
            ty = ytop + longest + 0.6 + LABEL_H
            xa = cx - tw / 2 if not mirror else cx + tw / 2
            for pl in text_strokes(c['title'], xa, ty, LABEL_H, 0, mirror):
                out.append((layer, pl))
    return out


def testpoint_labels():
    out = []
    for tp in TESTPOINTS:
        x, y = tp['x'], tp['y']
        name = '3V3' if tp['val'] == '3.3V' else tp['val']
        for layer, mirror in ((3, False), (4, True)):
            xa = x + 1.3 if not mirror else x + 1.3 + text_width(name, LABEL_H)
            for pl in text_strokes(name, xa, y + LABEL_H / 2, LABEL_H, 0, mirror):
                out.append((layer, pl))
    return out


BOTTOM_LEGEND = [
    'FLY CONTROLLER V5',
    'THR   GPIO0 / ADS A0',
    'MOT NTC  GPIO1 / ADS A1',
    'ESC NTC  ADS A2',
    'BAT  ADS A3 (DIV 37)',
    'BTN GPIO5  BUZ GPIO6',
    'PWM GPIO7',
    'CAN  TX GPIO2  RX GPIO3',
    'I2C  SDA GPIO20  SCL GPIO21',
]


LEGEND_BOX = (6.0, 18.0, 30.5, 31.6)      # top-view area of the bottom-side legend (under the 12 V module)


def legend_lines():
    """Bottom-side pin legend (mirrored), under the 12 V module where the bottom side is free."""
    out = []
    x_right = LEGEND_BOX[2]              # top-view x where each bottom-view line starts
    y = LEGEND_BOX[1] + 1.2
    for i, line in enumerate(BOTTOM_LEGEND):
        h = 1.1 if i == 0 else 0.9
        for pl in text_strokes(line, x_right, y, h, 0, True):
            out.append((4, pl))
        y += 1.7 if i == 0 else 1.45
    return out


def title_lines():
    """Top-side board title, written up the antenna strip (silkscreen only, no copper)."""
    a = ANTENNA_KEEPOUT
    out = [(3, pl) for pl in text_strokes('FLY CONTROLLER V5', a[0] + 3.6, H - 2.4, 1.0, 90)]
    out += [(3, pl) for pl in text_strokes('2026-12', a[0] + 5.6, H - 2.4, 0.9, 90)]
    return out


def label_keepouts():
    """Areas where a via would cut through a silkscreen label (either side)."""
    out = [LEGEND_BOX]
    for c in CONNECTORS:
        xs = [pd[1] for pd in c['pads']]
        longest = max(text_width(lab, LABEL_H) for (_, _, lab) in c['pins'])
        tw = text_width(c['title'], LABEL_H)
        cx = (min(xs) + max(xs)) / 2
        y0 = c['pads'][0][2] + 1.3
        y1 = c['pads'][0][2] + 3.9 + longest + 0.6 + LABEL_H + 0.4
        out.append((min(min(xs) - 0.8, cx - tw / 2 - 0.3), y0, max(max(xs) + 0.8, cx + tw / 2 + 0.3), y1))
    for tp in TESTPOINTS:
        out.append((tp['x'] + 1.0, tp['y'] - 1.0, tp['x'] + 4.0, tp['y'] + 1.0))
    return out


VIA_KEEPOUT = [ANTENNA_KEEPOUT, (_esp[0] - 0.4, _esp[1] - 0.4, _esp[2] + 0.4, _esp[3] + 0.4)] + label_keepouts()


def all_labels():
    return connector_labels() + testpoint_labels() + legend_lines() + title_lines()
