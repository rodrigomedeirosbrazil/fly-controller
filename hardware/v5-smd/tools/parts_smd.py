"""v5 SMD part list: footprints, placement and netlist.

Coordinates are mm, origin at the top-left of the v4 BBox, y pointing down (same frame as board.py).
Every SMD part sits on the top layer. Pads are (num, x, y, net, w, h, kind) with kind:
'smd' (top copper rectangle), 'thr' (through-hole round) or 'ths' (through-hole square).
"""

# 0805: pads 1.0 x 1.3 mm, centres 1.9 mm apart (IPC nominal, JLCPCB-friendly)
P0805, W0805, L0805 = 0.95, 1.0, 1.3


def chip(des, val, lcsc, mpn, x, y, net1, net2, vertical=True, pre='R', label='right'):
    """0805 resistor/capacitor. vertical: pad 1 on top (smaller y). label: designator side."""
    if vertical:
        pads = [('1', x, y - P0805, net1, L0805, W0805, 'smd'), ('2', x, y + P0805, net2, L0805, W0805, 'smd')]
    else:
        pads = [('1', x - P0805, y, net1, W0805, L0805, 'smd'), ('2', x + P0805, y, net2, W0805, L0805, 'smd')]
    return dict(des=des, val=val, lcsc=lcsc, mpn=mpn, pre=pre, x=x, y=y, rot=90 if vertical else 0,
                pkg=('R0805' if pre == 'R' else 'C0805'), pads=pads, smd=True, label=label)


def sot23(des, val, lcsc, mpn, x, y, nb, ne, nc):
    """SOT-23 BJT: pins 1 (B) and 2 (E) on the left, pin 3 (C) on the right."""
    pads = [('1', x - 1.1, y - 0.95, nb, 1.3, 0.6, 'smd'), ('2', x - 1.1, y + 0.95, ne, 1.3, 0.6, 'smd'),
            ('3', x + 1.1, y, nc, 1.3, 0.6, 'smd')]
    return dict(des=des, val=val, lcsc=lcsc, mpn=mpn, pre='Q', x=x, y=y, rot=90, pkg='SOT-23', pads=pads, smd=True)


def sod123(des, val, lcsc, mpn, x, y, nk, na):
    """SOD-123 diode, horizontal, cathode (pin 1) on the left."""
    pads = [('1', x - 1.65, y, nk, 0.9, 1.2, 'smd'), ('2', x + 1.65, y, na, 0.9, 1.2, 'smd')]
    return dict(des=des, val=val, lcsc=lcsc, mpn=mpn, pre='D', x=x, y=y, rot=0, pkg='SOD-123', pads=pads, smd=True)


def radial_cap(des, val, x, y, nplus, nminus, pitch=3.5, dia=8.0):
    """Radial electrolytic, through-hole, hand-soldered. + (square pad) on the right."""
    pads = [('1', x + pitch / 2, y, nplus, 1.7, 1.7, 'ths'), ('2', x - pitch / 2, y, nminus, 1.7, 1.7, 'thr')]
    return dict(des=des, val=val, lcsc='', mpn='', pre='C', x=x, y=y, rot=0, pkg='CP_RADIAL_D%.1f_P%.2f' % (dia, pitch),
                pads=pads, smd=False, dia=dia, hole=0.9)


# LCSC numbers: checked on the LCSC product pages / JLCPCB part search on 2026-12-02
R10K = ('10K', 'C17414', '0805W8F1002T5E')
R100K = ('100K', 'C149504', '0805W8F1003T5E')
R1K = ('1K', 'C17513', '0805W8F1001T5E')
R4K7 = ('4K7', 'C17673', '0805W8F4701T5E')
R120 = ('120R', 'C17437', '0805W8F1200T5E')
R330 = ('330R', 'C17630', '0805W8F3300T5E')
R180K = ('180K', 'C17501', '0805W8F1803T5E')
C100N = ('100nF 50V', 'C49678', 'CC0805KRX7R9BB104')
C22U = ('22uF 25V', 'C45783', 'CL21A226MAQNNNE')

ROW1, ROW2 = 37.2, 41.2      # the two rows below the CAN transceiver / ADS1115
XDIV = 43.9                  # strip between the 3V3 step-down and the connector column
XESP = 23.55                 # strip between the ESP32 and the 3V3 step-down

SMD_PARTS = [
    # I2C pull-ups, between the CAN transceiver and the ADS1115
    chip('R1', *R4K7, 9.75, 28.2, 'GPIO20', '3.3V', label='left'),
    chip('R2', *R4K7, 9.75, 31.6, 'GPIO21', '3.3V', label='left'),
    # right of the ADS1115
    chip('C2', *C100N, 16.4, 28.5, '3.3V', 'GND', pre='C', label='below'),
    chip('C9', *C100N, 18.6, 28.5, 'ADC3', 'GND', pre='C', label='below'),
    chip('R11', *R10K, 20.8, 28.5, 'ADC3', 'GND', label='below'),
    chip('R9', *R100K, 16.4, 32.3, 'GPIO0', 'GND'),
    # row 1
    chip('R8', *R120, 1.6, ROW1, 'CANH', 'CANL'),
    chip('C1', *C100N, 4.6, ROW1, '3.3V', 'GND', pre='C'),
    chip('R7', *R10K, 9.4, ROW1, '3.3V', 'GPIO1'),
    chip('C7', *C100N, 12.0, ROW1, 'GPIO1', 'GND', pre='C'),
    chip('R6', *R10K, 14.6, ROW1, '3.3V', 'ADC2'),
    chip('C8', *C100N, 17.2, ROW1, 'ADC2', 'GND', pre='C'),
    # row 2: buzzer driver
    chip('R3', *R1K, 9.4, ROW2, 'GPIO6', 'Q1_B'),
    chip('R14', *R10K, 12.0, ROW2, 'Q1_B', 'GND'),
    sot23('Q1', 'S8050', 'C2146', 'S8050 J3Y', 15.6, ROW2, 'Q1_B', 'GND', 'BUZ_N'),
    sod123('D3', '1N4148W', 'C81598', '1N4148W', 18.2, 44.4, '12V', 'BUZ_N'),
    # 3.3 V bulk, next to the ESP32 supply pins
    chip('C4', *C22U, XESP, 7.4, 'GND', '3.3V', pre='C'),
    # battery divider (2 x 180k + 10k = ratio 37) and ESC PWM, beside the connector column
    chip('R10', *R180K, XDIV, 8.6, 'VIN', 'DIV_M', label='left'),
    chip('R17', *R180K, XDIV, 11.8, 'DIV_M', 'ADC3', label='left'),
    chip('R4', *R330, XDIV, 16.0, 'GPIO7', 'PWM_OUT', label='left'),
    chip('R5', *R100K, XDIV, 19.4, 'PWM_OUT', 'GND', label='left'),
]

TH_PARTS = [
    # battery input electrolytic (hand-soldered): damps the step-down's ceramic input caps on hot-plug
    radial_cap('C5', '10uF 160V', 5.2, 53.5, 'VIN', 'GND'),
]

NEW_PARTS = SMD_PARTS + TH_PARTS

# v4 footprints that go away (replaced by the SMD parts above or dropped)
REMOVED = {'R3', 'R6', 'R7', 'R8', 'R9', 'R10', 'R11', 'C2', 'Q1'}
# net changes on v4 footprints that stay where they are: des -> {pad: net}
RENET = {
    'CAN': {'6': 'CANL', '7': 'CANH'},
    'BZ1': {'2': 'BUZ_N'},
    'PWM': {'1': 'PWM_OUT'},
    'CANBUS': {'1': 'CANH', '3': 'CANL'},
}
HV = {'VIN', 'DIV_M'}
