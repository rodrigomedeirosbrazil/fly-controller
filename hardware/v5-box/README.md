# Fly Controller v5-box (generated draft, 2026-12-15)

The v5 SMD board laid out again from scratch for a **Patola PB-108** box (116 x 75 x 32 mm outside)
and the new 120 V adjustable step-down module (44 x 21 mm), with every connector pin named on the
board. Same netlist, the same 23 JLCPCB SMD parts and the same connector pinouts as `../v5-smd`. That
board was never fabricated and is superseded by this one. **Not fabricated yet. Prototype: the
module hole pitch and the box dimensions are estimates.**

| File | What it is |
|---|---|
| `PCB_flycontroller-v5-box.json` | Routed PCB, no copper pour (EasyEDA Standard source) |
| `PCB_flycontroller-v5-box_gnd-pour.json` | Same PCB plus a GND copper area on both layers, the one to order from. The fill is empty in the file: in EasyEDA run *Rebuild all copper areas* (Shift+B) |
| `preview_v5-box.png` | Top view (red = top copper, blue = bottom, orange = battery voltage, green = vias, yellow = top silk, cyan = bottom silk, purple = antenna strip) |
| `preview_v5-box_bottom.png` | Bottom view as seen from below: bottom copper and the bottom silkscreen (pin names, pinout legend) |
| `fab/BOM_flycontroller-v5-box.csv`, `fab/CPL_flycontroller-v5-box.csv` | JLCPCB BOM (13 lines, 23 parts) and placement, generated from the same part list as the PCB. Use these, not EasyEDA exports |
| `fab/BOM_assembly_flycontroller-v5-box.csv` | BOM for any assembler: manufacturer part numbers, substitutes, DNP list |
| `fab/assembly_flycontroller-v5-box.pdf` (+ `.png`) | Top-view assembly drawing with pin-1, cathode and pin-name marks |
| `tools/` | The generator. `tools/layout.py` is the whole board: footprints, placement, netlist, labels |

No schematic for this version either; the netlist is `tools/layout.py`. Do not run *Update PCB*
from any schematic.

## Layout

Board **81 x 55 mm**, no mounting holes: the PB-108 has no bosses for them, so the board sits
loose in the box (foam, or a dab of hot glue).

```
 top edge = the drilled box wall: every connector here
 ┌───────────────────────────────────────────────────────────┐
 │ ESC PWM  THROTTLE         BATTERY   CAN  ESC TEMP  MOTOR TEMP│
 │                              R10 R17                        │
 │ ┌──── 12 V step-down 44x21 ───────┐  C5  CAN R8  ADS1115    │
 │ │OUT-                          IN-│      C1 R1 R2 C2 R11 C9 C4
 │ │   (pin legend on the bottom)    │      R4 R5 R9 R7 C7 R6 C8
 │ │OUT+                          IN+│ ░░ ┌──── ESP32 ─────┐  │
 │ └─────────────────────────────────┘ ░░ │ANT          USB─┼─> hole in the box
 │ ┌── 3.3 V step-down ──┐ buzzer  R3 R14░░ │                │  │
 │ │IN+              OUT+│         Q1 D3 ░░ │                │  │
 │ │IN-              OUT-│ TP 12V 3V3 GND░░ └────────────────┘  │
 └───────────────────────────────────────────────────────────┘
                                         ░ = no copper
```

- **Zones.** The 12 V module is turned 180 degrees from its silkscreen: its input is on the right,
  under the battery connector and C5, and its output on the left, next to the 3.3 V module's
  input. Battery voltage stays in the top middle: battery connector, the two 180 k divider
  resistors, C5 and the module input. VIN is 31 mm of track. Only the divided ADC3 signal (under
  2.7 V) crosses to the ADS1115. Each module pin is named on the top silkscreen (IN+, IN-, OUT+,
  OUT-) next to its pad, so the module goes in the right way round.
- **ESP32.** It lies with the USB-C at the right edge, so it can face a hole in the box wall and be
  flashed without opening the box. The antenna end points into a **copper-free strip (50 mm to the
  module, from 31.5 mm down to the bottom edge, both layers)**: no track, via or pour there. Top
  tracks run under the module (its underside is solder mask) but no via sits under it or in its
  pads. The board title is written up the antenna strip.
- **12 V step-down** (U12V): 7-120 V in, adjustable. Holes 1.3 mm in 2.4 mm pads at **40.0 x 17.0
  mm, estimated from a photo**. Measure the real pitch and change `module('U12V', ...)` in
  `tools/layout.py`. The EN pin is left unconnected (no pad). **Set it to 12 V on the trimpot
  before soldering it in.** It feeds the 3.3 V module and the buzzer, and a trimpot at full scale
  would damage both. Then lock the trimpot (a drop of nail polish).
- **3.3 V step-down** (U3V3): the v4 footprint, input on the left, under the 12 V module.
- **Test points** TP1 12V, TP2 3V3, TP3 GND along the bottom edge, under the buzzer.

## Connector pin names

Each connector keeps the v4 pin sequence (v4 top to bottom = here left to right) and the v4 pad
numbers, so the v4 cables plug in unchanged. Pad 1 is square.

| Connector | Pins, left to right (top view) | Firmware |
|---|---|---|
| BATTERY (`VBAT`) | BAT-, BAT+ | ADS A3 through the divider (ratio 37) |
| ESC PWM (`PWM`) | GND, PWM | GPIO7 (330 R series, 100 k pull-down) |
| THROTTLE | THR, BTN, GND, 3V3 | THR = GPIO0 / ADS A0, BTN = GPIO5 |
| CAN (`CANBUS`) | CANL, GND, CANH | SN65HVD230: TX GPIO2, RX GPIO3; 120 R always fitted |
| ESC TEMP (`ESC`) | GND, NTC | ADS A2 (10 k pull-up) |
| MOTOR TEMP (`MOT`) | GND, NTC | GPIO1 / ADS A1 (10 k pull-up) |

On the board: top silkscreen, the pin names under each connector body and the connector name under
them. Bottom silkscreen: the same names mirrored right under each pad (readable from below), plus a
pinout legend (GPIO / ADS channel of every function) under the 12 V module.

## What was checked, and what was not

Checked by script (`tools/verify.py`, re-reading the written file): all nets connected, no
clearance violation (0.20 mm, 0.65 mm between the battery nets `VIN`/`DIV_M` and anything else),
copper at least 0.3 mm from the edge, nothing in the antenna strip, no via under the ESP32 or in
its pads, no silkscreen on a pad.

Not checked:

- **Not opened in EasyEDA yet**: run DRC there before ordering.
- **U12V hole pitch** (photo estimate) and **3.3 V module pitch** (v4 footprint, unchanged).
- **Fit in the PB-108**: the inside dimensions were not measured; 81 x 55 mm should leave room
  around it. Also check the height: the 12 V module on pin headers plus its capacitors, against
  about 28 mm inside.
- **USB-C reach**: the module's USB end is 0.4 mm from the board edge. The box wall hole and the
  plug length decide whether a cable reaches it.
- **Connector bodies**: the silkscreen boxes are generic 2.54 mm locking-header outlines.
- **CPL rotations**: same footprints and orientations as v5-smd (Q1 `180`, as set in the JLCPCB
  preview then). Check them all in the JLCPCB preview again.
- The SMD footprints are drawn by script from nominal sizes (as on v5-smd). Q1 pinout assumed
  1 = B, 2 = E, 3 = C (S8050 SOT-23, check the JSCJ datasheet). D3 cathode = left pad, net 12V.
- **120 V rating of the module**: 24S full is 100.8 V. Read the markings on its input capacitor
  and catch diode (the photo's diode looks like an SS5xx; a 100 V part would be over its rating at
  24S).
- Firmware: 24S is supported (pack voltage read up to 115 V, cell count set in the app); calibrate the divider ratio to about 37 first.
- Nothing is hardware-validated.

## Regenerating

```bash
python3 -I tools/gen.py <out dir>                    # route (tries 9 configs, keeps the best)
python3 -I tools/verify.py <out dir>/pcb_v5box.json <out dir>
python3 -I tools/regen.py tools/routed.json <out dir> # silkscreen-only changes, same copper
python3 -I tools/fab.py fab                          # BOM, CPL, assembly drawing
```

Routing is not deterministic across configurations: another run gives a different but equally
checked board. `tools/route.py` and `tools/router2.py` come from `../v5-smd/tools`, with the board
size and the keepouts taken from `tools/layout.py`.
