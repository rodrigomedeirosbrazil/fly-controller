# Fly Controller v5 SMD board (generated draft, 2026-12-02)

> **Superseded by [`../v5-box`](../v5-box/README.md)** (2026-12-15): same netlist and SMD parts, laid out
> again for the Patola PB-108 box and the 120 V step-down module, with pin names on the board.

The v4 board with every small part in SMD so JLCPCB can assemble it (Economic PCBA, top side
only), plus the input/filter parts listed below. Hand-soldered: ESP32-C3 Super Mini,
connectors, buzzer, both step-down modules and the input electrolytic C5. Opened in EasyEDA
Standard on 2026-12-02 (DRC: 0 errors). **Not fabricated yet.**

| File | What it is |
|---|---|
| `PCB_flycontroller-v5-smd.json` | Routed PCB, no copper pour (EasyEDA Standard source) |
| `PCB_flycontroller-v5-smd_gnd-pour.json` | Same PCB plus a GND copper area on both layers, the one to order from. The fill is empty in the file: in EasyEDA run *Rebuild all copper areas* (Shift+B) |
| `preview_v5-smd.png` | Render (red = top, blue = bottom, orange = battery voltage, green = vias) |
| `fab/BOM_flycontroller-v5-smd.csv` | JLCPCB BOM, 13 lines, 23 parts. Use this one, not an EasyEDA BOM export: the ADS1115 footprint kept from v4 still carries the automotive `ADS1115BQDGSRQ1` attributes |
| `fab/CPL_flycontroller-v5-smd.csv` | JLCPCB placement, generated from the same part list as the PCB. Use this one, not an EasyEDA export (which gives rotation 0 for every scripted part) |
| `fab/BOM_assembly_flycontroller-v5-smd.csv` | BOM for any assembler: manufacturer part numbers, quantity per board, allowed substitutes, DNP list |
| `fab/assembly_flycontroller-v5-smd.pdf` (+ `.png`) | Top-view assembly drawing with pin-1 and cathode marks: the orientation reference that does not depend on a CPL rotation convention |
| `source/PCB_flycontroller-v4_2026-11-23.json` | The v4 EasyEDA PCB export the board is generated from |
| `tools/` | Scripts that generated and checked the files; `tools/routed.json` is the routing used |

No schematic for this version. The netlist lives in `tools/parts_smd.py` (new parts, `RENET`)
plus the v4 footprints kept as they are. Do not run *Update PCB* / *Convert to PCB* from any
schematic.

## What was checked, and what was not

Checked by script (`tools/verify.py`, re-reading the written file): 21 nets all connected,
no clearance violation (0.20 mm minimum, 0.65 mm between the battery nets `VIN`/`DIV_M` and
anything else; worst case 0.74 mm), copper at least 0.3 mm from the board edge, minimum track
0.254 mm, 46 vias. EasyEDA DRC: 0 errors.

Checked in the JLCPCB placement preview (2026-12-02): every part lands on its pads, so the CPL
origin (board bottom-left corner, same as the EasyEDA Pick & Place export) is right. ADS1, CAN
and D3 are oriented right as the CPL gives them. Q1 was first `270`, which showed two legs at
the bottom; it had to be turned 90 degrees clockwise (two legs on the left pads, pink pin-1 dot
top-left, single leg right). The CPL now says `180` for it, the value the user set; check Q1
in the preview again on the next order.

Not checked:

- The SMD footprints (0805, SOT-23, SOD-123, radial C5) are drawn by script from nominal
  IPC sizes, not taken from the EasyEDA library. Compare them with the real parts.
- Q1 pinout: S8050 SOT-23 assumed 1 = B, 2 = E, 3 = C (check the JSCJ datasheet).
- D3 polarity on the board: cathode = left pad, under the silkscreen bar, net 12V. Reversed, it
  shorts 12 V through Q1.
- Mechanical fit: module bodies = the silkscreen outlines, nothing under them, connector bodies
  reaching about 3.3 mm inward.
- Nothing is hardware-validated.

## Changes from v4

| Area | Change |
|---|---|
| Assembly | All resistors and capacitors 0805; Q1 BC337 (TO-92) -> S8050 (SOT-23). R11's wrong LCSC part (a 10 W ceramic resistor) is gone |
| Battery divider | 2M2 / 100 k -> R10 + R17 (2 x 180 k, 0805, 150 V) / R11 10 k, C9 100 nF. Ratio 23 -> 37, for 14S and 24S: 2.72 V on ADS1115 A3 at 100.8 V, 1.59 V at 58.8 V; each 180 k sees about 50 V at 24S. Set the divider ratio to 37 in the app, then calibrate |
| Battery input | C5 10 uF 160 V radial electrolytic (3.5 mm pitch, up to 8 mm diameter) on VIN/GND: damps the step-down module's ceramic input caps on hot-plug. No fuse, reverse-polarity diode or TVS, as on v4 |
| I2C | R1, R2 4.7 k pull-ups on SDA/SCL |
| ESC PWM | R4 330 R in series, R5 100 k pull-down on the connector side |
| Buzzer | R14 10 k base pull-down, D3 1N4148W across the buzzer |
| Decoupling / filters | C1 at the CAN transceiver, C2 at the ADS1115, C4 22 uF on 3.3 V, C7 / C8 100 nF on the NTC inputs |
| ADS1115 | Footprint unchanged; the BOM orders the standard `ADS1115IDGSR` instead of the automotive part |
| Unchanged | Board size, connector positions and pinouts (battery: GND on the pin nearest the board edge, + next to it), step-down footprints, ESP32, buzzer, CAN termination (R8, always on), throttle and button wired straight as on v4 |

Firmware: no pin changes. 24S is supported (pack voltage read up to 115 V, cell count set in the app); calibrate the divider ratio to about 37 first.

A through-hole v5 draft (fuse, reverse-polarity diode, TVS, CAN termination jumper,
throttle/button RC filters, 3-pin battery connector) was generated on 2026-11-23 and dropped
on 2026-12-02 in favour of this board; it was never committed.

## Regenerating

```bash
python3 -I tools/gen3.py source/PCB_flycontroller-v4_2026-11-23.json <out dir>   # route (best of 9 runs)
python3 -I tools/verify.py <out dir>/pcb_v5smd.json <out dir>
python3 -I tools/gen_fab.py fab
python3 -I tools/gen_assembly.py source/PCB_flycontroller-v4_2026-11-23.json fab   # assembler BOM + drawing
python3 -I tools/regen.py source/PCB_flycontroller-v4_2026-11-23.json tools/routed.json <out dir>   # silkscreen-only changes
```

Routing is not deterministic: a second run gives a different but equally checked board.
